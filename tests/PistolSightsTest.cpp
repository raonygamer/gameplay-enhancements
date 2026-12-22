#include <gameplay/PistolSights.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <cmath>

namespace
{
    /// Pistol keys from the first-person databases.
    constexpr auto DC3 = *black::ResourceKey::Encode("BG1_PST");
    /// Glock model with the shorter slide.
    constexpr auto Glock = *black::ResourceKey::Encode("BG1_GK1");
    /// Distinct fourth words catch overwrites of title-owned data.
    constexpr black::MuzzleTransform Identity = { { 1, 0, 0, 1 }, { 0, 1, 0, 2 }, { 0, 0, 1, 3 }, { 0, 0, 0, 4 } };

    /// @param yaw Horizontal sway of the incoming rig.
    /// @return Local muzzle frame before alignment.
    black::MuzzleTransform Muzzle(float yaw)
    {
        const float c = std::cos(yaw), s = std::sin(yaw);
        return { { c, 0, -s, 0 }, { 0, 1, 0, 0 }, { s, 0, c, 0 }, { -.08f, -.07f, .44f, 1 } };
    }

    /// @param pose Output transform.
    /// @param muzzle Animated local muzzle.
    /// @param point Sight landmark relative to the muzzle.
    /// @return Whether the landmark projects onto the centre of the screen.
    bool Centred(const black::MuzzleTransform& pose, const black::MuzzleTransform& muzzle, black::Vector4 point)
    {
        const auto transform = [](const black::MuzzleTransform& matrix, const black::Vector4& position)
        {
            auto result = matrix.Position;
            for (unsigned i = 0; i < 3; ++i)
                result[i] += matrix.Right[i] * position[0] + matrix.Up[i] * position[1] + matrix.Forward[i] * position[2];
            return result;
        };
        const auto view = transform(pose, transform(muzzle, point));
        return std::abs(view[0]) < .000001f && std::abs(view[1]) < .000001f && view[2] > .26f;
    }

    /// @param seed Variation for the shot.
    /// @param scale User motion setting.
    /// @return Pose at the peak of a kick without native horizontal motion.
    black::MuzzleTransform Kick(std::uint32_t seed, float scale)
    {
        gameplay::PistolSights sights;
        auto pose = Identity;
        sights.Apply(1.f, 1, Glock, true, 1.f, Muzzle(0), pose);
        sights.Fire(1.f, 1, seed, scale);
        pose = Identity;
        sights.Apply(1.076f, 1, Glock, true, 1.f, Muzzle(0), pose);
        return pose;
    }
}

/// @return Zero for correctly aligned sights, centred recoil and unmodified fallback poses.
int main()
{
    gameplay::PistolSights sights;
    auto pose = Identity;
    const auto muzzle = Muzzle(.12f);
    sights.Apply(1.f, 1, DC3, true, 1.056f, muzzle, pose);
    if (!Centred(pose, muzzle, { -.0001155f, .02012519f, -.20714583f }) ||
        !Centred(pose, muzzle, { .0000005f, .01693919f, -.02618183f }))
        return 1;
    if (pose.Right[3] != 1 || pose.Up[3] != 2 || pose.Forward[3] != 3 || pose.Position[3] != 4)
        return 2;

    sights.Fire(1.f, 1, 255, 1.f);
    pose = Identity;
    sights.Apply(1.05f, 1, Glock, true, 1.f, muzzle, pose);
    if (!Centred(pose, muzzle, { .00002f, .01207817f, -.19937717f }) ||
        !Centred(pose, muzzle, { .00002f, .01131817f, -.02917217f }))
        return 3;

    const auto left = Kick(0xff00, 1.f);
    const auto right = Kick(0x00ff, 1.f);
    const auto off = Kick(0xff00, 0.f);
    if (!(left.Forward[0] < -.015f && right.Forward[0] > .015f && left.Right[1] > .015f && right.Right[1] < -.015f))
        return 4;
    if (std::abs(left.Forward[0] + right.Forward[0]) > 1.e-6f || off.Forward[0] != 0.f || off.Right[1] != 0.f)
        return 5;

    sights.Fire(1.1f, 1, 255, 1.f);
    pose = Identity;
    sights.Apply(1.5f, 1, Glock, true, 1.f, muzzle, pose);
    if (!Centred(pose, muzzle, { .00002f, .01131817f, -.02917217f }))
        return 6;
    const auto aligned = pose;
    pose = Identity;
    sights.Apply(1.6f, 1, Glock, false, .5f, Muzzle(-.3f), pose);
    if (std::abs(pose.Position[0] - aligned.Position[0] * .5f) > .000001f)
        return 7;
    pose = Identity;
    sights.Apply(1.7f, 1, Glock, false, 0.f, muzzle, pose);
    sights.Apply(1.8f, 2, DC3, false, .7f, muzzle, pose);
    sights.Apply(1.9f, 2, *black::ResourceKey::Encode("BG1_AK1"), true, 1.f, muzzle, pose);
    sights.Apply(2.f, 2, DC3, true, 1.f, {}, pose);
    if (pose.Position != Identity.Position || pose.Forward != Identity.Forward)
        return 8;

    // The longer DC3 clip pulls the weapon towards the eye as it rises.
    sights.Apply(3.f, 2, DC3, true, 1.f, Muzzle(0), pose);
    sights.Fire(3.f, 2, 0x808080, 1.f);
    auto raised = Muzzle(0);
    constexpr float Rise = .36f;
    const float forward = std::sqrt(1.f - Rise * Rise);
    raised.Up = { 0.f, forward, -Rise, 0.f };
    raised.Forward = { 0.f, Rise, forward, 0.f };
    raised.Position[2] = .285f;
    pose = Identity;
    sights.Apply(3.07f, 2, DC3, true, 1.f, raised, pose);
    const float pitch = pose.Up[1] * Rise + pose.Forward[1] * forward;
    const float depth = pose.Position[2] + pose.Right[2] * raised.Position[0] + pose.Up[2] * raised.Position[1] + pose.Forward[2] * raised.Position[2];
    if (!(pitch > .14f && pitch < .2f && depth > .39f && depth < .43f))
        return 9;
    pose = Identity;
    sights.Apply(.02f, 2, DC3, true, 1.f, muzzle, pose);
    return Centred(pose, muzzle, { .0000005f, .01693919f, -.02618183f }) ? 0 : 10;
}
