#include <gameplay/PumpGrip.hpp>
#include <runner/tests/Suite.hpp>

#include <cstring>

/// @return Zero when the hand follows the pump, releases it and leaves the shared palette intact.
static int Run()
{
    using foundry::host::shader::nv2a::VertexConstants;
    using gameplay::PumpGrip;

    PumpGrip grip;
    foundry::host::render::DrawCall call{};
    call.Count = PumpGrip::Count;
    call.Pipeline.Bindings[0].Stride = 36;
    std::array<std::uint16_t, PumpGrip::Count> indices = { 726, 729, 867, 855 };
    call.Indices = std::as_bytes(std::span(indices));
    VertexConstants original{};
    call.VertexUniforms = { std::as_bytes(std::span(&original, 1)), 7 };
    auto& rows = original.Constants;
    for (unsigned axis = 0; axis < 3; ++axis)
        rows[171 + axis][axis] = 1.f;
    // Away from the grip, as when the player is inserting a shell.
    grip.Fit(call);
    if (call.VertexUniforms.Version != 7)
        return 1;

    rows[87][3] = .0275f;
    rows[88][3] = -.2947f;
    rows[89][3] = .3137f;
    const auto saved = original;
    grip.Fit(call);
    if (call.VertexUniforms.Version || call.VertexUniforms.Bytes.size() != sizeof(original) || original.Constants != saved.Constants)
        return 2;
    VertexConstants fitted;
    std::memcpy(&fitted, call.VertexUniforms.Bytes.data(), sizeof(fitted));
    const auto& hand = fitted.Constants;
    if (hand[89][3] < .3336f || hand[89][3] > .3338f || hand[87][3] == rows[87][3] || hand[80][3] != .020f)
        return 3;
    for (unsigned i = 0; i < rows.size(); ++i)
        if ((i < 75 || i >= 126) && hand[i] != rows[i])
            return 4;

    // An unrelated draw with the same length must pass through.
    indices[1] = 1;
    call.VertexUniforms = { std::as_bytes(std::span(&original, 1)), 8 };
    grip.Fit(call);
    if (call.VertexUniforms.Version != 8)
        return 5;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
