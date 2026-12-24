#include <gameplay/WeaponMaterials.hpp>

#include <foundry/Logger.hpp>
#include <runner/nv2a/TextureFormat.hpp>

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace gameplay
{
    namespace
    {
        constexpr unsigned Side = 4096;                       ///< Authored base level.
        constexpr unsigned Pages = 87382;                     ///< BC3 chain from 4096 to 4 rounded up to 256-byte pages.
        constexpr auto Stop = static_cast<WeaponFinish>(255); ///< Wakes an idle worker on teardown.

        /// @param path Packed finish library.
        /// @param finish Requested finish in the archive.
        /// @param compressed Whether BC3 uploads are supported.
        /// @param images Output chains, with one map for colour and another for reflection data.
        /// @note The offline bake deduplicates each run of 16 BC3 blocks, including the common frame and grip.
        void ReadMaps(const std::filesystem::path& path, WeaponFinish finish, bool compressed, std::array<std::vector<std::byte>, 2>& images)
        {
            std::ifstream file(path, std::ios::binary);
            file.exceptions(std::ios::badbit | std::ios::failbit);
            std::array<std::uint32_t, 4> header;
            file.read(reinterpret_cast<char*>(header.data()), sizeof(header));
            if (header[0] != 0x31304B47 || header[1] != 2559 || header[2] != Pages || !header[3] || header[3] > Pages * 6)
                throw std::runtime_error("invalid Glock material header");
            using Page = std::array<std::byte, 256>;
            std::vector<std::uint32_t> indices(Pages * 2);
            file.seekg(sizeof(header) + static_cast<unsigned>(finish) * indices.size() * 4);
            file.read(reinterpret_cast<char*>(indices.data()), indices.size() * 4);
            file.seekg(sizeof(header) + Pages * 6 * 4);
            std::vector<Page> dictionary(header[3]);
            file.read(reinterpret_cast<char*>(dictionary.data()), dictionary.size() * sizeof(Page));
            for (unsigned i = 0; i < images.size(); ++i)
            {
                // Keep the same residency budget on devices without block compression by decoding from mip one.
                const unsigned first = compressed ? 0 : Side * Side / sizeof(Page);
                auto& bytes = images[i];
                bytes.resize((Pages - first) * sizeof(Page));
                for (unsigned j = first; j < Pages; ++j)
                {
                    const auto page = indices[i * Pages + j];
                    if (page >= dictionary.size())
                        throw std::runtime_error("invalid Glock material page");
                    std::memcpy(bytes.data() + (j - first) * sizeof(Page), dictionary[page].data(), sizeof(Page));
                }
                if (!compressed)
                {
                    using namespace runner::nv2a;
                    constexpr TextureFormatInfo Format = { TextureLayout::Compressed, TexelEncoding::DXT5, 16 };
                    const auto chain = std::move(bytes);
                    auto input = std::span(chain);
                    bytes.clear();
                    bytes.reserve(chain.size() * 4);
                    std::vector<std::uint32_t> level;
                    for (unsigned side = Side / 2; side >= 4; side /= 2)
                    {
                        DecodeLevel(Format, input.first(side * side), side, side, 1, 0, {}, level);
                        const auto raw = std::as_bytes(std::span(level));
                        bytes.insert(bytes.end(), raw.begin(), raw.end());
                        input = input.subspan(side * side);
                    }
                }
            }
        }
    }

    WeaponMaterials::WeaponMaterials(runner::render::Renderer& recorder, const std::filesystem::path& directory) :
        renderer(recorder),
        compressed(recorder.GetCapabilities().BlockCompression),
        reader([this, path = directory / "assets" / "textures"]
    {
        Load(path);
    })
    {
    }

    WeaponMaterials::~WeaponMaterials()
    {
        Select(Stop);
        reader.join();
        renderer.DestroyBuffer(vertices);
        for (auto texture : textures)
            renderer.DestroyTexture(texture);
    }

    void WeaponMaterials::Select(WeaponFinish finish) noexcept
    {
        if (requested.exchange(finish) != finish)
            requested.notify_one();
    }

    void WeaponMaterials::Load(const std::filesystem::path& directory) noexcept
    {
        try
        {
            if (!mesh.Read(directory / "glock.uv"))
                throw std::runtime_error("invalid Glock mesh");
            auto previous = WeaponFinish::None;
            for (;;)
            {
                requested.wait(previous);
                previous = requested.load();
                if (previous == Stop)
                    return;
                staged.store({});
                if (previous == WeaponFinish::None || previous == active.load())
                    continue;
                auto maps = std::make_shared<Maps>();
                maps->Finish = previous;
                ReadMaps(directory / "glock.bin", previous, compressed, maps->Images);
                // Publish even if an intervening mission requested another finish.
                // An A-B-A change can coalesce before the next wait.
                staged.store(std::move(maps));
            }
        }
        catch (const std::exception& error)
        {
            foundry::Logger::Warn("weapon materials: original draw, {}", error.what());
        }
    }

    bool WeaponMaterials::Upload(const Maps& maps)
    {
        using namespace runner::render;
        const unsigned side = compressed ? Side : Side / 2;
        const TextureDescription description = { .Size = { side, side }, .Levels = compressed ? 11u : 10u, .PixelFormat = compressed ? Format::BC3 : Format::BGRA8 };
        if (!vertices)
        {
            vertices = renderer.CreateBuffer(mesh.Vertices().size());
            if (vertices)
                renderer.UpdateBuffer(vertices, 0, mesh.Vertices());
        }
        for (unsigned i = 0; i < textures.size(); ++i)
        {
            if (!textures[i])
                textures[i] = renderer.CreateTexture(description);
            if (!textures[i])
                return false;
            auto bytes = std::span(maps.Images[i]);
            for (unsigned level = 0; level < description.Levels; ++level)
            {
                const unsigned pitch = (side >> level) * 4;
                const unsigned size = pitch * ((side >> level) / (compressed ? 4 : 1));
                renderer.UpdateTexture(textures[i], level, 0, bytes.first(size), pitch);
                bytes = bytes.subspan(size);
            }
        }
        return true;
    }

    void WeaponMaterials::Apply(runner::render::DrawCall& draw) noexcept
    {
        const auto choice = requested.load(std::memory_order_relaxed);
        if (choice == WeaponFinish::None || choice == Stop || !draw.Textures[0].Texture)
            return;
        if (active.load() != choice)
        {
            auto maps = staged.load();
            if (!maps || maps->Finish != choice || !mesh.Prepare(draw))
                return;
            // Retire the old selection before claiming the upload. If a new mission
            // requests the resident finish concurrently, the reader must stage it again.
            const auto previous = active.exchange(WeaponFinish::None);
            if (requested.load() != choice || !staged.compare_exchange_strong(maps, {}))
            {
                active = previous;
                return;
            }
            try
            {
                if (!Upload(*maps))
                    return;
                active = choice;
                foundry::Logger::Info("weapon materials: Glock finish={} triangles=40944 side={}", static_cast<unsigned>(choice), compressed ? Side : Side / 2);
            }
            catch (const std::exception& error)
            {
                foundry::Logger::Warn("weapon materials: upload failed, {}", error.what());
                return;
            }
        }
        else if (!mesh.Prepare(draw))
            return;

        draw.Vertices[0] = mesh.Vertices();
        draw.VertexBuffers[0] = { vertices, 0 };
        draw.Indices = mesh.Indices();
        draw.Count = GlockMesh::StripCount;
        auto& base = draw.Textures[0];
        base.Texture = textures[0];
        base.Sampler.Mipmap = runner::render::MipmapMode::Linear;
        base.Sampler.LevelBias = 0;
        // A prepared model may supply reflection detail in the unreferenced third stage.
        draw.Textures[2] = { .Texture = textures[1], .Sampler = base.Sampler };
    }
}
