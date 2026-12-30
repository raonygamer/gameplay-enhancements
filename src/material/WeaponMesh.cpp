#include <gameplay/material/WeaponMesh.hpp>

#include <foundry/black/FirstPersonMesh.hpp>
#include <foundry/black/PickupModel.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <type_traits>

namespace gameplay::material
{
    namespace
    {
        using Vector = WeaponMesh::Direction;                    ///< Bind-space position or normal.
        using Index = std::uint16_t;                             ///< Original index width.
        constexpr auto None = std::numeric_limits<Index>::max(); ///< Missing split or unsupported index.
        constexpr float MinimumBend = .00002f;                   ///< Smaller deviations would mostly magnify quantization.
        constexpr float MaximumBend = .0016f;                    ///< Upper bound on silhouette changes, in metres.

        /// @param a First vector.
        /// @param b Second vector.
        /// @return Vector from @p b to @p a.
        Vector Difference(const Vector& a, const Vector& b) noexcept
        {
            return { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
        }

        /// @param a First vector.
        /// @param b Second vector.
        /// @return Scalar product.
        float Dot(const Vector& a, const Vector& b) noexcept
        {
            return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
        }

        /// @param a First point on a face.
        /// @param b Second point on the face.
        /// @param c Third point on the face.
        /// @return Conservative limit on motion of all edge midpoints. On a thin triangle
        ///         the shortest altitude constrains even the longest edge.
        float Limit(const Vector& a, const Vector& b, const Vector& c) noexcept
        {
            const auto x = Difference(b, a);
            const auto y = Difference(c, a);
            const auto z = Difference(c, b);
            const Vector area = { x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2], x[0] * y[1] - x[1] * y[0] };
            const float longest = std::max({ Dot(x, x), Dot(y, y), Dot(z, z) });
            return longest > 0.f ? .09f * std::sqrt(Dot(area, area) / longest) : 0.f;
        }

        /// @param chord Edge in bind space.
        /// @param a Endpoint normal.
        /// @param b Other endpoint normal.
        /// @return Circular arc sagitta along the bisector. Tangent-plane mismatches
        ///         and sharp corners remain straight.
        Vector Bend(const Vector& chord, const Vector& a, const Vector& b) noexcept
        {
            const float cosine = Dot(a, b);
            if (!(cosine > .05f && cosine < .997f))
                return {};
            const Vector axis = { a[0] + b[0], a[1] + b[1], a[2] + b[2] };
            const float length = std::sqrt(Dot(axis, axis));
            const float amount = Dot(chord, Difference(b, a));
            if (!(std::abs(amount) >= 6.f * MinimumBend && std::abs(Dot(chord, axis)) <= .5f * std::abs(amount)))
                return {};
            const float scale = amount / (4.f * length * (1.f + .5f * length));
            return { axis[0] * scale, axis[1] * scale, axis[2] * scale };
        }

        /// @tparam Vertex Rigid or four-weight vertex.
        /// @param a One endpoint.
        /// @param b Other endpoint.
        /// @return Whether both endpoints are bound to the same animation. Never
        ///         bridge moving parts of a receiver, a magazine or a reload.
        template <class Vertex>
        bool Compatible(const Vertex& a, const Vertex& b) noexcept
        {
            if constexpr (std::is_same_v<Vertex, black::FirstPersonVertex>)
            {
                if (a.Weights != b.Weights)
                    return false;
                for (unsigned i = 0; i < a.Weights.size(); ++i)
                    if (a.Weights[i] && a.Rows[i] != b.Rows[i])
                        return false;
            }
            return true;
        }

        /// One original triangle and its possible new vertices in cyclic edge order.
        struct Face
        {
            std::array<Index, 3> Corners;                    ///< Winding after strip parity is removed.
            std::array<Index, 3> Mid = { None, None, None }; ///< Corner i to corner (i + 1) modulo three.
            float Bound;                                     ///< Safeguard against folding.
        };

        /// One side of a triangle in the welded and unwelded meshes.
        struct Edge
        {
            std::uint32_t Weld; ///< Shared by all UV charts, smoothing groups and both directions.
            std::uint32_t Pair; ///< Original chart, so distinct UVs never merge.
            unsigned Triangle;  ///< Output face assigned this midpoint.
            unsigned Side;      ///< Edge on the face.
        };

        /// @param a First endpoint.
        /// @param b Second endpoint.
        /// @return Ordered pair, identical for reversed edges.
        std::uint32_t Key(Index a, Index b) noexcept
        {
            return static_cast<std::uint32_t>(std::min(a, b)) << 16 | std::max(a, b);
        }

