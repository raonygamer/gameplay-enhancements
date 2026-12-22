#include <gameplay/PistolSights.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace gameplay
{
    namespace
    {
        /// Locations measured in metres in the first-person mesh.
        using Point = std::array<float, 3>;

        /// @param t Normalized zoom or recovery time.
        /// @return Interpolation weight with flat endpoints.
        float Smooth(float t) noexcept
        {
            t = std::clamp(t, 0.f, 1.f);
            return t * t * (3.f - 2.f * t);
        }

        /// @param pitch Sine of the angle above horizontal.
        /// @param yaw Horizontal angle in radians.
        /// @param roll Twist around the tilted barrel in radians.
        /// @return Orthonormal axes of the desired muzzle in view space.
        black::MuzzleTransform Orientation(float pitch, float yaw, float roll) noexcept
        {
            const float cp = std::sqrt(1.f - pitch * pitch);
            const float sy = std::sin(yaw), cy = std::cos(yaw);
            const float sr = std::sin(roll), cr = std::cos(roll);
            return {
                { cy * cr - pitch * sy * sr, cp * sr, -sy * cr - pitch * cy * sr },
                { -cy * sr - pitch * sy * cr, cp * cr, sy * sr - pitch * cy * cr },
                { sy * cp, pitch, cy * cp },
                {},
            };
        }

        /// How the weapon's first-person animation carries into the sight picture.
        struct Recoil
        {
            float Scale;                   ///< Fraction of the root's rise and travel to retain.
            float GripToMuzzle = .242f;    ///< Pivot distance in metres.
            float ReturnStart = .175f;     ///< Seconds before damping the native motion.
            float ReturnEnd = .31f;        ///< Seconds until the first kick settles.
            float MinimumAlignment = .86f; ///< Smallest forward and up components of a usable pose.
            float Rotation = 1.f;          ///< Angular kick relative to grip travel.
            bool Recock = false;           ///< Lower the frame as the thumb draws the hammer.
        };

        /// The muzzle transform that places both sight tops on the camera axis.
        struct SightLine
        {
            /// @param rear Centre between the two rear ears.
            /// @param front Centre of the top of the post.
            /// @param muzzle Attachment position in the pistol root's bind space.
            /// @param recoil Response of this weapon while aiming.
            SightLine(Point rear, Point front, Point muzzle, Recoil recoil) noexcept :
                Kick(recoil)
            {
                constexpr float EyeRelief = .27f;
                const float dy = rear[1] - front[1];
                const float run = std::hypot(dy, front[2] - rear[2]);
                Yaw = std::atan2(rear[0] - front[0], run);
                Target = Orientation(dy / run, Yaw, 0.f);
                for (unsigned i = 0; i < 3; ++i)
                {
                    Target.Position[i] = Target.Right[i] * (muzzle[0] - rear[0]) +
                                         Target.Up[i] * (muzzle[1] - rear[1]) +
                                         Target.Forward[i] * (muzzle[2] - rear[2]);
                }
                Target.Position[2] += EyeRelief;
            }

            Recoil Kick;                   ///< Rise, travel and recovery of this weapon.
            float Yaw;                     ///< Horizontal correction for an off-centre notch.
            black::MuzzleTransform Target; ///< Resting muzzle in view space.
        };

        /// @param model First-person weapon resource key.
        /// @return Calibrated line of sight or null for an unmeasured model.
        /// @note Sight locations come from Pistol_Slide on the automatics and Pistol_Root
        /// on the Magnum in the matching fpguns meshes.
        /// Local muzzle offsets were measured against the Pistol_Root skin matrix.
        const SightLine* Find(std::uint64_t model) noexcept
        {
            switch (model)
            {
            case *black::ResourceKey::Encode("BG1_GK1"): {
                static const SightLine Glock({ .00002f, .06299f, -.079735f }, { .00002f, .06223f, .09047f }, { 0.f, .05091183f, .11964217f }, { 1.f });
                return &Glock;
            }
            case *black::ResourceKey::Encode("BG1_PST"): {
                // The two DC3 clips rise by 16 and 21 degrees and pull the grip back
                // by up to 14 cm. Keep the stronger kick clear of the eye in close aim.
                static const SightLine DC3({ -.0001155f, .071037f, -.062506f }, { .0000005f, .067851f, .118458f }, { 0.f, .05091181f, .14463983f }, { .42f });
                return &DC3;
            }
            case *black::ResourceKey::Encode("BG1_MGN"): {
                // The Magnum holds a 45-degree tilt before the hammer returns. Its
                // grip centre lies about 83 mm behind the root along the bore.
                constexpr Recoil Response = {
                    .Scale = .30f,
                    .GripToMuzzle = .30f,
                    .ReturnStart = .10f,
                    .ReturnEnd = .78f,
                    .MinimumAlignment = .60f,
                    .Rotation = 1.85f,
                    .Recock = true,
                };
                static const SightLine Magnum({ .000769f, .07759f, -.023416f }, { .000873f, .077765f, .180244f }, { 0.f, .05308813f, .21739811f }, Response);
                return &Magnum;
            }
            default:
                return nullptr;
            }
        }

        /// @param local Animated muzzle before the player's model transform.
        /// @param target Desired muzzle in the camera's coordinate system.
        /// @param weight Interpolation from the normal pose to the sights.
        /// @param pose Model transform applied before skinning.
        void Align(const black::MuzzleTransform& local, const black::MuzzleTransform& target, float weight, black::MuzzleTransform& pose) noexcept
        {
            // Solve pose * local = target. The inverse rotation is the transpose.
            // Leave the fourth word of each title vector untouched.
            const auto axis = [&](unsigned j, black::Vector4& column)
            {
                for (unsigned i = 0; i < 3; ++i)
                {
                    const float aligned = target.Right[i] * local.Right[j] + target.Up[i] * local.Up[j] + target.Forward[i] * local.Forward[j];
                    pose.Position[i] -= weight * aligned * local.Position[j];
                    column[i] = std::lerp(column[i], aligned, weight);
                }
            };
            for (unsigned i = 0; i < 3; ++i)
                pose.Position[i] = std::lerp(pose.Position[i], target.Position[i], weight);
            axis(0, pose.Right);
            axis(1, pose.Up);
            axis(2, pose.Forward);
        }
    }

    void PistolSights::Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength) noexcept
    {
        if (!owner || owner != weapon)
            return;
        const auto sample = [](std::uint32_t value)
        {
            return static_cast<float>(value & 255u) / 127.5f - 1.f;
        };
        fired = time;
        lateral = sample(seed) * strength;
        twist = sample(seed >> 8) * strength;
        const float weight = std::min(1.f, strength);
        lift = 1.f + .085f * weight * sample(seed >> 16);
        turn = (.12f + .025f * sample(seed >> 24)) * weight;
    }

    void PistolSights::Apply(float time, std::uint32_t weapon, std::uint64_t model, bool aiming, float zoom, const black::MuzzleTransform& muzzle, black::MuzzleTransform& pose) noexcept
    {
        const auto* line = Find(model);
        if (!weapon || !line || !(zoom > 0.f))
        {
            Reset();
            return;
        }
        if (owner != weapon || key != model || time < last)
        {
            if (!aiming)
            {
                Reset();
                return;
            }
            owner = weapon;
            key = model;
            fired = -1.f;
        }
        last = time;

        const auto& kick = line->Kick;
        const float elapsed = time - fired;
        const bool shot = fired >= 0.f && elapsed >= 0.f;
        const bool recocking = shot && kick.Recock && elapsed < 1.48f;
        // Follow the hammer even during aim-out. Otherwise releasing aim snaps
        // back to the pose before the shot. Freeze the last aligned frame for
        // ordinary aim-out so that reloading can move the gun independently.
        if (aiming || recocking)
            reference = muzzle;
        // Discard the lowered or uninitialised rig. Leave room for the longer
        // DC3 animation, where the muzzle comes back to about .29 m before sway.
        if (!(reference.Forward[2] > kick.MinimumAlignment && reference.Up[1] > kick.MinimumAlignment && reference.Position[2] > .2f))
        {
            Reset();
            return;
        }
        if (!shot || (!recocking && elapsed >= kick.ReturnEnd))
        {
            elevation = reference.Forward[1];
            depth = reference.Position[2];
            Align(reference, line->Target, Smooth(zoom), pose);
            return;
        }

        // Retain the clip's vertical rise and travel, damping its downward rebound.
        // Drive yaw and roll from the shot instead of inheriting the clip's right turn.
        const float recovery = 1.f - Smooth((elapsed - kick.ReturnStart) / (kick.ReturnEnd - kick.ReturnStart));
        const float scale = kick.Scale * recovery;
        float rise = (reference.Forward[1] - elevation) * scale * kick.Rotation;
        if (rise < 0.f)
            rise *= .23f;
        const float u = elapsed / .076f;
        const float impulse = .58f * std::clamp(rise / .106f, 0.f, 1.f) + .48f * u * std::exp(1.f - u) * recovery;
        float yaw = kick.Rotation * std::clamp(.042f * lateral * impulse, -.065f, .065f);
        float roll = kick.Rotation * std::clamp((.0275f * twist - .0176f * lateral) * impulse, -.06f, .06f);
        float pitch = lift * rise;
        float drop = 0.f;
        if (recocking)
        {
            // The thumb crosses the sight line twice between .55 and 1.2 s.
            // Lower the grip first, then turn the barrel up and to camera left
            // (positive X) as the thumb finds the hammer.
            const float grip = Smooth((elapsed - .38f) / .24f) * (1.f - Smooth((elapsed - 1.05f) / .43f));
            const float hammer = Smooth((elapsed - .48f) / .36f) * (1.f - Smooth((elapsed - .91f) / .57f));
            drop = .026f * grip;
            pitch += .085f * lift * hammer;
            yaw += turn * hammer;
            roll -= turn * hammer;
        }
        const auto& atRest = line->Target;
        auto target = Orientation(std::clamp(atRest.Forward[1] + pitch, -.4f, .4f), line->Yaw + yaw, roll);
        for (unsigned i = 0; i < 3; ++i)
            target.Position[i] = atRest.Position[i] + kick.GripToMuzzle * (target.Forward[i] - atRest.Forward[i]);
        target.Position[1] -= drop;
        target.Position[2] += (reference.Position[2] - depth) * scale;
        Align(reference, target, Smooth(zoom), pose);
    }
}
