#include <gameplay/WeaponMotion.hpp>

#include <algorithm>
#include <cmath>

namespace gameplay
{
    void WeaponMotion::Spring::Advance(float seconds, float frequency, float decay) noexcept
    {
        const float damping = std::exp(-decay * seconds);
        const float c = damping * std::cos(frequency * seconds);
        const float s = damping * std::sin(frequency * seconds);
        const float next = Position * c + Impulse * s;
        Impulse = Impulse * c - Position * s;
        Position = next;
    }

    void WeaponMotion::Update(float time, std::uint32_t weapon) noexcept
    {
        if (weapon != owner || !(time >= last && (time - fired) * rate < .42f))
        {
            *this = {};
            return;
        }
        if (last == time)
            return;
        const float step = (time - last) * rate;
        last = time;
        yaw.Advance(step, 36.f, 18.f);
        roll.Advance(step, 27.f, 15.f);
        travel.Advance(step, 44.f, 25.f);
        shake.Advance(step, 82.f, 29.f);
    }

    void WeaponMotion::Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength, float speed) noexcept
    {
        Update(time, weapon);
        if (!weapon || !(strength > 0.f))
            return;
        owner = weapon;
        fired = last = time;
        rate = speed;
        const auto signedUnit = [](std::uint32_t value)
        {
            return static_cast<float>(value & 255u) * (2.f / 255.f) - 1.f;
        };
        const float side = signedUnit(seed);
        const float twist = signedUnit(seed >> 8);
        yaw.Impulse += strength * (.026f * side + .005f);
        roll.Impulse += strength * (.049f * twist - .038f * side);
        travel.Impulse += strength * (.044f + .006f * signedUnit(seed >> 16));
        shake.Impulse += strength * .012f * signedUnit(seed >> 24);
    }

    void WeaponMotion::Apply(float time, std::uint32_t weapon, black::MuzzleTransform& pose) noexcept
    {
        Update(time, weapon);
        if (!Active())
            return;
        const float kick = std::clamp(travel.Position, -.012f, .045f);
        const float vibration = std::clamp(shake.Position, -.009f, .009f);
        const auto rotate = [](black::Vector4& a, black::Vector4& b, float angle)
        {
            const float s = std::sin(angle), c = std::cos(angle);
            for (unsigned i = 0; i < 3; ++i)
            {
                const float next = a[i] * c + b[i] * s;
                b[i] = b[i] * c - a[i] * s;
                a[i] = next;
            }
        };
        for (unsigned i = 0; i < 3; ++i)
            pose.Position[i] -= kick * pose.Forward[i];
        rotate(pose.Forward, pose.Right, std::clamp(yaw.Position + vibration, -.035f, .035f));
        rotate(pose.Forward, pose.Up, .42f * kick + .6f * vibration);
        rotate(pose.Right, pose.Up, std::clamp(roll.Position - vibration, -.085f, .085f));
    }
}
