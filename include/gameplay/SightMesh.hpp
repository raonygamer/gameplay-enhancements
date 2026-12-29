#pragma once

#include <gameplay/Export.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace gameplay
{
    /// Refines supported weapon meshes as their model files stream in.
    class GAMEPLAY_API SightMesh
    {
    public:
        /// Centre of the MP5 rear aperture in bind space, in metres.
        static constexpr std::array<float, 3> MP5Rear = { .00022f, .11760f, -.06584f };
        /// Centre of the AK rear leaf's upper edge in bind space, in metres.
        static constexpr std::array<float, 3> AKRear = { .000026f, .102200f, .150736f };
        /// Centre of the AK blade's top in bind space, in metres.
        static constexpr std::array<float, 3> AKFront = { -.000262f, .102638f, .558510f };
        /// Centre of the G36C's upper aperture, in metres.
        static constexpr std::array<float, 3> G36CRear = { 0.f, .12262f, -.05914f };
        /// Tip of the G36C post inside the front hood, in metres.
        static constexpr std::array<float, 3> G36CFront = { -.000026f, .120313f, .249f };

        /// Centres of the two M16 rear apertures in bind-space metres.
        static constexpr std::array<float, 3> M16Rear = { -.000287f, .14905f, -.043261f };
        /// The bonus rifle has a slightly offset receiver.
        static constexpr std::array<float, 3> BonusRear = { -.000153f, .149069f, -.04321f };
        /// Rear window centre on the P90, in bind-space metres.
        static constexpr std::array<float, 3> Window = { -.00035f, .149f, -.009f };
        /// Distance from the rear to the front window.
        static constexpr float Tunnel = .068f;
        /// Half-width of the clear aperture in metres.
        static constexpr float Width = .0096f;
        /// Half-height of the clear aperture in metres.
        static constexpr float Height = .007f;
        /// Unique index count of the P90 with its sight fitted.
        static constexpr unsigned Equipped = 4986 + (7 * 8 + 5 * 6 + 4 * 12) * 6;

        /// @param model Stream key or weapon definition.
        /// @return Whether the model uses the ring sight.
        /// @note The silver BG1_P95 stream equips the BG1_P90 definition.
        static bool IsP90(std::uint64_t model) noexcept;

        /// @param size Bytes returned by a single disc read.
        /// @return Whether the file could be a supported first-person weapon.
        static bool MatchesSize(std::size_t size) noexcept;

        /// @param package Complete, unrelocated first-person model file.
        /// @return Modified range, empty for an unknown or already modified mesh.
        static std::span<std::byte> Open(std::span<std::byte> package) noexcept;

        /// @param geometry Unrelocated stage geometry dictionary up to the texture section.
        /// @return Modified SPAS-12 range covering both world detail levels, or empty for other meshes.
        static std::span<std::byte> OpenWorld(std::span<std::byte> geometry) noexcept;

    private:
        /// @param bytes Original model or draw data.
        /// @return FNV-1a signature for known geometry.
        static std::uint64_t Fingerprint(std::span<const std::byte> bytes) noexcept;

        /// @param normal Address of a packed 11:11:10 normal.
        /// @param plate Turn the butt plate down instead of swinging an arm back.
        static void RotateStockNormal(std::byte* normal, bool plate) noexcept;

        static constexpr unsigned MP5Count = 7042;   ///< Original MP5 strip length in indices.
        static constexpr unsigned AKCount = 5878;    ///< Original AK-47 strip length in indices.
        static constexpr unsigned G36CCount = 6856;  ///< Original G36C strip length in indices.
        static constexpr unsigned SPASCount = 5156;  ///< Original SPAS-12 strip length in indices.
        static constexpr unsigned P90Count = 4985;   ///< Original P90 strip length in indices.
        static constexpr unsigned M16Count = 5679;   ///< Original M16 strip length in indices.
        static constexpr unsigned BonusCount = 6966; ///< Original M16A2 strip length in indices.
        /// Size of a skinned vertex in the first-person models.
        static constexpr unsigned Stride = 36;
        /// First index in the weapon batch. Earlier slots are available for the new geometry.
        static constexpr unsigned First = 1465;
        /// Vertex slots reserved for the relocated strip.
        static constexpr unsigned Skip = 1024;

        /// @param x Horizontal normal component.
        /// @param y Vertical normal component.
        /// @return Packed 11:11:10 normal in the plane of a sight.
        static std::uint32_t Normal(float x, float y) noexcept;

        /// @param vertices Weapon batch, independent of the arms.
        /// @param indices Copy of the original strip with space for the additional geometry.
        /// @return Length of the strip including the new aperture.
        static std::uint16_t RoundMP5(std::byte* vertices, std::span<std::uint16_t> indices) noexcept;

        /// @param vertices Weapon batch, independent of the arms.
        /// @param indices Copy of the original strip with space for the additional geometry.
        /// @return Length of the strip including the new post and notch.
        static std::uint16_t ShapeAK47(std::byte* vertices, std::span<std::uint16_t> indices) noexcept;

        /// @param vertices SPAS-12 weapon batch.
        /// @param indices Original strip with space for the hinge.
        /// @param first First free vertex for the hinge.
        /// @param silver Whether the model uses the alternate vertex order.
        /// @return Strip length after adding the pivot.
        static std::uint16_t UnfoldSPAS(std::byte* vertices, std::span<std::uint16_t> indices, unsigned first, bool silver) noexcept;

        /// @param vertices M16 weapon batch.
        /// @param indices Relocated strip for the revised aperture.
        /// @param first First available vertex slot.
        /// @param bonus Whether the model is the bonus variant.
        /// @return Length of the new strip.
        static std::uint16_t RoundM16(std::byte* vertices, std::span<std::uint16_t> indices, unsigned first, bool bonus) noexcept;

        /// @param vertices P90 weapon batch.
        /// @param indices Relocated strip for the sight and mount.
        /// @return Total number of indices including the optic.
        static std::uint16_t MountP90(std::byte* vertices, std::span<std::uint16_t> indices) noexcept;

        /// @param vertices G36C vertex batch, independent of the arms.
        /// @param indices Copy of the original strip with space for the post.
        /// @return Length of the strip including the new post.
        static std::uint16_t ShapeG36C(std::byte* vertices, std::span<std::uint16_t> indices) noexcept;
    };
}
