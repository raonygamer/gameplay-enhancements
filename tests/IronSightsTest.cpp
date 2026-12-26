#include <gameplay/IronSights.hpp>
#include <runner/tests/Suite.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <cmath>

namespace
{
    /// DC3 Elite first-person model.
    constexpr auto DC3 = *black::ResourceKey::Encode("BG1_PST");
    /// Glock model with the shorter slide.
    constexpr auto Glock = *black::ResourceKey::Encode("BG1_GK1");
    /// Revolver with both sights fixed to the frame.
    constexpr auto Magnum = *black::ResourceKey::Encode("BG1_MGN");
    /// Both MP5 finishes share the same sight landmarks.
    constexpr auto MP5 = *black::ResourceKey::Encode("BG1_MP1");
    /// Silver MP5.
    constexpr auto SilverMP5 = *black::ResourceKey::Encode("BG1_MP5");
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
    /// @return Landmark position in view space.
    black::Vector4 View(const black::MuzzleTransform& pose, const black::MuzzleTransform& muzzle, black::Vector4 point)
    {
        const auto transform = [](const black::MuzzleTransform& matrix, const black::Vector4& position)
        {
            auto result = matrix.Position;
            for (unsigned i = 0; i < 3; ++i)
                result[i] += matrix.Right[i] * position[0] + matrix.Up[i] * position[1] + matrix.Forward[i] * position[2];
            return result;
        };
        return transform(pose, transform(muzzle, point));
    }

    /// @param pose Output transform.
    /// @param muzzle Animated local muzzle.
    /// @param point Sight landmark relative to the muzzle.
    /// @param minimum Minimum depth of the rear sight in metres.
    /// @param clearance Angle the aligned sights leave below the aim point in radians.
    /// @return Whether the landmark projects onto the intended sight line.
    bool Centred(const black::MuzzleTransform& pose, const black::MuzzleTransform& muzzle, black::Vector4 point, float minimum = .26f, float clearance = .001f)
    {
        const auto view = View(pose, muzzle, point);
        return std::abs(view[0]) < .000001f && std::abs(view[1] + view[2] * std::tan(clearance)) < .000001f && view[2] > minimum;
    }

    /// @param seed Variation for the shot.
    /// @param scale User motion setting.
    /// @param rate Source speed of the shot.
    /// @return Pose at the peak of a kick without native horizontal motion.
    black::MuzzleTransform Kick(std::uint32_t seed, float scale, float rate = 1.f)
    {
        gameplay::IronSights sights;
        auto pose = Identity;
        sights.Apply(1.f, 1, Glock, true, 1.f, Muzzle(0), pose);
        sights.Fire(1.f, 1, seed, scale, rate);
        pose = Identity;
        sights.Apply(1.f + .076f / rate, 1, Glock, true, 1.f, Muzzle(0), pose);
        return pose;
    }
}

