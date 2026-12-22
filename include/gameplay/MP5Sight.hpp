#pragma once

#include <array>
#include <cstddef>
#include <span>

namespace gameplay
{
    /// Opens the MP5's rear drum in the first-person model as it streams in.
    struct MP5Sight
    {
        /// Centre of the aperture in bind space, in metres.
        static constexpr std::array<float, 3> Rear = { .00022f, .11760f, -.06584f };

        /// @param size Bytes returned by a single disc read.
        /// @return Whether the file could be either MP5 finish.
        static bool MatchesSize(std::size_t size) noexcept;

        /// @param package Complete, unrelocated first-person model file.
        /// @return Modified range, empty for an unknown or already modified mesh.
        static std::span<std::byte> Open(std::span<std::byte> package) noexcept;
    };
}
