#include <gameplay/material/GoldLibrary.hpp>

#include <foundry/Logger.hpp>
#include <foundry/Runner.hpp>
#include <runner/package/Input.hpp>

#include <bit>
#include <stdexcept>
#include <utility>

namespace gameplay::material
{
    GoldLibrary::GoldLibrary(foundry::host::render::Renderer& recorder, const runner::package::Path& directory) :
        renderer(recorder),
        detail(recorder.GetCapabilities().BlockCompression ? GoldMaterial::Detail::Compressed : GoldMaterial::Detail::Uncompressed),
        reader([this, path = directory / "assets" / "textures" / "gold.mask"]
    {
        Load(path);
    })
    {
    }

    GoldLibrary::~GoldLibrary()
    {
        requests.fetch_or(Stop);
        requests.notify_one();
        reader.join();
        Release(uploading);
        for (auto& weapon : skins)
        {
            for (auto& skin : weapon)
            {
                Release(skin.Small);
                Release(skin.Full);
            }
        }
    }

    void GoldLibrary::Release(Pair& pair) noexcept
    {
        for (auto& texture : pair)
        {
            if (texture)
                renderer.DestroyTexture(std::exchange(texture, {}));
        }
    }

    void GoldLibrary::Start() noexcept
    {
        if (!(requests.fetch_or(Prepare) & Prepare))
            requests.notify_one();
    }

    void GoldLibrary::Equip(std::uint64_t model) noexcept
    {
        // The Glock's first-person mesh owns its own refined UVs and dedicated maps.
        if (model == *black::ResourceKey::Encode("BG1_GK1"))
            return;
        const auto index = GoldMaterial::Index(model);
        if (index < Count)
            Request(index);
    }

    void GoldLibrary::Request(std::size_t index) noexcept
    {
        const auto bit = 1u << index;
        if ((resident.load(std::memory_order_relaxed) | unavailable.load(std::memory_order_relaxed)) & bit)
            return;
        current.store(index, std::memory_order_relaxed);
        if (!(requests.fetch_or(bit) & bit))
            requests.notify_one();
    }

    void GoldLibrary::Load(const runner::package::Path& path) noexcept
    {
        try
        {
            for (;;)
            {
                const auto state = requests.load();
                if (state & Stop)
                    return;
                if (state & Prepare)
                    break;
                requests.wait(state);
            }
            const auto* disc = foundry::GetRunner().Disc;
            if (!disc)
                return;
            GoldMaterial material;
            {
                runner::package::Input file(path, std::ios::binary);
                if (!material.Read(file))
                    throw std::runtime_error("invalid gold mask data");
            }

            const auto preview = detail == GoldMaterial::Detail::Compressed ? GoldMaterial::Detail::PreviewBC3 : GoldMaterial::Detail::Preview;
            std::array<std::vector<std::uint32_t>, Count> donors;
            for (std::size_t i = 0; i < Count; ++i)
            {
                for (unsigned world = 0; world < 2; ++world)
                {
                    if (requests.load() & Stop)
                        return;
                    auto pixels = GoldMaterial::Decode(*disc, i, world);
                    if (pixels.empty())
                    {
                        if (!world)
                            unavailable.fetch_or(1u << i);
                        foundry::Logger::Warn("weapon materials: missing or changed {} world={}", GoldMaterial::Weapons[i].Name, world);
                        continue;
                    }
                    skins[i][world].Preview = material.Bake(i, world, pixels, preview);
                    if (!world)
                        donors[i] = std::move(pixels);
                }
            }
            ready = true;
            for (;;)
            {
                const auto state = requests.load();
                if (state & Stop)
                    return;
                // The final recorded upload owns a copy. Free the transfer slot
                // on this worker even when the player keeps the same weapon.
                if (!(state & Posted) && staged.Levels)
                    staged = {};
                const auto pending = state & (Prepare - 1);
                if (!pending || state & Posted)
                {
                    requests.wait(state);
                    continue;
                }
                const auto priority = current.load(std::memory_order_relaxed);
                const std::size_t i = pending & (1u << priority) ? priority : std::countr_zero(pending);
                const auto bit = 1u << i;
                if (donors[i].empty() || (resident.load() & bit))
                {
                    requests.fetch_and(~bit);
                    continue;
                }
                stagedIndex = i;
                staged = material.Bake(i, false, donors[i], detail);
                requests.fetch_or(Posted);
            }
        }
        catch (const std::exception& error)
        {
            foundry::Logger::Warn("weapon materials: using available finishes, {}", error.what());
        }
    }

