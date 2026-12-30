#include <gameplay/material/WeaponMesh.hpp>

#include <foundry/black/FirstPersonMesh.hpp>
#include <foundry/black/PickupModel.hpp>

#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace
{
    using gameplay::material::WeaponMesh;
    using Vertex = black::PickupVertex;           ///< Rigid chart vertex.
    using Order = WeaponMesh::Topology;           ///< Triangle list or triangle strip.
    constexpr Order Strip = Order::TriangleStrip; ///< In-hand primitive order.
    constexpr Order List = Order::Triangles;      ///< Rigid model primitive order.

    /// @param x Horizontal distance in centimetres.
    /// @param y Vertical distance in centimetres.
    /// @param slope Horizontal tilt of the outward normal.
    /// @return Synthetic curved guard samples, one texture unit per centimetre.
    Vertex Point(float x, float y, float slope)
    {
        return { { x * .01f, y * .01f, 0.f }, WeaponMesh::Pack({ slope, 0.f, 1.f }), { x, y } };
    }

    /// @tparam T Elements of a synthetic draw.
    /// @tparam N Input length.
    /// @param data Source storage.
    /// @return Read-only draw bytes.
    template <class T, std::size_t N>
    auto Bytes(const std::array<T, N>& data)
    {
        return std::as_bytes(std::span(data));
    }

    /// @param mesh Output of the subdivision pass.
    /// @param index Vertex to read.
    /// @return Rigid chart data in the renderer layout.
    Vertex Read(const WeaponMesh& mesh, unsigned index)
    {
        RUNNER_CHECK(index < mesh.Vertices.size() / sizeof(Vertex));
        Vertex vertex;
        std::memcpy(&vertex, mesh.Vertices.data() + index * sizeof(Vertex), sizeof(Vertex));
        return vertex;
    }

    /// @param mesh Output geometry.
    /// @param order Expected primitive order.
    /// @param expected Number of refined faces excluding degenerate connectors.
    /// @return Total projected area in square centimetres, with every face winding preserved.
    float Area(const WeaponMesh& mesh, Order order, unsigned expected)
    {
        float area = 0.f;
        unsigned count = 0;
        const auto& indices = mesh.Indices;
        for (unsigned i = 2; i < indices.size(); i += order == Strip ? 1 : 3)
        {
            const unsigned parity = order == Strip ? i & 1 : 0;
            const auto a = indices[i - 2 + parity], b = indices[i - 1 - parity], c = indices[i];
            if (a == b || b == c || a == c)
                continue;
            const auto p = Read(mesh, a).Position;
            const auto q = Read(mesh, b).Position;
            const auto r = Read(mesh, c).Position;
            const auto size = (q[0] - p[0]) * (r[1] - p[1]) - (q[1] - p[1]) * (r[0] - p[0]);
            RUNNER_CHECK(size > 0.f);
            area += size * 5000.f;
            ++count;
        }
        RUNNER_CHECK(count == expected);
        return area;
    }

    /// Exercise a shared curved edge between the two material charts of a cylinder.
    void Seam()
    {
        auto vertices = std::array{
            Point(-1, 0, -.44f), Point(1, 0, .44f), Point(-1, 1, -.44f),
            Point(1, 0, 0), Point(-1, 0, 0), Point(1, -1, 0)
        };
        for (unsigned i = 3; i < vertices.size(); ++i)
            vertices[i].UV[0] += 5.f;
        constexpr std::array<std::uint16_t, 6> Indices = { 0, 1, 2, 3, 4, 5 };
        const auto mesh = WeaponMesh::Refine(Bytes(vertices), Bytes(Indices), sizeof(Vertex), List);
        RUNNER_CHECK(mesh.Vertices.size() == 9 * sizeof(Vertex));
        RUNNER_CHECK(std::memcmp(mesh.Vertices.data(), vertices.data(), sizeof(vertices)) == 0);
        RUNNER_CHECK(std::abs(Area(mesh, List, 5) - 2.f) < .00001f);
        const auto rim = Read(mesh, 6);
        const auto cap = Read(mesh, 7);
        RUNNER_CHECK(rim.Position == cap.Position && rim.Position[2] > .0003f && rim.Position[2] < .0016f);
        RUNNER_CHECK(rim.UV[0] == 0.f && cap.UV[0] == 5.f);
    }

    /// Exercise strip parity, strips connected by degenerates and flat terminal faces.
    void Winding()
    {
        const auto vertices = std::array{
            Point(-1, 0, -.4f), Point(1, 0, .4f), Point(-1, 1, -.4f), Point(1, 1, .4f),
            Point(3, 0, 0), Point(5, 0, 0), Point(3, 1, 0), Point(5, 1, 0)
        };
        constexpr std::array<std::uint16_t, 10> Indices = { 0, 1, 2, 3, 3, 4, 4, 5, 6, 7 };
        const auto mesh = WeaponMesh::Refine(Bytes(vertices), Bytes(Indices), sizeof(Vertex), Strip);
        RUNNER_CHECK(mesh.Vertices.size() == 11 * sizeof(Vertex));
        RUNNER_CHECK(std::abs(Area(mesh, Strip, 8) - 4.f) < .00001f);

        // Three simultaneous splits in a single face.
        const auto disk = std::array{
            Point(-1, 0, -.45f), Point(1, 0, .45f), Vertex{ { 0.f, .0173f, 0.f }, WeaponMesh::Pack({ 0.f, .75f, 1.f }), {} }
        };
        for (const auto order : { Strip, List })
        {
            const auto cap = WeaponMesh::Refine(Bytes(disk), Bytes(Indices).first(6), sizeof(Vertex), order);
            // All three arcs bend in the plane of projection as well. Compare
            // against their actual outline to catch overlap and missing faces.
            constexpr std::array Rim = { 0u, 3u, 1u, 5u, 2u, 4u, 0u };
            float polygon = 0.f;
            for (unsigned i = 1; i < Rim.size(); ++i)
            {
                const auto a = Read(cap, Rim[i - 1]).Position;
                const auto b = Read(cap, Rim[i]).Position;
                polygon += (a[0] * b[1] - a[1] * b[0]) * 5000.f;
            }
            RUNNER_CHECK(std::abs(Area(cap, order, 4) - polygon) < .00001f);
        }
    }

    /// Ignore unused storage and preserve the palette of an animated receiver while a magazine moves separately.
    void Skin()
    {
        using Skin = black::FirstPersonVertex;
        std::array<Skin, 4> data = {};
        data[0].Position[0] = std::numeric_limits<float>::quiet_NaN();
        for (unsigned i = 1; i <= 3; ++i)
        {
            const auto point = Point(i == 2 ? 1 : -1, i == 3 ? 1 : 0, i == 2 ? .5f : -.5f);
            data[i] = { point.Position, { 0, 255, 0, 0 }, { 0, 18, 24, 9 }, point.Normal, point.UV };
        }
        data[3].Rows[1] = 27;
        constexpr std::array<std::uint16_t, 3> Indices = { 1, 2, 3 };
        const auto mesh = WeaponMesh::Refine(Bytes(data), Bytes(Indices), sizeof(Skin), Strip);
        RUNNER_CHECK(mesh.Vertices.size() == 5 * sizeof(Skin));
        Skin centre;
        std::memcpy(&centre, mesh.Vertices.data() + 4 * sizeof(Skin), sizeof(centre));
        RUNNER_CHECK(centre.Rows == data[1].Rows && centre.Weights == data[1].Weights);
        data[2].Rows[1] = 30;
        RUNNER_CHECK(WeaponMesh::Refine(Bytes(data), Bytes(Indices), sizeof(Skin), Strip).Indices.empty());
    }

    /// Verify the original draw survives unsupported or damaged input.
    void Reject()
    {
        auto data = std::array{ Point(0, 0, 0), Point(1, 0, 0), Point(0, 1, 0) };
        std::array<std::uint16_t, 3> indices = { 0, 1, 2 };
        const auto refine = [&]
        {
            return WeaponMesh::Refine(Bytes(data), Bytes(indices), sizeof(Vertex), Strip);
        };
        RUNNER_CHECK(refine().Indices.empty());
        data[1].Normal = WeaponMesh::Pack({ 1.f, 0.f, 0.f });
        RUNNER_CHECK(refine().Indices.empty());
        data[0] = Point(-1, 0, -.45f);
        data[1] = Point(1, 0, .45f);
        RUNNER_CHECK(WeaponMesh::Refine(Bytes(data).first(6), Bytes(indices), sizeof(Vertex), Strip).Indices.empty());
        RUNNER_CHECK(WeaponMesh::Refine(Bytes(data), Bytes(indices), 0, Strip).Indices.empty());
        RUNNER_CHECK(WeaponMesh::Refine(Bytes(data), Bytes(indices).subspan(1), sizeof(Vertex), List).Indices.empty());
        RUNNER_CHECK(WeaponMesh::Refine(Bytes(data), Bytes(indices), sizeof(Vertex), Order::TriangleFan).Indices.empty());
        data[2].UV[1] = std::numeric_limits<float>::infinity();
        RUNNER_CHECK(refine().Indices.empty());
        indices[2] = 12;
        RUNNER_CHECK(refine().Indices.empty());
    }
}

static const runner::tests::Suite SeamTest(BRUNNER_TEST_NAME, "Split geometric edges across UV islands", Seam);
static const runner::tests::Suite WindingTest(BRUNNER_TEST_NAME, "Preserve winding across strip and triangle subdivisions", Winding);
static const runner::tests::Suite SkinTest(BRUNNER_TEST_NAME, "Respect skinned parts and sparse sight data", Skin);
static const runner::tests::Suite RejectTest(BRUNNER_TEST_NAME, "Keep flat and unsupported meshes intact", Reject);
