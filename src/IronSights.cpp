#include <gameplay/IronSights.hpp>
#include <gameplay/SightMesh.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace gameplay
{
    namespace
    {
        /// Locations measured in metres in the first-person mesh.
        using Point = std::array<float, 3>;

        /// @param action BLACK's current first-person animation request.
        /// @return Whether the hands have left the firing pose.
        constexpr bool Handling(std::uint32_t action) noexcept
        {
            using Request = black::AnimationRequest;
            return action == Request::Reload || action == Request::Throw || action == Request::Strike;
        }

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
            float Burst = 0.f;             ///< Peak pitch added per automatic shot, in radians.
            float ExtraRise = 0.f;         ///< Extra rise for a short firing clip, in radians.
            bool Pump = false;             ///< Follow the shotgun through the full pump stroke.
            bool Recock = false;           ///< Follow the wrist through the hammer stroke.

            /// @param elapsed Seconds since the last shot.
            /// @return Weight remaining during the final return to rest.
            float Recovery(float elapsed) const noexcept
            {
                return 1.f - Smooth((elapsed - ReturnStart) / (ReturnEnd - ReturnStart));
            }
        };

        /// @param pivot Distance from the muzzle to a pivot near the eye, in metres.
        /// @param sideways Scale of the shot's yaw and roll.
        /// @param burst Pitch impulse carried across shots.
        /// @param climb Pitch per metre of setback for the compact weapons.
        /// @return A quick kick that carries through successive shots.
        constexpr Recoil Automatic(float pivot, float sideways, float burst, float climb = 0.f) noexcept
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
                .Burst = burst,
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
            /// @param clearance Angle below the point of aim, in radians.
            SightLine(Point rear, Point front, Point muzzle, Recoil recoil, float eyeRelief = .27f, float clearance = .001f) noexcept :
                Kick(recoil)
            {
                const float dy = rear[1] - front[1];
                const float run = std::hypot(dy, front[2] - rear[2]);
                Yaw = std::atan2(rear[0] - front[0], run);
                // Rotate the whole sight line about the eye. Translating the
                // gun down would put the rear notch below the front post.
                Target = Orientation(std::sin(std::atan2(dy, front[2] - rear[2]) - clearance), Yaw, 0.f);
                for (unsigned i = 0; i < 3; ++i)
                {
                    Target.Position[i] = Target.Right[i] * (muzzle[0] - rear[0]) +
                                         Target.Up[i] * (muzzle[1] - rear[1]) +
                                         Target.Forward[i] * (muzzle[2] - rear[2]);
                }
                Target.Position[1] -= eyeRelief * std::tan(clearance);
                Target.Position[2] += eyeRelief;
            }

            Recoil Kick;                   ///< Rise, travel and recovery of this weapon.
            float Yaw;                     ///< Horizontal correction for an off-centre notch.
            black::MuzzleTransform Target; ///< Resting muzzle in view space.
        };

        /// @param model First-person weapon resource key.
        /// @param suppressed Whether the fitted suppressor needs extra clearance.
        /// @return Calibrated line of sight or null for an unmeasured model.
        /// @note Sight landmarks come from the first-person meshes. The Glock
        /// and DC3 use Pistol_Slide. The other sights use the weapon root.
        /// Muzzle offsets were measured against each root's skin matrix.
        const SightLine* Find(std::uint64_t model, bool suppressed) noexcept
        {
            switch (model)
            {
            case *black::ResourceKey::Encode("BG1_GK1"): {
                constexpr Point Rear = { .00002f, .06299f, -.079735f };
                constexpr Point Front = { .00002f, .06223f, .09047f };
                constexpr Point Muzzle = { 0.f, .05091183f, .11964217f };
                static const SightLine Glock(Rear, Front, Muzzle, { 1.f });
                static const SightLine Suppressed(Rear, Front, Muzzle, { 1.f }, .27f, .0147f);
                return suppressed ? &Suppressed : &Glock;
            }
            case *black::ResourceKey::Encode("BG1_PST"): {
                // The two DC3 clips rise by 16 and 21 degrees and pull the grip back
                // by up to 14 cm. Keep the stronger kick clear of the eye in close aim.
                constexpr Point Rear = { -.0001155f, .071037f, -.062506f };
                constexpr Point Front = { .0000005f, .067851f, .118458f };
                constexpr Point Muzzle = { 0.f, .05091181f, .14463983f };
                static const SightLine DC3(Rear, Front, Muzzle, { .42f });
                // The suppressed clip only lifts the barrel by one degree.
                constexpr Recoil Short = { .Scale = .42f, .Peak = .055f, .ExtraRise = .047f };
                static const SightLine Suppressed(Rear, Front, Muzzle, Short, .27f, .005f);
                return suppressed ? &Suppressed : &DC3;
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
                static const SightLine Uzi({ .000058f, .084286f, -.141791f }, { .000255f, .076531f, .13593f }, { 0.f, .03754218f, .25492441f }, Automatic(.56f, 1.15f, .0025f, .32f), .18f);
                return &Uzi;
            }
            case *black::ResourceKey::Encode("BG1_SM3"):
            case *black::ResourceKey::Encode("BG1_MC5"): {
                // Sight over the near lip of the notch, level with the tip inside the hood.
                static const SightLine MAC10({ .0003895f, .103681f, -.018704f }, { .000359f, .113274f, .081007f }, { -.00000484f, .04346782f, .13701971f }, Automatic(.37f, 1.45f, .003f, .42f), .23f);
                return &MAC10;
            }
            case *black::ResourceKey::Encode("BG1_SHG"):
            case *black::ResourceKey::Encode("BG1_SH5"): {
                constexpr Recoil Kick{ .Scale = .45f, .Travel = .14f, .GripToMuzzle = .65f, .ReturnStart = 1.02f, .ReturnEnd = 1.34f, .MinimumAlignment = .55f, .ExtraRise = .04f, .Pump = true };
                static const SightLine SPAS({ .0000855f, .087f, .270088f }, { .0000735f, .08802f, .54023f }, { 0.f, .03351004f, .61072678f }, Kick, .39f);
                return &SPAS;
            }
            case *black::ResourceKey::Encode("BG1_RM1"):
            case *black::ResourceKey::Encode("BG1_RM5"): {
                // The pump stroke rolls the receiver past vertical.
                constexpr Recoil Kick{ .Scale = .45f, .Travel = .14f, .GripToMuzzle = .65f, .ReturnStart = 1.38f, .ReturnEnd = 1.7f, .MinimumAlignment = -.5f, .ExtraRise = .04f, .Pump = true };
                static const SightLine Remington({ -.0000525f, .085018f, .227769f }, { -.0001855f, .08861f, .694146f }, { 0.f, .05869277f, .78988646f }, Kick, .29f);
                return &Remington;
            }
            case *black::ResourceKey::Encode("BG1_P90"):
            case *black::ResourceKey::Encode("BG1_P95"): {
                constexpr auto rear = SightMesh::Window;
                constexpr Point front{ rear[0], rear[1], rear[2] + SightMesh::Tunnel };
                static const SightLine P90(rear, front, { 0.f, .03025945f, .29260465f }, Automatic(.48f, .52f, .002f), .172f, 0.f);
                return &P90;
            }
            case *black::ResourceKey::Encode("BG1_ASR"):
            case *black::ResourceKey::Encode("BG1_AS5"): {
                // The tilted rear drum has a small aperture on its upper edge.
                static const SightLine G36C(SightMesh::G36CRear, SightMesh::G36CFront, { 0.f, .07619428f, .45934741f }, Automatic(.58f, .48f, .004f), .075f);
                return &G36C;
            }
            case *black::ResourceKey::Encode("BG1_M16"):
            case *black::ResourceKey::Encode("BG1_M45"): {
                static const SightLine M16(SightMesh::M16Rear, { -.000017f, .145866f, .382997f }, { 0.f, .07173747f, .62949086f }, Automatic(.77f, .48f, .006f), .105f);
                return &M16;
            }
            case *black::ResourceKey::Encode("BG1_BNS"): {
                // The bonus rifle shares the muzzle but its receiver is offset.
                static const SightLine M16A2(SightMesh::BonusRear, { .000118f, .145885f, .383048f }, { 0.f, .07173747f, .62949086f }, Automatic(.77f, .46f, .0055f), .105f);
                return &M16A2;
            }
            case *black::ResourceKey::Encode("BG1_HVY"):
            case *black::ResourceKey::Encode("BG1_HV5"): {
                // The front blade sits between the two plates on the feed cover.
                static const SightLine M249({ .0000795f, .128f, .044313f }, { .0001245f, .131786f, .480714f }, { 0.f, .0919236f, .69705605f }, Automatic(.84f, .60f, .0065f, .055f), .21f);
                return &M249;
            }
            case *black::ResourceKey::Encode("BG1_AK1"):
            case *black::ResourceKey::Encode("BG1_AK5"): {
                // The sight mesh retains the original sight line on both finishes.
                static const SightLine AK47(SightMesh::AKRear, SightMesh::AKFront, { 0.f, .05308812f, .67732315f }, Automatic(.765f, .68f, .008f), .245f);
                return &AK47;
            }
            case *black::ResourceKey::Encode("BG1_MP1"):
            case *black::ResourceKey::Encode("BG1_MP5"): {
                // Both finishes share the same drum and hood. Pivot close to the
                // eye and limit travel so the small aperture stays readable as
                // the firing animation pulls the receiver back by up to 52 mm.
                static const SightLine MP5(SightMesh::MP5Rear, { .000173f, .116653f, .269892f }, { 0.f, .07022874f, .37153414f }, Automatic(.53f, .50f, .002f), .11f);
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
        /// @return False when the attachment has no usable inverse.
        bool Align(const black::MuzzleTransform& local, const black::MuzzleTransform& target, float weight, black::MuzzleTransform& pose) noexcept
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
                return false;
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
            return true;
        }
    }

    float IronSights::Zoom(std::uint64_t model, float original, std::uint32_t action) noexcept
    {
        if (Handling(action))
            return original != 1.f && Find(model, false) ? 1.f : original;
        if (original == 1.f)
        {
            const auto* line = Find(model, false);
            if (line && line->Kick.Pump)
                return ShotgunZoom;
        }
        return original;
    }

    void IronSights::Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength, float speed) noexcept
    {
        if (!owner || owner != weapon)
            return;
        const auto sample = [](std::uint32_t value)
        {
            return static_cast<float>(value & 255u) / 127.5f - 1.f;
        };
        // At each shot advance the previous response analytically. The new
        // impulse changes velocity without snapping the gun to a new angle.
        const auto& kick = Find(key, hasSuppressor)->Kick;
        const float interval = (time - fired) * rate;
        const bool carry = kick.Burst > 0.f && strength > 0.f && fired >= 0.f && interval > 0.f && interval < kick.ReturnEnd;
        const float u = carry ? interval / kick.Peak : 0.f;
        const float decay = carry ? std::exp(-u) * kick.Recovery(interval) : 0.f;
        lateral.Add(u, decay, sample(seed) * strength);
        twist.Add(u, decay, sample(seed >> 8) * strength);
        climb.Add(u, decay, strength);
        fired = time;
        rate = speed;
        motion = strength;
        const float weight = std::min(1.f, strength);
        lift = 1.f + .085f * weight * sample(seed >> 16);
        turn = (.12f + .025f * sample(seed >> 24)) * weight;
    }

    void IronSights::Walk(const black::Vector4& feet, float delta) noexcept
    {
        if (!(delta > 0.f))
            return;
        const float dx = feet[0] - footX, dz = feet[2] - footZ;
        footX = feet[0];
        footZ = feet[2];
        const float distance = std::sqrt(dx * dx + dz * dz);
        if (delta > .25f || !(distance <= 10.f * delta))
        {
            // A checkpoint or teleport is not a step.
            stride = pace = 0.f;
            return;
        }
        constexpr float Cycle = 2.f * std::numbers::pi_v<float>;
        constexpr float StrideLength = 1.65f;
        constexpr float WalkingSpeed = 1.8f;
        const float speed = distance / delta;
        const float weight = speed > .02f ? std::min(speed / WalkingSpeed, 1.f) : 0.f;
        if (weight > 0.f)
        {
            stride += Cycle * std::min(distance / StrideLength, 1.55f * delta);
            if (stride >= Cycle)
                stride -= Cycle;
        }
        if (pace != weight)
            pace += (weight - pace) * (1.f - std::exp(-delta / .065f));
        if (!weight && pace < .002f)
            pace = 0.f;
    }

    void IronSights::Sway(black::MuzzleTransform& target, float strength) const noexcept
    {
        if (!(pace > 0.f && strength > 0.f))
            return;
        // One lateral shift per stride and a smaller rise on each step.
        // Turn the whole assembly together, pivoting just ahead of the eye
        // so even a close rear aperture stays over the front post.
        const float amount = pace * strength;
        const float side = .00068f * amount * std::sin(stride);
        const float rise = .00036f * amount * std::sin(2.f * stride);
        const auto rotation = Orientation(rise, side, 0.f);
        const auto rotate = [&](black::Vector4& v)
        {
            const auto original = v;
            for (unsigned i = 0; i < 3; ++i)
                v[i] = rotation.Right[i] * original[0] + rotation.Up[i] * original[1] + rotation.Forward[i] * original[2];
        };
        rotate(target.Right);
        rotate(target.Up);
        rotate(target.Forward);
        constexpr float Pivot = .035f;
        target.Position[2] -= Pivot;
        rotate(target.Position);
        target.Position[2] += Pivot;
    }

    bool IronSights::Eject(float time, std::uint32_t weapon, std::uint64_t model, black::MuzzleTransform& port) const noexcept
    {
        if (!aligned || !owner || owner != weapon || key != model || time < last)
            return false;
        const auto rotate = [&](black::Vector4& axis)
        {
            const auto local = axis;
            for (unsigned i = 0; i < 3; ++i)
                axis[i] = alignedPose.Right[i] * local[0] + alignedPose.Up[i] * local[1] + alignedPose.Forward[i] * local[2];
        };
        rotate(port.Right);
        rotate(port.Up);
        rotate(port.Forward);
        rotate(port.Position);
        for (unsigned i = 0; i < 3; ++i)
            port.Position[i] += alignedPose.Position[i];
        return true;
    }

    void IronSights::Apply(float time, std::uint32_t weapon, std::uint64_t model, bool aiming, float zoom, const black::MuzzleTransform& muzzle, black::MuzzleTransform& pose, bool suppressed, const black::Vector4& feet, float strength, std::uint32_t action) noexcept
    {
        aligned = false;
        const bool handling = Handling(action);
        if (handling)
        {
            // A last-round reload can start with aim still held. Fade from the
            // last shot without using the turning receiver as the new sight line.
            aiming = false;
            fired = -1.f;
        }
        const auto* line = Find(model, suppressed);
        if (!weapon || !line || (!(zoom > 0.f) && !line->Kick.Pump))
        {
            Reset();
            return;
        }
        if (owner != weapon || key != model || hasSuppressor != suppressed || time < last)
        {
            if (!aiming && (handling || !line->Kick.Pump))
            {
                Reset();
                return;
            }
            owner = weapon;
            key = model;
            hasSuppressor = suppressed;
            fired = -1.f;
            reference = muzzle;
            footX = feet[0];
            footZ = feet[2];
            stride = pace = 0.f;
        }
        else
        {
            Walk(feet, time - last);
        }
        last = time;
        aimed = aiming && zoom > 0.f;

        const auto& kick = line->Kick;
        const float elapsed = (time - fired) * rate;
        const bool active = fired >= 0.f && elapsed >= 0.f && elapsed < kick.ReturnEnd;
        // Keep the shot clock across aim transitions. BLACK drives the
        // pump, hands and sleeve together through the ejection event.
        // Release alignment before the receiver turns, then shoulder it again
        // as the action closes. At full extension keep the exact authored pose.
        if (kick.Pump)
        {
            if (active)
            {
                const float stroke = Smooth((elapsed - .22f) / .28f) * kick.Recovery(elapsed);
                zoom = std::min(zoom, 1.f) * (1.f - stroke);
            }
            // The title's exponential zoom-out can settle a few ulps above 1x.
            if (!(zoom > .0001f))
            {
                if (!active && !handling)
                {
                    elevation = muzzle.Forward[1];
                    origin = muzzle.Position;
                    reference = muzzle;
                }
                return;
            }
        }
        // Follow the hammer even during aim-out. Otherwise releasing aim snaps
        // back to the pose before the shot. Freeze the last aligned frame for
        // ordinary aim-out so that reloading can move the gun independently.
        if (aiming || (active && (kick.Recock || kick.Pump)))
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
        const auto applyPose = [&](black::MuzzleTransform& target)
        {
            Sway(target, strength);
            aligned = Align(reference, target, Smooth(zoom), pose);
            if (aligned)
                alignedPose = pose;
            else
                Reset();
        };
        if (!active)
        {
            elevation = reference.Forward[1];
            origin = grip;
            bank = reference.Right[1];
            auto target = line->Target;
            applyPose(target);
            return;
        }

        // Retain the clip's vertical rise and travel, damping its downward rebound.
        // Drive yaw and roll from the shot instead of inheriting the clip's right turn.
        const float recovery = kick.Recovery(elapsed);
        const float scale = kick.Scale * recovery;
        // The Uzi and MAC-10 clips drive the receiver back by up to 12 cm
        // with almost no pitch. Carry that motion into the muzzle climb.
        const float setback = origin[2] - grip[2];
        float rise = (reference.Forward[1] - elevation + motion * kick.Climb * std::clamp(setback, 0.f, .12f)) * scale;
        const float u = elapsed / kick.Peak;
        const float decay = std::exp(1.f - u) * recovery;
        float side, bankImpulse;
        if (kick.Burst > 0.f)
        {
            rise += kick.Burst * std::min(climb.Sample(u, decay), 3.f);
            side = .56f * lateral.Sample(u, decay);
            bankImpulse = .56f * twist.Sample(u, decay);
        }
        else
        {
            rise += motion * kick.ExtraRise * u * decay;
            const float impulse = .58f * std::clamp(rise / .106f, 0.f, 1.f) + .48f * u * decay;
            side = lateral.Drive * impulse;
            bankImpulse = twist.Drive * impulse;
        }
        float yaw = kick.SideKick * std::clamp(.042f * side, -.065f, .065f);
        float roll = kick.SideKick * std::clamp(.0275f * bankImpulse - .0176f * side, -.06f, .06f);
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
            pitch = std::clamp(pitch + lift * rise * (rise < 0.f ? .11f : 1.f), -.4f, .4f);
        }
        auto target = Orientation(std::clamp(pitch, -.8f, .8f), line->Yaw + yaw, roll);
        for (unsigned i = 0; i < 3; ++i)
            target.Position[i] = atRest.Position[i] + travel[i] + kick.GripToMuzzle * (target.Forward[i] - atRest.Forward[i]);
        applyPose(target);
    }
}