    GoldLibrary::Texture GoldLibrary::Upload(const GoldMaterial::Maps& maps, unsigned channel)
    {
        using namespace foundry::host::render;
        auto bytes = std::span(maps.Images[channel]);
        if (bytes.empty())
            return {};
        const TextureDescription description = { .Size = { maps.Width, maps.Height }, .Levels = maps.Levels, .PixelFormat = maps.Compressed ? Format::BC3 : Format::BGRA8 };
        const auto texture = renderer.CreateTexture(description);
        if (!texture)
            return {};
        try
        {
            for (unsigned level = 0; level < maps.Levels; ++level)
            {
                const auto pitch = (maps.Width >> level) * 4;
                const auto size = pitch * ((maps.Height >> level) / (maps.Compressed ? 4 : 1));
                renderer.UpdateTexture(texture, level, 0, bytes.first(size), pitch);
                bytes = bytes.subspan(size);
            }
        }
        catch (...)
        {
            renderer.DestroyTexture(texture);
            throw;
        }
        return texture;
    }

    void GoldLibrary::Advance() noexcept
    {
        const auto frame = renderer.GetFrameIndex();
        if (!(requests.load() & Posted) || frame == lastUpload)
            return;
        lastUpload = frame;
        const auto bit = 1u << stagedIndex;
        try
        {
            if (!uploading[0])
            {
                // Reserve at most three high-detail pairs, including this upload.
                const auto mask = resident.load();
                if (std::popcount(mask) >= 3)
                {
                    std::size_t oldest = std::countr_zero(mask);
                    for (auto bits = mask; bits; bits &= bits - 1)
                    {
                        const std::size_t i = std::countr_zero(bits);
                        if (skins[i][0].Last < skins[oldest][0].Last)
                            oldest = i;
                    }
                    resident.fetch_and(~(1u << oldest));
                    Release(skins[oldest][0].Full);
                }
                uploading[0] = Upload(staged, 0);
                if (uploading[0])
                    return;
            }
            else
            {
                uploading[1] = Upload(staged, 1);
                if (uploading[1])
                {
                    auto& target = skins[stagedIndex][0];
                    target.Full = std::exchange(uploading, {});
                    target.Last = frame;
                    resident.fetch_or(bit);
                    foundry::Logger::Info("weapon materials: {} gold {}x{}", GoldMaterial::Weapons[stagedIndex].Name, staged.Width, staged.Height);
                }
            }
        }
        catch (const std::exception& error)
        {
            foundry::Logger::Warn("weapon materials: keeping small gold finish, {}", error.what());
        }
        if (!(resident.load() & bit))
            unavailable.fetch_or(bit);
        Release(uploading);
        requests.fetch_and(~(Posted | bit));
        requests.notify_one();
    }

    void GoldLibrary::Apply(foundry::host::render::DrawCall& draw, std::uint64_t fingerprint, bool world, bool surface) noexcept
    {
        if (!ready.load())
            return;
        const auto route = GoldMaterial::Resolve(fingerprint, world);
        if (!route)
            return;
        const auto i = route->Index;
        const auto& weapon = GoldMaterial::Weapons[i];
        auto& skin = skins[i][route->Stage];
        if (!world)
        {
            skin.Last = renderer.GetFrameIndex();
            Advance();
            if (!skin.Full[0])
                Request(i);
        }
        if ((world || !skin.Full[0]) && !skin.Small[0] && skin.Preview.Levels)
        {
            try
            {
                skin.Small[0] = Upload(skin.Preview, 0);
                if (skin.Small[0])
                    skin.Small[1] = Upload(skin.Preview, 1);
                if (skin.Small[0])
                    foundry::Logger::Info("weapon materials: {} gold world={} stage={} width={}", weapon.Name, world, route->Stage, skin.Preview.Width);
            }
            catch (const std::exception& error)
            {
                foundry::Logger::Warn("weapon materials: original {}, {}", weapon.Name, error.what());
            }
            skin.Preview = {};
        }
        const auto& textures = !world && skin.Full[0] ? skin.Full : skin.Small;
        if (!textures[0])
            return;
        auto& base = draw.Textures[0];
        base.Texture = textures[0];
        base.Sampler.Mipmap = foundry::host::render::MipmapMode::Linear;
        base.Sampler.LevelBias = 0;
        if (surface && textures[1])
            draw.Textures[2] = { .Texture = textures[1], .Sampler = base.Sampler };
    }
}
