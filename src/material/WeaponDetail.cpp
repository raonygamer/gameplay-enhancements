#include <gameplay/material/WeaponDetail.hpp>

#include <gameplay/material/GoldMaterial.hpp>
#include <gameplay/material/WeaponMesh.hpp>
#include <gameplay/material/WeaponSurface.hpp>

#include <foundry/Logger.hpp>
#include <foundry/host/Context.hpp>
#include <foundry/host/nv2a/TextureFormat.hpp>
#include <foundry/host/render/Renderer.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <thread>

namespace gameplay::material
{
    namespace
    {
        namespace gpu = foundry::host::render;
        namespace nv = foundry::host::nv2a;

        /// One distinct rigid LOD, equipped model or skinned attachment.
        struct Shape
        {
            unsigned Stride = 0;             ///< Source vertex size, zero if unused.
            gpu::Topology Order = {};        ///< Draw order.
            std::vector<std::byte> Vertices; ///< Exact source binding.
            std::vector<std::byte> Indices;  ///< Original draw order.
            WeaponMesh Mesh;                 ///< Refined binding and matching strip.
            gpu::BufferHandle Buffer;        ///< Persistent GPU copy if supported.

            /// @param draw Draw after the grip and sight adjustments.
            /// @return Whether the cached geometry can serve this draw.
            bool Matches(const gpu::DrawCall& draw) const noexcept
            {
                return Stride == draw.Pipeline.Bindings[0].Stride && Order == draw.Pipeline.PrimitiveTopology &&
                       Vertices.size() == draw.Vertices[0].size() && Indices.size() == draw.Indices.size() &&
                       !std::memcmp(Indices.data(), draw.Indices.data(), Indices.size()) &&
                       !std::memcmp(Vertices.data(), draw.Vertices[0].data(), Vertices.size());
            }
        };

        /// One of two UV layouts and two standard finishes.
        struct Atlas
        {
            bool Requested = false;      ///< Avoid resubmitting unsupported native data.
            std::uint64_t Frame = 0;     ///< Last observed use.
            std::size_t Bytes = 0;       ///< Mip chain residency.
            std::size_t Deferred = 0;    ///< Bytes needed when the visible set leaves no room.
            gpu::TextureHandle Colour;   ///< Base and specular strength.
            gpu::TextureHandle Detail;   ///< Normal, roughness and ambient occlusion.
            std::array<Shape, 4> Shapes; ///< Body, attachments and rigid variants.
        };

        /// One producer and one worker exchange ownership through Phase only.
        struct Request
        {
            /// The thread allowed to read and change each request.
            enum class Phase
            {
                Free,   ///< Recording can submit.
                Posted, ///< Worker can read snapshots and build results.
                Ready   ///< Recording can consume results.
            };
            std::atomic<Phase> Status = Phase::Free; ///< Publication barrier.
            Atlas* Target = nullptr;                 ///< Optional atlas awaiting upload.
            Shape* Geometry = nullptr;               ///< Optional mesh awaiting upload.
            std::uint64_t Key = 0;                   ///< Fingerprint of the original texture.
            unsigned Width = 0;                      ///< Width before reconstruction.
            unsigned Height = 0;                     ///< Height before reconstruction.
            unsigned Format = 0;                     ///< NV2A texture encoding.
            bool World = false;                      ///< True for a stage dictionary atlas.
            std::vector<std::byte> Source;           ///< Native top level, independent of title memory lifetime.
            WeaponSurface Maps;                      ///< Reconstructed materials awaiting upload.
            WeaponMesh Mesh;                         ///< Refined geometry awaiting upload.
        };

