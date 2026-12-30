#include <gameplay/Sprint.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gameplay
{
    bool Stride::CanSprint() const noexcept
    {
        return !Crouched && !Aiming && !Busy && Forward >= .65f && Forward <= 1.f &&
               std::abs(Strafe) <= Forward;
    }

    float Stride::RunningLimit(float limit) const noexcept
    {
        // At full input BLACK already asks for 6 m/s before its standing clamp.
        // Keep any lower limit set for scripted sequences or another movement rule.
        return limit == 4.5f && CanSprint() ? 6.f : limit;
    }

    void Sprint::Advance(float time, const black::Vector4& position, bool held, bool interrupt) noexcept
    {
        if (!std::isfinite(time) || !std::isfinite(position[0]) || !std::isfinite(position[2]))
        {
            *this = {};
            return;
        }
        const float delta = time - last;
        if (delta == 0.f)
            return;
        const float distance = std::hypot(position[0] - x, position[2] - z);
        x = position[0];
        z = position[2];
        last = time;
        if (delta < 0.f || delta > .25f || distance > 10.f * delta)
        {
            blend = phase = 0.f;
            return;
        }
        // One cycle spans two footfalls. A blocked character stops swinging
        // the weapon, even when the forward control is still held.
        constexpr float Cycle = 2.f * std::numbers::pi_v<float>;
        constexpr float StrideLength = 3.08f;
        const bool moving = held && !interrupt && distance > 1.6f * delta;
        float duration = .16f;
        if (moving)
            duration = .21f;
        else if (interrupt)
            duration = .085f;
        blend = std::clamp(blend + (moving ? delta : -delta) / duration, 0.f, 1.f);
        if (blend == 0.f)
            phase = 0.f;
        else
            phase = std::fmod(phase + Cycle * distance / StrideLength, Cycle);
    }

    float Sprint::Amount() const noexcept
    {
        return blend * blend * (3.f - 2.f * blend);
    }

    void Sprint::Camera(black::CameraMatrix& view, float strength) const noexcept
    {
        const float amount = Amount() * std::clamp(strength, 0.f, 1.5f);
        if (!(amount > 0.f))
            return;
        const float stride = std::sin(phase);
        const float roll = .008f * stride * amount;
        const float cosine = std::cos(roll);
        const float sine = std::sin(roll);
        const float lateral = .009f * amount * stride;
        const float rise = amount * (.012f * std::sin(2.f * phase - .38f) - .018f);
        for (unsigned i = 0; i < 3; ++i)
        {
            const float side = view.Right.Direction[i];
            const float up = view.Up.Direction[i];
            view.Right.Direction[i] = cosine * side + sine * up;
            view.Up.Direction[i] = cosine * up - sine * side;
            view.Position.Direction[i] += lateral * side;
        }
        view.Position.Direction[1] += rise;
    }

    void Sprint::Carry(black::MuzzleTransform& pose, float strength, bool shouldered) const noexcept
    {
        const float amount = Amount();
        if (!(amount > 0.f))
            return;
        const float swing = std::clamp(strength, 0.f, 1.5f) * std::sin(phase - .52f);
        const float rise = std::clamp(strength, 0.f, 1.5f) * std::sin(2.f * phase - 1.1f);
        // Turn the entire assembly about a point in front of the shoulder.
        // Arms lag the camera and lift slightly as the feet take the load.
        const auto turn = [&](unsigned a, unsigned b, float angle)
        {
            const float c = std::cos(angle);
            const float s = std::sin(angle);
            for (auto* vector : { &pose.Right, &pose.Up, &pose.Forward, &pose.Position })
            {
                const float first = (*vector)[a];
                const float second = (*vector)[b];
                (*vector)[a] = c * first - s * second;
                (*vector)[b] = s * first + c * second;
            }
        };
        pose.Position[1] += .17f;
        pose.Position[2] -= .09f;
        // A tube resting on the shoulder cannot cross the body like a rifle.
        // Drop its front while the rear stays tucked to the right of the eye.
        const float roll = shouldered ? -.115f : -.24f;
        const float pitch = shouldered ? .118f : -.007f;
        const float yaw = shouldered ? .295f : .535f;
        turn(0, 1, amount * (roll + .047f * swing));
        turn(1, 2, amount * (pitch - .025f * rise));
        turn(2, 0, amount * (yaw + .049f * swing));
        pose.Position[0] += amount * (.010f * swing - .049f);
        pose.Position[1] += amount * (.008f * rise - (shouldered ? .074f : .012f)) - .17f;
        pose.Position[2] += .09f - amount * (.038f + .01f * rise);
    }
}
