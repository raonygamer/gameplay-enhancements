#include <gameplay/GlockMesh.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <runner/package/Input.hpp>

namespace gameplay
{
    namespace
    {
        /// @param data Original draw bytes.
        /// @return FNV-1a signature used to reject other meshes with the same count.
        std::uint64_t Signature(std::span<const std::byte> data) noexcept
        {
            std::uint64_t hash = 14695981039346656037ULL;
            for (auto byte : data)
                hash = (hash ^ std::to_integer<unsigned>(byte)) * 1099511628211ULL;
            return hash;
        }

        /// @param word Signed NV2A normal components.
        /// @return Object-space direction before interpolation.
        std::array<float, 3> Unpack(std::uint32_t word) noexcept
        {
            const auto bits = static_cast<std::int32_t>(word);
            return { (bits << 21 >> 21) / 1023.f, (bits << 10 >> 21) / 1023.f, (bits >> 22) / 511.f };
        }

        /// @param n Interpolated direction.
        /// @return Normalized components packed for BLACK's vertex program.
        std::uint32_t Pack(const std::array<float, 3>& n) noexcept
        {
            const float length = std::max(1e-8f, std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]));
            const auto value = [length](float x, unsigned limit)
            {
                return static_cast<unsigned>(std::lround(x / length * limit)) & (limit * 2 + 1);
            };
            return value(n[0], 1023) | value(n[1], 1023) << 11 | value(n[2], 511) << 22;
        }
    }

    void GlockMesh::PlateSlide(std::uint32_t& pixel, unsigned x, unsigned y) noexcept
    {
        const bool side = y < 17 && x < 61;
        const bool top = y >= 105 && y <= 123 && !(x >= 26 && x <= 39 && y <= 119);
        const bool front = x <= 16 && y >= 27 && y < 47;
        const bool rear = x >= 22 && x <= 32 && y >= 53 && y < 71;
        if (!side && !top && !front && !rear)
            return;
        const auto shade = (pixel >> 8) & 255u;
        if (shade < 32)
            return;
        const auto red = std::min(255u, shade * 3);
        pixel = 0xDD000000u | (red << 16) | (red * 3 / 4 << 8) | red * 7 / 20;
    }

    bool GlockMesh::Read(const runner::package::Path& file)
    {
        runner::package::Input input(file, std::ios::binary);
        std::array<std::uint32_t, 3> header;
        if (!input.read(reinterpret_cast<char*>(header.data()), sizeof(header)) || header != std::array<std::uint32_t, 3>{ 0x32305655, 26359, StripCount })
            return false;
        std::vector<Sample> layout(header[1]);
        std::vector<std::uint16_t> strip(StripCount);
        if (!input.read(reinterpret_cast<char*>(layout.data()), layout.size() * sizeof(Sample)) ||
            !input.read(reinterpret_cast<char*>(strip.data()), strip.size() * 2) || input.peek() != std::char_traits<char>::eof())
            return false;
        if (std::ranges::max(strip) >= layout.size() || !std::ranges::all_of(layout, [](const Sample& sample)
        {
            return sample.Face < 2559 && (sample.Barycentric & 7) + (sample.Barycentric >> 3) <= 4;
        }))
            return false;
        vertices.resize(layout.size());
        original.resize(OriginalCount * 2);
        samples.swap(layout);
        indices.swap(strip);
        return true;
    }

    bool GlockMesh::Prepare(const foundry::host::render::DrawCall& draw) noexcept
    {
        const auto bytes = draw.Vertices[0];
        if (draw.Count != OriginalCount || draw.WideIndices || draw.Pipeline.PrimitiveTopology != foundry::host::render::Topology::TriangleStrip ||
            draw.Pipeline.BindingCount != 1 || draw.Pipeline.Bindings[0].Stride != sizeof(Vertex) ||
            draw.Indices.size() != OriginalCount * 2 || bytes.size() != 2636 * sizeof(Vertex) || original.empty())
            return false;
        if (samples.empty())
            return !std::memcmp(draw.Indices.data(), original.data(), original.size());

        // Captured first-person batches for standard and silver have identical skinned data. Verify both before reading any face.
        if (Signature(draw.Indices) != 0x128A42C8D4143D06ULL || Signature(bytes) != 0x08FF0B9ECF87A460ULL)
            return false;
        std::array<std::uint16_t, OriginalCount> strip;
        std::memcpy(strip.data(), draw.Indices.data(), draw.Indices.size());
        std::array<std::array<std::uint16_t, 3>, 2559> faces;
        std::size_t count = 0;
        for (std::size_t i = 2; i < strip.size(); ++i)
        {
            const auto a = strip[i - 2 + (i & 1)], b = strip[i - 1 - (i & 1)], c = strip[i];
            if (a == b || a == c || b == c)
                continue;
            if (count >= faces.size() || std::max({ a, b, c }) >= 2636)
                return false;
            faces[count++] = { a, b, c };
        }
        if (count != faces.size())
            return false;
        for (std::size_t i = 0; i < samples.size(); ++i)
        {
            const auto& sample = samples[i];
            const auto& face = faces[sample.Face];
            const unsigned a = sample.Barycentric & 7, b = sample.Barycentric >> 3;
            const std::array<unsigned, 3> weights = { a, b, 4 - a - b };
            auto& result = vertices[i];
            result = {};
            unsigned largest = 0;
            std::array<float, 3> normal = {};
            for (unsigned j = 0; j < 3; ++j)
            {
                if (!weights[j])
                    continue;
                Vertex source;
                std::memcpy(&source, bytes.data() + face[j] * sizeof(Vertex), sizeof(Vertex));
                // Each triangle is rigid. Only 19 original triangles mix 254/255
                // with 255/255 on the same primary row. Keep the nearest binding.
                if (weights[j] > largest)
                {
                    result.Skin = source.Skin;
                    largest = weights[j];
                }
                const auto n = Unpack(source.Normal);
                for (unsigned axis = 0; axis < 3; ++axis)
                {
                    result.Position[axis] += source.Position[axis] * (weights[j] * .25f);
                    normal[axis] += n[axis] * weights[j];
                }
            }
            for (unsigned axis = 0; axis < 3; ++axis)
                result.Position[axis] += sample.Offset[axis] * 1e-7f;
            result.Normal = Pack(normal);
            result.UV = { sample.UV[0] / 65535.f, sample.UV[1] / 65535.f - 1.f };
        }
        std::memcpy(original.data(), draw.Indices.data(), original.size());
        samples.clear();
        return true;
    }
}