        /// @param renderer Graphics recorder.
        /// @param maps Complete output mip chains.
        /// @param detail Whether to upload the packed surface parameters.
        /// @return Immutable texture handle or an empty handle on allocation failure.
        gpu::TextureHandle Upload(gpu::Renderer& renderer, const WeaponSurface& maps, bool detail)
        {
            auto bytes = std::span(detail ? maps.Detail : maps.Colour);
            if (bytes.empty())
                return {};
            const bool packed = detail && maps.Compressed;
            const auto texture = renderer.CreateTexture({ .Size = { maps.Width, maps.Height }, .Levels = maps.Levels, .PixelFormat = packed ? gpu::Format::BC3 : gpu::Format::BGRA8 });
            if (!texture)
                return {};
            try
            {
                for (unsigned level = 0; level < maps.Levels; ++level)
                {
                    const auto pitch = (maps.Width >> level) * 4;
                    const auto size = pitch * ((maps.Height >> level) / (packed ? 4 : 1));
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
    }

    /// All recording-side state has a fixed location. A level transition may
    /// invalidate title addresses but cannot invalidate a pending request.
    struct WeaponDetail::State
    {
        foundry::host::Context& Host;                                ///< Borrowed for the observer lifetime.
        gpu::Renderer& Renderer;                                     ///< Recording thread only.
        const bool Compressed;                                       ///< BC3 supported by the selected backend.
        std::array<Atlas, GoldMaterial::Weapons.size() * 4> Atlases; ///< Keyed by layout and finish.
        std::array<Request, 3> Requests;                             ///< First entry reserved for first-person draws.
        std::uint64_t Frame = 0;                                     ///< Upload at most one prepared pair per frame.
        static constexpr std::size_t Budget = 80 * 1024 * 1024;      ///< GPU texture budget in bytes.
        std::size_t Resident = 0;                                    ///< Mip chain bytes.
        std::atomic<unsigned> Serial = 0;                            ///< Wake generation, including shutdown.
        std::jthread Worker;                                         ///< Owns posted requests until ready.

        /// @param host Active GPU services.
        explicit State(foundry::host::Context& host) :
            Host(host),
            Renderer(*host.Renderer),
            Compressed(Renderer.GetCapabilities().BlockCompression),
            Worker([this](std::stop_token stop)
        {
            Prepare(stop);
        })
        {
        }

        /// Join before retiring any snapshots or GPU handles.
        ~State()
        {
            Worker.request_stop();
            Wake();
            Worker.join();
            for (auto& atlas : Atlases)
            {
                Release(atlas);
                for (const auto& shape : atlas.Shapes)
                    Renderer.DestroyBuffer(shape.Buffer);
            }
        }

        /// Notify even if a request races the worker entering its wait.
        void Wake() noexcept
        {
            Serial.fetch_add(1);
            Serial.notify_one();
        }

        /// @param stop Cancels pending work on teardown.
        void Prepare(std::stop_token stop) noexcept
        {
            std::vector<std::uint32_t> pixels;
            for (;;)
            {
                const auto serial = Serial.load();
                for (auto& request : Requests)
                {
                    if (stop.stop_requested())
                        return;
                    if (request.Status.load() != Request::Phase::Posted)
                        continue;
                    try
                    {
                        if (request.Target && nv::TextureCache::Fingerprint(request.Source, {}) == request.Key)
                        {
                            const auto format = nv::GetTextureFormatInfo(request.Format);
                            nv::DecodeLevel(*format, request.Source, request.Width, request.Height, 1, 0, {}, pixels);
                            // Only the MG5's world atlas uses one-bit checkerboard
                            // alpha as a material effect rather than coverage.
                            constexpr auto Magnum = GoldMaterial::Index(*black::ResourceKey::Encode("BG1_MGN"));
                            if (format->Encoding == nv::TexelEncoding::DXT1 && request.Key == GoldMaterial::Weapons[Magnum].World.Source)
                                WeaponSurface::FillStipple(pixels, request.Width, request.Height);
                            if (request.World && format->Encoding == nv::TexelEncoding::DXT3)
                                WeaponSurface::ResolveDither(pixels, request.Width, request.Height);
                            request.Maps = WeaponSurface::Refine(pixels, request.Width, request.Height, Compressed);
                        }
                        if (const auto* shape = request.Geometry)
                            request.Mesh = WeaponMesh::Refine(shape->Vertices, shape->Indices, shape->Stride, shape->Order);
                    }
                    catch (const std::exception& error)
                    {
                        foundry::Logger::Warn("weapon detail: {}", error.what());
                    }
                    request.Status.store(Request::Phase::Ready);
                }
                Serial.wait(serial);
            }
        }

        /// @param atlas Native image evicted outside the active working set.
        void Release(Atlas& atlas)
        {
            Renderer.DestroyTexture(atlas.Colour);
            Renderer.DestroyTexture(atlas.Detail);
            Resident -= atlas.Bytes;
            atlas.Colour = {};
            atlas.Detail = {};
            atlas.Bytes = 0;
            atlas.Requested = false;
            atlas.Deferred = 0;
        }

        /// @param bytes Combined size of the prepared mip chains.
        /// @return Whether enough inactive maps can be evicted without touching recent draws.
        bool Fits(std::size_t bytes) const noexcept
        {
            auto available = Budget - Resident;
            if (available >= bytes)
                return true;
            for (const auto& atlas : Atlases)
                if (atlas.Bytes && atlas.Frame + 3 < Frame)
                {
                    available += atlas.Bytes;
                    if (available >= bytes)
                        return true;
                }
            return false;
        }

        /// @param bytes Combined GPU allocation required for both mip chains.
        /// @return Whether space is available without evicting active textures.
        bool Reserve(std::size_t bytes)
        {
            if (!Fits(bytes))
                return false;
            while (Resident + bytes > Budget)
            {
                Atlas* oldest = nullptr;
                for (auto& atlas : Atlases)
                    if (atlas.Bytes && atlas.Frame + 3 < Frame && (!oldest || atlas.Frame < oldest->Frame))
                        oldest = &atlas;
                if (!oldest)
                    return false;
                Release(*oldest);
            }
            return true;
        }

        /// Transfer the next complete result to the graphics recorder.
        void Advance()
        {
            for (auto& request : Requests)
            {
                if (request.Status.load() != Request::Phase::Ready)
                    continue;
                auto* atlas = request.Target;
                auto* shape = request.Geometry;
                try
                {
                    const auto bytes = request.Maps.Colour.size() + request.Maps.Detail.size();
                    if (atlas && bytes && !Reserve(bytes))
                        atlas->Deferred = bytes;
                    else if (atlas && bytes)
                    {
                        atlas->Colour = Upload(Renderer, request.Maps, false);
                        if (atlas->Colour)
                        {
                            Resident += bytes;
                            atlas->Bytes = bytes;
                            atlas->Detail = Upload(Renderer, request.Maps, true);
                        }
                    }
                    if (shape && !request.Mesh.Vertices.empty())
                    {
                        const auto buffer = Renderer.CreateBuffer(request.Mesh.Vertices.size());
                        if (buffer)
                        {
                            shape->Buffer = buffer;
                            Renderer.UpdateBuffer(buffer, 0, request.Mesh.Vertices);
                        }
                        shape->Mesh = std::move(request.Mesh);
                    }
                }
                catch (const std::exception& error)
                {
                    foundry::Logger::Warn("weapon detail: upload failed, {}", error.what());
                }
                request.Mesh = {};
                request.Maps = {};
                request.Status.store(Request::Phase::Free);
                break;
            }
        }

        /// @param atlas Recording-side cache entry.
        /// @param shape Empty mesh slot if the draw needs refinement.
        /// @param stage Native texture address and compressed format.
        /// @param key Exact atlas fingerprint.
        /// @param world Whether the selected UV layout comes from the stage dictionary.
        /// @param draw Source data borrowed only during recording.
        void Submit(Atlas& atlas, Shape* shape, const nv::TextureStageState& stage, std::uint64_t key, bool world, const gpu::DrawCall& draw)
        {
            const auto stride = draw.Pipeline.Bindings[0].Stride;
            for (unsigned i = stride == 36 ? 0 : 1; i < Requests.size(); ++i)
            {
                auto& request = Requests[i];
                if (request.Status.load() != Request::Phase::Free)
                    continue;
                request.Target = nullptr;
                request.Geometry = nullptr;
                request.Key = key;
                request.World = world;
                if (!atlas.Requested)
                {
                    request.Width = 1u << (stage.Format >> 20 & 15);
                    request.Height = 1u << (stage.Format >> 24 & 15);
                    request.Format = stage.Format >> 8 & 255;
                    const auto format = nv::GetTextureFormatInfo(request.Format);
                    if (format && request.Width * request.Height <= WeaponSurface::Limit && format->Layout == nv::TextureLayout::Compressed)
                    {
                        request.Source.resize(nv::LevelBytes(*format, request.Width, request.Height, 1));
                        if (Host.Runner.Machine->ReadMemory(stage.Address, request.Source))
                            request.Target = &atlas;
                    }
                }
                if (shape)
                {
                    shape->Vertices.assign(draw.Vertices[0].begin(), draw.Vertices[0].end());
                    shape->Indices.assign(draw.Indices.begin(), draw.Indices.end());
                    shape->Stride = stride;
                    shape->Order = draw.Pipeline.PrimitiveTopology;
                    request.Geometry = shape;
                }
                atlas.Requested = true;
                request.Status.store(Request::Phase::Posted);
                Wake();
                break;
            }
        }

        /// @param registers Original material state.
        /// @param draw Draw being prepared for scene observers.
        /// @param spare Whether stage two is available.
        void Apply(const nv::Kelvin& registers, gpu::DrawCall& draw, bool spare)
        {
            const auto stride = draw.Pipeline.Bindings[0].Stride;
            if ((stride != 36 && stride != 24) || !draw.Textures[0].Texture || draw.Pipeline.BindingCount != 1)
                return;
            const auto stage = nv::TextureStageState::Capture(registers, 0);
            auto& cache = Host.GPU->GetTextureCache();
            const auto key = cache.FindFingerprint(stage);
            if (!key)
                return;
            const auto route = GoldMaterial::Resolve(*key, stride == 24);
            if (!route)
                return;
            const auto& weapon = GoldMaterial::Weapons[route->Index];
            if (stride == 36 && weapon.Name == "BG1_GK1")
                return;
            const auto frame = Renderer.GetFrameIndex();
            if (Frame != frame)
            {
                Frame = frame;
                Advance();
            }
            const auto texture = cache.Texture(stage, frame);
            if (texture.OverrideLevels || texture.Texture != draw.Textures[0].Texture)
                return;
            const auto& layout = route->Stage ? weapon.World : weapon.Held;
            auto& atlas = Atlases[route->Index * 4 + unsigned(route->Stage) * 2 + unsigned(*key != layout.Target)];
            // A full cache is temporary. Retry only once room exists, without
            // resubmitting the same texture every frame while the view is busy.
            if (atlas.Frame != Frame && atlas.Deferred && Fits(atlas.Deferred))
            {
                atlas.Deferred = 0;
                atlas.Requested = false;
            }
            atlas.Frame = Frame;
            Shape* empty = nullptr;
            if (!draw.WideIndices && draw.Count <= 32768 && draw.Count >= 3 && draw.Indices.size() == draw.Count * 2 &&
                !draw.Vertices[0].empty() && draw.Vertices[0].size() <= stride * 8192u)
            {
                for (auto& shape : atlas.Shapes)
                {
                    if (!shape.Stride)
                    {
                        empty = &shape;
                        break;
                    }
                    if (!shape.Matches(draw))
                        continue;
                    if (!shape.Mesh.Vertices.empty())
                    {
                        draw.Vertices[0] = shape.Mesh.Vertices;
                        draw.VertexBuffers[0] = { shape.Buffer, 0 };
                        draw.Indices = std::as_bytes(std::span(shape.Mesh.Indices));
                        draw.Count = static_cast<std::uint32_t>(shape.Mesh.Indices.size());
                    }
                    break;
                }
            }
            if (empty || !atlas.Requested)
                Submit(atlas, empty, stage, *key, route->Stage, draw);
            if (atlas.Colour)
            {
                auto& base = draw.Textures[0];
                base.Texture = atlas.Colour;
                base.Sampler.Mipmap = gpu::MipmapMode::Linear;
                base.Sampler.LevelBias = 0;
                if (spare && atlas.Detail && !draw.Textures[2].Texture)
                    draw.Textures[2] = { .Texture = atlas.Detail, .Sampler = base.Sampler };
            }
        }
    };

    WeaponDetail::WeaponDetail(foundry::host::Context& host) noexcept
    {
        try
        {
            if (host.GPU && host.Renderer && host.Runner.Machine)
                state = std::make_unique<State>(host);
        }
        catch (const std::exception& error)
        {
            foundry::Logger::Warn("weapon detail: {}", error.what());
        }
    }

    WeaponDetail::~WeaponDetail() = default;

    void WeaponDetail::Apply(const nv::Kelvin& registers, gpu::DrawCall& draw, bool spare) noexcept
    {
        if (!state)
            return;
        try
        {
            state->Apply(registers, draw, spare);
        }
        catch (const std::exception& error)
        {
            foundry::Logger::Warn("weapon detail: draw unchanged, {}", error.what());
        }
    }
}