        /// @tparam Vertex Rigid or four-weight vertex.
        /// @param vertices Original stream, with split vertices appended here.
        /// @param faces Faces waiting for their midpoints.
        /// @param edges All occurrences of a single geometric edge, grouped by chart.
        /// @return False when the refined vertices would exceed the index format.
        template <class Vertex>
        bool Split(std::vector<Vertex>& vertices, std::span<Face> faces, std::span<const Edge> edges)
        {
            Vector bend = {};
            float limit = MaximumBend;
            for (const auto edge : edges)
            {
                const auto& a = vertices[edge.Pair >> 16];
                const auto& b = vertices[edge.Pair & 65535];
                if (!Compatible(a, b))
                    return true;
                limit = std::min(limit, faces[edge.Triangle].Bound);
                if (limit < MinimumBend)
                    return true;
                // The cap of a cylinder has flat normals. Its rim must still share
                // the position chosen by the curved side across the UV seam.
                const auto d = Bend(Difference(b.Position, a.Position), WeaponMesh::Unpack(a.Normal), WeaponMesh::Unpack(b.Normal));
                if (Dot(bend, d) < 0.f)
                    return true;
                if (Dot(d, d) > Dot(bend, bend))
                    bend = d;
            }
            const auto length = std::sqrt(Dot(bend, bend));
            if (!(length >= MinimumBend))
                return true;
            const float scale = std::min(1.f, limit / length);
            std::uint32_t last = 0;
            for (const auto edge : edges)
            {
                if (edge.Pair != last)
                {
                    if (vertices.size() >= None)
                        return false;
                    const auto& a = vertices[edge.Pair >> 16];
                    const auto& b = vertices[edge.Pair & 65535];
                    auto midpoint = a;
                    for (unsigned i = 0; i < 3; ++i)
                        midpoint.Position[i] = (a.Position[i] + b.Position[i]) * .5f + scale * bend[i];
                    for (unsigned i = 0; i < 2; ++i)
                        midpoint.UV[i] = (a.UV[i] + b.UV[i]) * .5f;
                    const auto x = WeaponMesh::Unpack(a.Normal);
                    const auto y = WeaponMesh::Unpack(b.Normal);
                    midpoint.Normal = WeaponMesh::Pack({ x[0] + y[0], x[1] + y[1], x[2] + y[2] });
                    vertices.push_back(midpoint);
                    last = edge.Pair;
                }
                faces[edge.Triangle].Mid[edge.Side] = static_cast<Index>(vertices.size() - 1);
            }
            return true;
        }

        /// Preserve the original draw topology so raster and motion observers consume
        /// the same winding, without inserting a degenerate bridge on every face.
        class Triangulator
        {
        public:
            /// @param topology Primitive order declared by BLACK.
            /// @param output Index storage owned by the refined mesh.
            Triangulator(WeaponMesh::Topology topology, std::vector<Index>& output) :
                strip(topology == WeaponMesh::Topology::TriangleStrip),
                result(output)
            {
            }

            /// @param face Source triangle with zero to three split edges.
            void Append(const Face& face)
            {
                const auto& v = face.Corners;
                const auto& m = face.Mid;
                unsigned mask = 0;
                for (unsigned i = 0; i < 3; ++i)
                    mask |= static_cast<unsigned>(m[i] != None) << i;
                if (!mask)
                {
                    Emit(v[0], v[1], v[2]);
                    return;
                }
                if (mask == 7)
                {
                    Emit(v[0], m[0], m[2], m[1], v[2]);
                    Emit(m[0], v[1], m[1]);
                    return;
                }
                // Rotate the triangle so the split edge or pair of edges comes first.
                const bool one = std::has_single_bit(mask);
                const unsigned i = one ? std::countr_zero(mask) : (std::countr_zero(mask ^ 7u) + 1) % 3;
                const unsigned j = (i + 1) % 3, k = (i + 2) % 3;
                if (one)
                    Emit(v[i], m[i], v[k], v[j]);
                else
                    Emit(v[j], m[j], m[i], v[k], v[i]);
            }

        private:
            /// @param a First triangle.
            /// @param b Next corner.
            /// @param c Last corner.
            /// @param d Optional second triangle.
            /// @param e Optional third triangle.
            void Emit(Index a, Index b, Index c, Index d = None, Index e = None)
            {
                if (!strip)
                {
                    result.insert(result.end(), { a, b, c });
                    if (d != None)
                        result.insert(result.end(), { c, b, d });
                    if (e != None)
                        result.insert(result.end(), { c, d, e });
                    return;
                }
                const auto n = result.size();
                if (n)
                {
                    if (d == None && result[n - 2 + (n & 1)] == a && result[n - 1 - (n & 1)] == b)
                    {
                        result.push_back(c);
                        return;
                    }
                    result.push_back(result.back());
                    result.push_back(a);
                    if (n & 1)
                        result.push_back(a);
                }
                result.insert(result.end(), { a, b, c });
                if (d != None)
                    result.push_back(d);
                if (e != None)
                    result.push_back(e);
            }

            bool strip;                 ///< Whether the consumer advances one corner per triangle.
            std::vector<Index>& result; ///< One draw's final primitive order.
        };