/// @return Zero for correctly aligned sights, centred recoil and unmodified fallback poses.
static int Run()
{
    gameplay::IronSights sights;
    auto pose = Identity;
    const auto muzzle = Muzzle(.12f);
    sights.Apply(1.f, 1, DC3, true, 1.056f, muzzle, pose);
    if (!sights.IsAiming() || !Centred(pose, muzzle, { -.0001155f, .02012519f, -.20714583f }) ||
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
    const auto gold = Kick(0xff00, 1.f, 1.33f);
    for (unsigned i = 0; i < 3; ++i)
        if (std::abs(left.Forward[i] - gold.Forward[i]) > 1.e-6f || std::abs(left.Position[i] - gold.Position[i]) > 1.e-6f)
            return 70;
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
    if (sights.IsAiming() || std::abs(pose.Position[0] - aligned.Position[0] * .5f) > .000001f)
        return 7;
    pose = Identity;
    sights.Apply(1.7f, 1, Glock, false, 0.f, muzzle, pose);
    if (sights.IsAiming())
        return 31;
    sights.Apply(1.8f, 2, DC3, false, .7f, muzzle, pose);
    sights.Apply(1.9f, 2, 0, true, 1.f, muzzle, pose);
    sights.Apply(1.91f, 2, *black::ResourceKey::Encode("BG1_RPG"), true, 1.f, muzzle, pose);
    if (sights.IsAiming())
        return 32;
    for (const auto name : { "BG1_P90", "BG1_P95" })
    {
        pose = Identity;
        sights.Apply(1.92f, 2, *black::ResourceKey::Encode(name), true, 1.f, muzzle, pose);
        if (!sights.IsAiming() || !Centred(pose, muzzle, { -.00035f, .11874055f, -.30160465f }, .15f, 0.f) ||
            !Centred(pose, muzzle, { -.00035f, .11874055f, -.23360465f }, .21f, 0.f))
            return 51;
    }
    pose = Identity;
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
    if (!Centred(pose, muzzle, { .0000005f, .01693919f, -.02618183f }))
        return 10;

    // The Magnum's rear notch and post are both slightly off the root's X axis.
    auto ready = Muzzle(.08f);
    ready.Position[2] = .55f;
    constexpr black::Vector4 Notch = { .000769f, .02450187f, -.24081411f };
    constexpr black::Vector4 Post = { .000873f, .02467687f, -.03715411f };
    pose = Identity;
    sights.Apply(4.f, 3, Magnum, true, 1.f, ready, pose);
    if (!Centred(pose, ready, Notch) || !Centred(pose, ready, Post))
        return 11;

    // Sample the Magnum's clip at recoil, thumb reach, hammer pull and
    // follow-through. Compare the composed axes, as the renderer sees them.
    const auto apply = [&](float time, const black::MuzzleTransform& rig, bool aiming = true)
    {
        pose = Identity;
        sights.Apply(time, 3, Magnum, aiming, 1.f, rig, pose);
        const auto axis = [&](const black::Vector4& v)
        {
            black::Vector4 result = {};
            for (unsigned i = 0; i < 3; ++i)
                result[i] = pose.Right[i] * v[0] + pose.Up[i] * v[1] + pose.Forward[i] * v[2];
            return result;
        };
        auto position = axis(rig.Position);
        for (unsigned i = 0; i < 3; ++i)
            position[i] += pose.Position[i];
        return black::MuzzleTransform{ axis(rig.Right), axis(rig.Up), axis(rig.Forward), position };
    };
    constexpr black::MuzzleTransform High = {
        { .9974f, -.0519f, -.0479f }, { .0053f, .731f, -.6822f }, { .0706f, .6802f, .7295f }, { -.0926f, .2015f, .3162f }
    };
    constexpr black::MuzzleTransform Reach = {
        { .9191f, .3882f, .0668f }, { -.3908f, .8784f, .2747f }, { .0482f, -.2786f, .9592f }, { -.0917f, -.1392f, .5373f }
    };
    constexpr black::MuzzleTransform Hammer = {
        { .9548f, .2948f, -.0401f }, { -.2942f, .9557f, .0058f }, { .0402f, .0061f, .9991f }, { -.0758f, -.0482f, .5233f }
    };
    constexpr black::MuzzleTransform Flick = {
        { .9212f, .3183f, -.2236f }, { -.3881f, .7884f, -.4771f }, { .0246f, .5262f, .85f }, { -.084f, .0901f, .4384f }
    };
    sights.Fire(4.f, 3, 0x808080, 1.f);
    const auto peak = apply(4.34f, High);
    if (!(peak.Forward[1] > .65f && peak.Forward[1] < .78f && peak.Position[2] > .33f))
        return 12;
    const auto reach = apply(4.86f, Reach);
    if (!(reach.Forward[0] > .08f && reach.Forward[1] > .05f && reach.Right[1] > .23f && reach.Position[1] > -.01f))
        return 13;
    const auto pull = apply(5.13f, Hammer);
    const auto flick = apply(5.27f, Flick, false);
    if (!(pull.Forward[1] < .2f && flick.Forward[1] > .45f && flick.Forward[1] < .6f))
        return 14;

    // Keep following the wrist if the player leaves aim during the flick.
    const auto release = apply(5.27f, Flick);
    if (std::abs(release.Forward[1] - flick.Forward[1]) > .00001f)
        return 15;
    apply(5.8f, ready);
    if (!Centred(pose, ready, Notch) || !Centred(pose, ready, Post))
        return 16;

    // Delay the thumb reach. The turn must follow the pose on this frame
    // even when the shot clock has not advanced.
    sights.Fire(6.f, 3, 0xffffffff, 1.f);
    const auto idle = apply(6.94f, ready);
    const auto later = apply(6.94f, Reach);
    if (!(std::abs(idle.Forward[0]) < .001f && later.Forward[0] > reach.Forward[0] + .03f))
        return 17;
    apply(.01f, ready);
    if (!Centred(pose, ready, Notch) || !Centred(pose, ready, Post))
        return 18;

    // With extra motion disabled only the calibrated yaw remains.
    sights.Fire(.1f, 3, 0xffffffff, 0.f);
    const auto still = apply(.96f, Reach);
    if (!(std::abs(still.Forward[0]) < .001f && still.Right[1] > .23f))
        return 19;

    // The MP5 cycles before the previous impulse has settled. The post
    // must remain visible through the drum even at maximum rearward travel.
    constexpr black::Vector4 Aperture = { .00022f, .04737126f, -.43737414f };
    constexpr black::Vector4 Blade = { .000173f, .04642426f, -.10164214f };
    auto stock = Muzzle(0);
    stock.Position[2] = .573f;
    auto cycle = stock;
    constexpr float Angle = .015f;
    cycle.Forward = { 0.f, std::sin(Angle), std::cos(Angle), 0.f };
    cycle.Up = { 0.f, std::cos(Angle), -std::sin(Angle), 0.f };
    cycle.Position[2] -= .052f;
    for (const auto model : { MP5, SilverMP5 })
    {
        pose = Identity;
        sights.Apply(10.f, 4, model, true, 1.f, stock, pose);
        if (!Centred(pose, stock, Aperture, .1f) || !Centred(pose, stock, Blade))
            return 20;
        float time = 10.f;
        for (const auto seed : { 0xff00u, 0x00ffu, 0xffffu, 0u })
        {
            sights.Fire(time, 4, seed, 1.f);
            pose = Identity;
            sights.Apply(time + .035f, 4, model, true, 1.f, cycle, pose);
            const auto drum = View(pose, cycle, Aperture);
            const auto tip = View(pose, cycle, Blade);
            const float scale = drum[2] / tip[2];
            if (!(drum[2] > .1f && drum[2] < .11f && tip[1] > .004f))
                return 21;
            if (std::hypot(tip[0] * scale - drum[0], tip[1] * scale - drum[1]) >= .001f)
                return 22;
            time += .133f;
        }
        pose = Identity;
        sights.Apply(time + .15f, 4, model, true, 1.f, stock, pose);
        if (!Centred(pose, stock, Aperture, .1f) || !Centred(pose, stock, Blade))
            return 23;
    }
    // Both compact SMGs have a long stroke with little rotation. Repeated
    // shots should kick either way, with the stronger response on the MAC.
    const auto compact = [&](std::uint64_t model, black::Vector4 rear, black::Vector4 front, float climb, float side)
    {
        auto back = stock;
        back.Position[2] -= .1f;
        float time = 12.f;
        pose = Identity;
        sights.Apply(time, 5, model, true, 1.f, stock, pose);
        if (!Centred(pose, stock, rear, .16f) || !Centred(pose, stock, front))
            return false;
        const auto rest = pose;
        for (const int direction : { -1, 1, 1, -1 })
        {
            sights.Fire(time, 5, direction < 0 ? 0x80ff00u : 0x8000ffu, 1.f);
            pose = Identity;
            sights.Apply(time + .035f, 5, model, true, 1.f, back, pose);
            if (std::abs(pose.Forward[1] - rest.Forward[1] - climb) > .001f ||
                direction * (pose.Forward[0] - rest.Forward[0]) < side || -direction * pose.Right[1] < side)
                return false;
            const auto notch = View(pose, back, rear);
            const auto tip = View(pose, back, front);
            if (notch[2] < .16f || std::abs(notch[0] - tip[0] * notch[2] / tip[2]) > .002f)
                return false;
            time += .133f;
        }
        pose = Identity;
        sights.Apply(time + .15f, 5, model, true, 1.f, stock, pose);
        if (!Centred(pose, stock, rear, .16f) || !Centred(pose, stock, front))
            return false;
        sights.Fire(time + .16f, 5, 0xffffffff, 0.f);
        pose = Identity;
        sights.Apply(time + .195f, 5, model, true, 1.f, back, pose);
        return pose.Forward == rest.Forward && pose.Right == rest.Right;
    };
    for (const auto model : { "BG1_SMG", "BG1_SM5" })
        if (!compact(*black::ResourceKey::Encode(model), { .000058f, .04674382f, -.39671541f }, { .000255f, .03898882f, -.11899441f }, .0345f, .022f))
            return 24;
    for (const auto model : { "BG1_SM3", "BG1_MC5" })
        if (!compact(*black::ResourceKey::Encode(model), { .00039434f, .06021318f, -.15572371f }, { .00036384f, .06980618f, -.05601271f }, .045f, .028f))
            return 25;

    // The AK's notch and flat post sit 408 mm apart. A long burst can
    // move the receiver back 88 mm with less than one degree of pitch.
    constexpr black::Vector4 Leaf = { .000026f, .04911188f, -.52658715f };
    constexpr black::Vector4 Point = { -.000262f, .04954988f, -.11881315f };
    auto rifle = Muzzle(0.f);
    rifle.Position[2] = .776f;
    auto recoil = cycle;
    recoil.Position[2] = rifle.Position[2] - .088f;
    for (const auto name : { "BG1_AK1", "BG1_AK5" })
    {
        const auto model = *black::ResourceKey::Encode(name);
        // The AK's blended axes are slightly skewed as the bolt returns.
        // Test the composed pose with an actual sample from the clip.
        constexpr black::MuzzleTransform Blended = {
            { .9980622f, .00761528f, .06136784f },
            { -.00302516f, .99991965f, -.01559018f },
            { -.06072636f, .01315796f, .9980072f },
            { -.10799354f, -.0727784f, .74471384f },
        };
        pose = Identity;
        sights.Apply(14.f, 6, model, true, 1.f, Blended, pose);
        if (!Centred(pose, Blended, Leaf, .2f) || !Centred(pose, Blended, Point))
            return 26;
        pose = Identity;
        sights.Apply(14.f, 6, model, true, 1.f, rifle, pose);
        if (!Centred(pose, rifle, Leaf, .2f) || !Centred(pose, rifle, Point))
            return 27;
        for (const auto time : { 14.f, 14.1f, 14.2f })
        {
            sights.Fire(time, 6, 0x80ff00, 1.f);
            pose = Identity;
            sights.Apply(time + .035f, 6, model, true, 1.f, recoil, pose);
            const auto rear = View(pose, recoil, Leaf);
            const auto front = View(pose, recoil, Point);
            const float ratio = rear[2] / front[2];
            if (!(rear[2] > .2f && front[1] > .007f && std::hypot(front[0] * ratio - rear[0], front[1] * ratio - rear[1]) < .001f))
                return 28;
        }
        pose = Identity;
        sights.Apply(14.5f, 6, model, true, 1.f, rifle, pose);
        if (!Centred(pose, rifle, Leaf, .2f) || !Centred(pose, rifle, Point))
            return 29;
    }

    // Reversing direction on the next AK shot must change its velocity,
    // without moving the sights at the instant of the shot.
    constexpr auto AK = *black::ResourceKey::Encode("BG1_AK1");
    const auto burst = [&](float time, const black::MuzzleTransform& rig)
    {
        pose = Identity;
        sights.Apply(time, 6, AK, true, 1.f, rig, pose);
        return View(pose, rig, Point);
    };
    const auto rest = burst(14.6f, rifle);
    sights.Fire(14.6f, 6, 0x8000ff, 1.f);
    const auto firstPeak = burst(14.635f, recoil);
    const auto before = burst(14.7f, rifle);
    sights.Fire(14.7f, 6, 0x80ff00, 1.f);
    const auto after = burst(14.7f, rifle);
    if (!(before[0] > rest[0] + .002f && before[1] > rest[1] + .001f) ||
        std::hypot(after[0] - before[0], after[1] - before[1]) > .000001f)
        return 33;
    const auto next = burst(14.735f, recoil);
    if (!(next[0] < rest[0] && next[1] > firstPeak[1] && next[1] < firstPeak[1] + .003f))
        return 34;
    if (burst(14.99f, rifle) != rest)
        return 35;

    // A partial rig can still have a valid up axis and barrel. Leave the
    // incoming pose alone when the third axis is missing.
    rifle.Right = {};
    pose = Identity;
    sights.Apply(15.f, 6, *black::ResourceKey::Encode("BG1_AK1"), true, 1.f, rifle, pose);
    if (sights.IsAiming() || pose.Position != Identity.Position || pose.Right != Identity.Right || pose.Up != Identity.Up || pose.Forward != Identity.Forward)
        return 30;

    // With the suppressor fitted both landmarks should still share a
    // sight line. Removing it must restore the unsuppressed calibration.
    pose = Identity;
    sights.Apply(16.f, 7, Glock, true, 1.f, muzzle, pose, true);
    if (!Centred(pose, muzzle, { .00002f, .01207817f, -.19937717f }, .26f, .0147f) ||
        !Centred(pose, muzzle, { .00002f, .01131817f, -.02917217f }, .26f, .0147f))
        return 36;
    pose = Identity;
    sights.Apply(17.f, 7, DC3, true, 1.f, muzzle, pose, true);
    if (!Centred(pose, muzzle, { -.0001155f, .02012519f, -.20714583f }, .26f, .005f) ||
        !Centred(pose, muzzle, { .0000005f, .01693919f, -.02618183f }, .26f, .005f))
        return 37;
    sights.Fire(17.f, 7, 0x808080, 1.f);
    pose = Identity;
    sights.Apply(17.055f, 7, DC3, true, 1.f, muzzle, pose, true);
    if (View(pose, muzzle, { .0000005f, .01693919f, -.02618183f })[1] < .006f)
        return 38;
    pose = Identity;
    sights.Apply(17.07f, 7, DC3, true, 1.f, muzzle, pose, false);
    if (!Centred(pose, muzzle, { .0000005f, .01693919f, -.02618183f }))
        return 39;
    rifle.Right = Identity.Right;
    // Check both ends of each rifle's sight line before and after a shot.
    const auto checkRifle = [&](const char* name, black::Vector4 rear, black::Vector4 front)
    {
        const auto model = *black::ResourceKey::Encode(name);
        sights.Reset();
        for (float time : { 20.f, 20.5f })
        {
            pose = Identity;
            sights.Apply(time, 7, model, true, 1.f, rifle, pose);
            if (!sights.IsAiming() || !Centred(pose, rifle, rear, .07f) || !Centred(pose, rifle, front))
                return false;
            sights.Fire(time, 7, 123, 1.f);
            pose = Identity;
            sights.Apply(time + .04f, 7, model, true, 1.f, rifle, pose);
            if (Centred(pose, rifle, front))
                return false;
        }
        return true;
    };
    for (const auto name : { "BG1_ASR", "BG1_AS5" })
        if (!checkRifle(name, { 0.f, .04642572f, -.51848741f }, { -.000026f, .04411872f, -.21034741f }))
            return 40;
    for (const auto name : { "BG1_M16", "BG1_M45" })
        if (!checkRifle(name, { -.000287f, .07731253f, -.67275186f }, { -.000017f, .07412853f, -.24649386f }))
            return 41;
    if (!checkRifle("BG1_BNS", { -.000153f, .07733153f, -.67270086f }, { .000118f, .07414753f, -.24644286f }))
        return 42;
    for (const auto name : { "BG1_HVY", "BG1_HV5" })
        if (!checkRifle(name, { .0000795f, .0360764f, -.65274305f }, { .0001245f, .0398624f, -.21634205f }))
            return 43;
    for (const auto name : { "BG1_SHG", "BG1_SH5", "BG1_RM1", "BG1_RM5" })
    {
        const auto model = *black::ResourceKey::Encode(name);
        if (sights.Zoom(model, 1.f) != 1.2f || sights.Zoom(model, 1.7f) != 1.7f || sights.Zoom(AK, 1.f) != 1.f)
            return 44;
        const bool spas = name[4] == 'S';
        const black::Vector4 rear = spas ? black::Vector4{ .0000855f, .05348996f, -.34063878f } : black::Vector4{ -.0000525f, .02632523f, -.56211746f };
        const black::Vector4 front = spas ? black::Vector4{ .0000735f, .05450996f, -.07049678f } : black::Vector4{ -.0001855f, .02991723f, -.09574046f };
        pose = Identity;
        sights.Apply(21.f, 8, model, true, 1.f, rifle, pose);
        if (!Centred(pose, rifle, rear) || !Centred(pose, rifle, front))
            return 45;
        sights.Fire(21.f, 8, 721, 1.f);
        auto pump = rifle;
        if (!spas)
        {
            // Keep tracking the wrist through the Remington's 105 degree roll.
            pump = {
                { .44141f, -.77487f, .45233f },
                { .50041f, -.20566f, -.84089f },
                { .74468f, .59755f, .29698f },
                { .53929f, .357f, .41538f }
            };
        }
        pose = Identity;
        sights.Apply(21.7f, 8, model, true, 1.f, pump, pose);
        if (!sights.IsAiming())
            return 46;
        // At ejection the whole arm, grip and port must follow BLACK's pose.
        if (pose.Right != Identity.Right || pose.Up != Identity.Up || pose.Forward != Identity.Forward || pose.Position != Identity.Position)
            return 48;
        pose = Identity;
        sights.Apply(22.8f, 8, model, true, 1.f, rifle, pose);
        if (!Centred(pose, rifle, rear) || !Centred(pose, rifle, front))
            return 47;

        // Fire at the hip, then press and release aim with the action open.
        sights.Reset();
        pose = Identity;
        sights.Apply(23.f, 9, model, false, 0.f, rifle, pose);
        sights.Fire(23.f, 9, 5, 1.f);
        for (const bool held : { true, false, true })
        {
            sights.Apply(23.75f, 9, model, held, .8f, pump, pose);
            if (sights.IsAiming() != held || pose.Position != Identity.Position || pose.Right != Identity.Right || pose.Up != Identity.Up || pose.Forward != Identity.Forward)
                return 49;
        }
        sights.Apply(25.f, 9, model, true, 1.f, rifle, pose);
        if (!Centred(pose, rifle, rear) || !Centred(pose, rifle, front))
            return 50;
    }
    // Re-aiming one frame before the last round cycles into auto-reload
    // can leave the native aim flag set throughout the entire clip. Verify
    // that the root follows the earlier resting pose as the zoom fades.
    constexpr black::MuzzleTransform Loading = {
        { .5163f, .5471f, -.6587f }, { -.6833f, .7268f, .0681f }, { .5161f, .4151f, .7491f }, { .2573f, .111f, .6287f }
    };
    using Request = black::AnimationRequest;
    for (const auto name : { "BG1_SHG", "BG1_SH5", "BG1_RM1", "BG1_RM5", "BG1_GK1", "BG1_AK1" })
    {
        const auto model = *black::ResourceKey::Encode(name);
        const float original = name[4] == 'S' || name[4] == 'R' ? 1.f : 1.5f;
        if (sights.Zoom(model, original, Request::Fire) != sights.Zoom(model, original))
            return 57;
        for (const auto action : { Request::Reload, Request::Throw, Request::Strike })
        {
            if (sights.Zoom(model, original, action) != 1.f || sights.Zoom(0, 2.f, action) != 2.f)
                return 58;
            sights.Reset();
            pose = Identity;
            sights.Apply(26.f, 9, model, true, 1.f, rifle, pose);
            const auto rest = pose;
            pose = Identity;
            sights.Apply(26.03f, 9, model, true, 1.f, Loading, pose, false, {}, 1.f, action);
            if (sights.IsAiming() || pose.Position != rest.Position || pose.Forward != rest.Forward || pose.Right != rest.Right)
                return 59;
            pose = Identity;
            sights.Apply(26.13f, 9, model, true, 0.f, Loading, pose, false, {}, 1.f, action);
            if (sights.IsAiming() || pose.Position != Identity.Position || pose.Forward != Identity.Forward)
                return 60;
            sights.Apply(27.f, 9, model, true, 1.f, rifle, pose);
            if (!sights.IsAiming() || pose.Position != rest.Position || pose.Forward != rest.Forward)
                return 61;
        }
    }
    // Compare the sight picture at equal distances, independent of frame rate.
    constexpr black::Vector4 GlockNotch = { .00002f, .01207817f, -.19937717f };
    constexpr black::Vector4 GlockPost = { .00002f, .01131817f, -.02917217f };
    const auto walk = [&](int frequency, float strength)
    {
        gameplay::IronSights walking;
        black::Vector4 feet = {};
        for (int tick = 0; tick <= frequency; ++tick)
        {
            const float time = float(tick) / float(frequency);
            feet[2] = 2.f * time;
            pose = Identity;
            walking.Apply(time, 1, Glock, true, 1.f, muzzle, pose, false, feet, strength);
        }
        const auto rear = View(pose, muzzle, GlockNotch);
        const auto front = View(pose, muzzle, GlockPost);
        const float angle = front[0] / front[2];
        if (std::abs(angle - rear[0] / rear[2]) > .0001f)
            return -1.f;
        const auto last = pose;
        pose = Identity;
        walking.Apply(1.f, 1, Glock, true, 1.f, muzzle, pose, false, feet, strength);
        if (last.Position != pose.Position || last.Forward != pose.Forward)
            return -1.f;
        for (int i = 1; i <= frequency; ++i)
        {
            feet[1] += .01f;
            pose = Identity;
            walking.Apply(1.f + float(i) / float(frequency), 1, Glock, true, 1.f, muzzle, pose, false, feet, strength);
        }
        if (!Centred(pose, muzzle, GlockNotch) || !Centred(pose, muzzle, GlockPost))
            return -1.f;
        return angle;
    };
    const float walking = walk(30, 1.f);
    if (!(walking > .00045f && walking < .0007f) || std::abs(walk(144, 1.f) - walking) > .000002f || std::abs(walk(60, 0.f)) > .000001f)
        return 51;
    // Case creation reads a local attachment before the next weapon pose update.
    gameplay::IronSights ejection;
    auto port = Identity;
    port.Position = { -.084f, -.056f, .282f, 4.f };
    const auto local = port;
    if (ejection.Eject(1.f, 1, Glock, port))
        return 52;
    for (float zoom : { .35f, 1.f, .62f })
    {
        pose = Identity;
        ejection.Apply(1.f, 1, Glock, zoom != .62f, zoom, muzzle, pose);
        port = local;
        if (ejection.Eject(1.f, 2, Glock, port) || ejection.Eject(1.f, 1, DC3, port) || ejection.Eject(.5f, 1, Glock, port) || !ejection.Eject(1.01f, 1, Glock, port))
            return 53;
        const auto expected = View(pose, Identity, local.Position);
        for (unsigned i = 0; i < 3; ++i)
            if (std::abs(port.Position[i] - expected[i]) > .000001f || port.Right[i] != pose.Right[i] || port.Up[i] != pose.Up[i] || port.Forward[i] != pose.Forward[i])
                return 54;
        if (port.Position[3] != local.Position[3] || port.Right[3] != local.Right[3] || port.Up[3] != local.Up[3] || port.Forward[3] != local.Forward[3])
            return 55;
    }
    ejection.Reset();
    if (ejection.Eject(1.f, 1, Glock, port))
        return 56;
    return 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
