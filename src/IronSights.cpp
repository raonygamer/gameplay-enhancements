#include <gameplay/IronSights.hpp>
#include <gameplay/MP5Sight.hpp>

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
            float Travel = 1.f;            ///< Additional scale for movement towards the eye.
            float GripToMuzzle = .242f;    ///< Pivot distance in metres.
            float ReturnStart = .175f;     ///< Seconds before damping the native motion.
            float ReturnEnd = .31f;        ///< Seconds until the first kick settles.
            float MinimumAlignment = .86f; ///< Smallest forward and up components of a usable pose.
            float Peak = .076f;            ///< Seconds to peak lateral impulse.
            float SideKick = 1.f;          ///< Scale of the shot's yaw and roll.
            float Climb = 0.f;             ///< Extra pitch per metre of rearward travel.
            bool Recock = false;           ///< Follow the wrist through the hammer stroke.
        };

        /// @param pivot Distance from the muzzle to a pivot near the eye, in metres.
        /// @param sideways Scale of the shot's yaw and roll.
        /// @param climb Pitch per metre of setback for the compact weapons.
        /// @return A quick kick that can restart before the previous shot settles.
        constexpr Recoil Automatic(float pivot, float sideways, float climb = 0.f) noexcept
        {
            return {
                .Scale = 1.f,
                .Travel = .12f,
                .GripToMuzzle = pivot,
                .ReturnStart = .12f,
                .ReturnEnd = .22f,
                .Peak = .035f,
                .SideKick = sideways,
                .Climb = climb,
            };
        }

        /// The muzzle transform that puts the rear sight and front post on the camera axis.
        struct SightLine
        {
            /// @param rear Centre of the rear notch or aperture.
            /// @param front Centre of the top of the post.
            /// @param muzzle Attachment position in the weapon root's bind space.
            /// @param recoil Response of this weapon while aiming.
            /// @param eyeRelief Distance from the eye to the rear sight in metres.
            SightLine(Point rear, Point front, Point muzzle, Recoil recoil, float eyeRelief = .27f) noexcept :
                Kick(recoil)
            {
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
                Target.Position[2] += eyeRelief;
            }

            Recoil Kick;                   ///< Rise, travel and recovery of this weapon.
            float Yaw;                     ///< Horizontal correction for an off-centre notch.
            black::MuzzleTransform Target; ///< Resting muzzle in view space.
        };

        /// @param model First-person weapon resource key.
        /// @return Calibrated line of sight or null for an unmeasured model.
        /// @note Sight landmarks come from the first-person meshes. The Glock
        /// and DC3 use Pistol_Slide. The other sights use the weapon root.
        /// Muzzle offsets were measured against each root's skin matrix.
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
                    .Scale = 1.f,
                    .Travel = .38f,
                    .GripToMuzzle = .30f,
                    .ReturnStart = 1.55f,
                    .ReturnEnd = 1.76f,
                    .MinimumAlignment = .60f,
                    .SideKick = 1.85f,
                    .Recock = true,
                };
                static const SightLine Magnum({ .000769f, .07759f, -.023416f }, { .000873f, .077765f, .180244f }, { 0.f, .05308813f, .21739811f }, Response);
                return &Magnum;
            }
            case *black::ResourceKey::Encode("BG1_SMG"):
            case *black::ResourceKey::Encode("BG1_SM5"): {
                // Look between the rear ears, just above the charging handle.
                static const SightLine Uzi({ .000058f, .084286f, -.141791f }, { .000255f, .076531f, .13593f }, { 0.f, .03754218f, .25492441f }, Automatic(.56f, 1.15f, .32f), .18f);
                return &Uzi;
            }
            case *black::ResourceKey::Encode("BG1_SM3"):
            case *black::ResourceKey::Encode("BG1_MC5"): {
                // Sight over the near lip of the notch, level with the tip inside the hood.
                static const SightLine MAC10({ .0003895f, .103681f, -.018704f }, { .000359f, .113274f, .081007f }, { -.00000484f, .04346782f, .13701971f }, Automatic(.37f, 1.45f, .42f), .23f);
                return &MAC10;
            }
            case *black::ResourceKey::Encode("BG1_AK1"):
            case *black::ResourceKey::Encode("BG1_AK5"): {
                // Align the pointed post with the shoulders of the V at the
                // near edge of the rear leaf. Both sights move with the receiver.
                static const SightLine AK47({ .000026f, .102200f, .150736f }, { -.000262f, .102638f, .558510f }, { 0.f, .05308812f, .67732315f }, Automatic(.765f, .68f), .245f);
                return &AK47;
            }
            case *black::ResourceKey::Encode("BG1_MP1"):
            case *black::ResourceKey::Encode("BG1_MP5"): {
                // Both finishes share the same drum and hood. Pivot close to the
                // eye and limit travel so the small aperture stays readable as
                // the firing animation pulls the receiver back by up to 52 mm.
                static const SightLine MP5(MP5Sight::Rear, { .000173f, .116653f, .269892f }, { 0.f, .07022874f, .37153414f }, Automatic(.53f, .50f), .11f);
                return &MP5;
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
            // Solve pose * local = target. Blended clips shear the axes slightly.
            // Using the transpose here lets the rear sight wander as the bolt
            // returns. Compute the rows of the inverse from the three cofactors.
            const auto cross = [](const black::Vector4& a, const black::Vector4& b) -> Point
            {
                return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            };
            const auto right = cross(local.Up, local.Forward);
            const auto up = cross(local.Forward, local.Right);
            const auto forward = cross(local.Right, local.Up);
            const float determinant = right[0] * local.Right[0] + right[1] * local.Right[1] + right[2] * local.Right[2];
            if (!(determinant > .5f))
                return;
            const float inverse = 1.f / determinant;

            // Leave the fourth word of each title vector untouched.
            const auto axis = [&](unsigned j, black::Vector4& column)
            {
                for (unsigned i = 0; i < 3; ++i)
                {
                    const float aligned = (target.Right[i] * right[j] + target.Up[i] * up[j] + target.Forward[i] * forward[j]) * inverse;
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

    void IronSights::Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength) noexcept
    {
        if (!owner || owner != weapon)
            return;
        const auto sample = [](std::uint32_t value)
        {
            return static_cast<float>(value & 255u) / 127.5f - 1.f;
        };
        fired = time;
        motion = strength;
        lateral = sample(seed) * strength;
        twist = sample(seed >> 8) * strength;
        const float weight = std::min(1.f, strength);
        lift = 1.f + .085f * weight * sample(seed >> 16);
        turn = (.12f + .025f * sample(seed >> 24)) * weight;
    }

    void IronSights::Apply(float time, std::uint32_t weapon, std::uint64_t model, bool aiming, float zoom, const black::MuzzleTransform& muzzle, black::MuzzleTransform& pose) noexcept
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
        const bool active = fired >= 0.f && elapsed >= 0.f && elapsed < kick.ReturnEnd;
        // Follow the hammer even during aim-out. Otherwise releasing aim snaps
        // back to the pose before the shot. Freeze the last aligned frame for
        // ordinary aim-out so that reloading can move the gun independently.
        if (aiming || (active && kick.Recock))
            reference = muzzle;
        // Discard the lowered or uninitialised rig. Leave room for the longer
        // DC3 animation, where the muzzle comes back to about .29 m before sway.
        if (!(reference.Forward[2] > kick.MinimumAlignment && reference.Up[1] > kick.MinimumAlignment && reference.Position[2] > .2f))
        {
            Reset();
            return;
        }
        // The revolver pitches through 45 degrees. Track travel at the grip
        // so that the barrel's rotation does not also push it into the eye.
        const float lever = kick.Recock ? kick.GripToMuzzle : 0.f;
        auto grip = reference.Position;
        for (unsigned i = 0; i < 3; ++i)
            grip[i] -= lever * reference.Forward[i];
        if (!active)
        {
            elevation = reference.Forward[1];
            origin = grip;
            bank = reference.Right[1];
            Align(reference, line->Target, Smooth(zoom), pose);
            return;
        }

        // Retain the clip's vertical rise and travel, damping its downward rebound.
        // Drive yaw and roll from the shot instead of inheriting the clip's right turn.
        const float recovery = 1.f - Smooth((elapsed - kick.ReturnStart) / (kick.ReturnEnd - kick.ReturnStart));
        const float scale = kick.Scale * recovery;
        // The Uzi and MAC-10 clips drive the receiver back by up to 12 cm
        // with almost no pitch. Carry that motion into the muzzle climb.
        const float setback = origin[2] - grip[2];
        const float rise = (reference.Forward[1] - elevation + motion * kick.Climb * std::clamp(setback, 0.f, .12f)) * scale;
        const float u = elapsed / kick.Peak;
        const float impulse = .58f * std::clamp(rise / .106f, 0.f, 1.f) + .48f * u * std::exp(1.f - u) * recovery;
        float yaw = kick.SideKick * std::clamp(.042f * lateral * impulse, -.065f, .065f);
        float roll = kick.SideKick * std::clamp((.0275f * twist - .0176f * lateral) * impulse, -.06f, .06f);
        const auto& atRest = line->Target;
        float pitch = atRest.Forward[1];
        Point travel = { 0.f, 0.f, -setback * scale * kick.Travel };
        if (kick.Recock)
        {
            // BLACK turns the wrist about 24 degrees as the thumb reaches
            // across, snaps the hammer back, then turns the hand upright.
            // Follow that turn to carry the barrel up and to camera left.
            const float wrist = std::clamp((reference.Right[1] - bank) / .4f, 0.f, 1.f) * recovery;
            pitch += rise * (rise < 0.f ? .18f : 1.08f) * (1.f + .45f * (lift - 1.f));
            pitch += wrist * (.14f - .4f * std::max(0.f, rise));
            yaw = yaw * (1.f - wrist) + turn * wrist;
            roll += .28f * wrist;
            travel[0] = .45f * (grip[0] - origin[0]) * wrist;
            travel[1] = .45f * (grip[1] - origin[1]) * recovery;
        }
        else
        {
            pitch = std::clamp(pitch + lift * rise * (rise < 0.f ? .23f : 1.f), -.4f, .4f);
        }
        auto target = Orientation(std::clamp(pitch, -.8f, .8f), line->Yaw + yaw, roll);
        for (unsigned i = 0; i < 3; ++i)
            target.Position[i] = atRest.Position[i] + travel[i] + kick.GripToMuzzle * (target.Forward[i] - atRest.Forward[i]);
        Align(reference, target, Smooth(zoom), pose);
    }
}
