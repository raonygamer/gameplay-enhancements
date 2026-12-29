#include <gameplay/PumpGrip.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace gameplay
{
    void PumpGrip::Fit(foundry::host::render::DrawCall& call) noexcept
    {
        if (call.Count != Count || call.Pipeline.Bindings[0].Stride != 36 || call.WideIndices ||
            call.Indices.size() != Count * 2 || call.VertexUniforms.Bytes.size() != sizeof(skin))
            return;
        // Both finishes use this hand strip, at different offsets in the model.
        std::array<std::uint16_t, 4> start;
        std::memcpy(start.data(), call.Indices.data(), sizeof(start));
        if (start[1] - start[0] != 3 || start[2] - start[0] != 141 || start[3] - start[0] != 129)
            return;

        // Three rows per joint starting at c60. Check the index fingertip in
        // pump space so the hand is free to load shells or leave the weapon.
        constexpr unsigned Pump = 60 + 111, Tip = 60 + 27;
        std::memcpy(&skin, call.VertexUniforms.Bytes.data(), sizeof(skin));
        auto& rows = skin.Constants;
        float distance = 0.f;
        for (unsigned i = 0; i < 3; ++i)
        {
            const auto& p = rows[Pump + i];
            const float offset = p[3] + .0275f * p[0] - .2947f * p[1] + .3137f * p[2] - rows[Tip + i][3];
            distance += offset * offset;
        }
        if (!(distance < .0009f))
            return;
        const float weight = std::clamp((.03f - std::sqrt(distance)) / .024f, 0.f, 1.f);

        // Seat the little finger ahead of the back edge of the pump. Carry
        // the thumb with the wrist and share the shift with the lower sleeve.
        for (unsigned bone = 15; bone <= 63; bone += 3)
            for (unsigned i = 0; i < 3; ++i)
                rows[60 + bone + i][3] += rows[Pump + i][2] * (bone == 15 ? .009f : .020f) * weight;

        // Curl each finger about the lower corner of the grip. Rotate both
        // normals and positions, leaving the animated wrist and thumb free.
        constexpr std::array Curl = { .255f, .263f, .315f, .416f };
        for (unsigned finger = 0; finger < 4; ++finger)
        {
            const float angle = Curl[finger] * weight;
            const float sine = std::sin(angle), cosine = std::cos(angle) - 1.f;
            for (unsigned joint = 0; joint < 3; ++joint)
            {
                auto* bone = &rows[60 + 21 + finger * 9 + joint * 3];
                for (unsigned column = 0; column < 4; ++column)
                {
                    float x = 0.f, y = 0.f;
                    for (unsigned i = 0; i < 3; ++i)
                    {
                        const auto& p = rows[Pump + i];
                        const float v = bone[i][column] - (column == 3 ? p[3] : 0.f);
                        x += p[0] * v;
                        y += p[1] * v;
                    }
                    if (column == 3)
                    {
                        x += .028f;
                        y += .032f;
                    }
                    const float dx = cosine * x + sine * y, dy = cosine * y - sine * x;
                    for (unsigned i = 0; i < 3; ++i)
                        bone[i][column] += rows[Pump + i][0] * dx + rows[Pump + i][1] * dy;
                }
            }
        }
        call.VertexUniforms = { std::as_bytes(std::span(&skin, 1)) };
    }
}