        /// @tparam Vertex Rigid or skinned vertex type selected by the validated binding.
        /// @param source Interleaved vertices including any inactive slots.
        /// @param indices Primitive stream in the order submitted to the GPU.
        /// @param topology Triangle strip or triangle list.
        /// @return Refined mesh, or no replacement for malformed or flat data.
        template <class Vertex>
        WeaponMesh Subdivide(std::span<const std::byte> source, std::span<const Index> indices, WeaponMesh::Topology topology)
        {
            const auto count = source.size() / sizeof(Vertex);
            std::vector<Vertex> vertices(count);
            std::memcpy(vertices.data(), source.data(), source.size());

            // Only referenced vertices contain vertex data. Relocated first-person
            // strips may occupy holes between the sights and the body of the gun.
            std::vector<Index> used(indices.begin(), indices.end());
            std::ranges::sort(used);
            used.erase(std::unique(used.begin(), used.end()), used.end());
            if (used.back() >= count)
                return {};
            for (auto i : used)
            {
                const auto& vertex = vertices[i];
                for (float p : vertex.Position)
                    if (!(std::abs(p) <= 4.f))
                        return {};
                for (float uv : vertex.UV)
                    if (!(std::abs(uv) <= 32.f))
                        return {};
            }
            const auto point = [&](Index i)
            {
                return vertices[i].Position;
            };
            std::ranges::sort(used, {}, point);
            std::vector<Index> weld(count);
            auto joint = used.front();
            for (auto i : used)
            {
                if (point(i) != point(joint))
                    joint = i;
                weld[i] = joint;
            }

            const bool strip = topology == WeaponMesh::Topology::TriangleStrip;
            std::vector<Face> faces;
            std::vector<Edge> edges;
            faces.reserve(indices.size());
            edges.reserve(indices.size() * 3);
            for (unsigned i = 2; i < indices.size(); i += strip ? 1 : 3)
            {
                const unsigned parity = strip ? i & 1 : 0;
                const Index a = indices[i - 2 + parity], b = indices[i - 1 - parity], c = indices[i];
                if (a == b || b == c || c == a)
                    continue;
                const auto id = static_cast<unsigned>(faces.size());
                auto& face = faces.emplace_back();
                face.Corners = { a, b, c };
                face.Bound = Limit(point(a), point(b), point(c));
                for (unsigned side = 0; side < 3; ++side)
                {
                    const auto from = face.Corners[side];
                    const auto to = face.Corners[(side + 1) % 3];
                    edges.push_back({ Key(weld[from], weld[to]), Key(from, to), id, side });
                }
            }
            // Group by geometric edge first and preserve the two charts along a
            // texture seam. The displacement is shared, normals and UVs stay split.
            std::ranges::sort(edges, [](const Edge& a, const Edge& b)
            {
                return a.Weld == b.Weld ? a.Pair < b.Pair : a.Weld < b.Weld;
            });
            vertices.reserve(std::min<std::size_t>(None, count * 2));
            std::size_t first = 0;
            while (first < edges.size())
            {
                auto end = first + 1;
                while (end < edges.size() && edges[end].Weld == edges[first].Weld)
                    ++end;
                if (!Split(vertices, faces, std::span(edges).subspan(first, end - first)))
                    return {};
                first = end;
            }
            if (vertices.size() == count)
                return {};

            WeaponMesh result;
            result.Vertices.resize(vertices.size() * sizeof(Vertex));
            std::memcpy(result.Vertices.data(), vertices.data(), result.Vertices.size());
            result.Indices.reserve(indices.size() * 2);
            Triangulator output(topology, result.Indices);
            for (const auto& face : faces)
                output.Append(face);
            return result;
        }
    }

    WeaponMesh::Direction WeaponMesh::Unpack(std::uint32_t word) noexcept
    {
        const auto bits = static_cast<std::int32_t>(word);
        return { (bits << 21 >> 21) / 1023.f, (bits << 10 >> 21) / 1023.f, (bits >> 22) / 511.f };
    }

    std::uint32_t WeaponMesh::Pack(const Direction& normal) noexcept
    {
        const float length = std::max(1e-8f, std::sqrt(Dot(normal, normal)));
        const auto value = [length](float x, unsigned limit)
        {
            return static_cast<unsigned>(std::lround(x / length * limit)) & (limit * 2 + 1);
        };
        return value(normal[0], 1023) | value(normal[1], 1023) << 11 | value(normal[2], 511) << 22;
    }

    WeaponMesh WeaponMesh::Refine(std::span<const std::byte> vertices, std::span<const std::byte> indices, std::size_t stride, Topology topology)
    {
        if ((stride != sizeof(black::FirstPersonVertex) && stride != sizeof(black::PickupVertex)) ||
            (topology != Topology::TriangleStrip && topology != Topology::Triangles) ||
            vertices.size() < 3 * stride || vertices.size() % stride || vertices.size() / stride >= None ||
            indices.size() < 3 * sizeof(Index) || indices.size() > None * sizeof(Index) || indices.size() % sizeof(Index) ||
            (topology == Topology::Triangles && indices.size() % (3 * sizeof(Index))))
            return {};
        std::vector<Index> order(indices.size() / sizeof(Index));
        std::memcpy(order.data(), indices.data(), indices.size());
        if (stride == sizeof(black::FirstPersonVertex))
            return Subdivide<black::FirstPersonVertex>(vertices, order, topology);
        return Subdivide<black::PickupVertex>(vertices, order, topology);
    }
}
