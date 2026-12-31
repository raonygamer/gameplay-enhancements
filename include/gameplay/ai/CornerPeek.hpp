#pragma once

#include <gameplay/LeanPose.hpp>
#include <gameplay/ai/Contact.hpp>

namespace gameplay::ai
{
    /// Collision query on the authority's simulation thread.
    class CoverProbe
    {
    public:
        /// @param from Beginning of a segment in world metres.
        /// @param to End of the segment.
        /// @return First sector or prop hit, valid until the next query. Null for a clear segment.
        virtual const black::WorldHit* Trace(const black::Vector3& from, const black::Vector3& to) = 0;

    protected:
        /// The caller owns the implementation.
        ~CoverProbe() = default;
    };

    /// A soldier's attempt to see around a nearby wall after losing a target.
    class GAMEPLAY_API CornerPeek
    {
    public:
        /// Unshifted weapon and gaze for this simulation step.
        struct View
        {
            black::Vector3 Muzzle; ///< Origin that BLACK would use for a shot now.
            black::Vector3 Right;  ///< Horizontal unit vector to the soldier's right.
        };

        /// Result for the controller and its visible pose.
        struct Decision
        {
            bool CanFire = true; ///< Whether BLACK's trigger can be left as requested.
            float Started = 0.f; ///< Direction of a newly approved peek, zero otherwise.
        };

        /// @param source Unshifted origin of the observer's actual sight ray.
        /// @param now Simulation time in seconds.
        void SetEye(const black::Vector3& source, float now) noexcept;

        /// Considers a peek only after a confirmed obstruction at the last witnessed position.
        ///
        /// @param view This frame's weapon attachment and lateral direction.
        /// @param contact This soldier's own observations of the selected opponent.
        /// @param world Collision queries for the active area.
        /// @param now Simulation time in seconds.
        /// @param delta Duration of this step in seconds.
        /// @param firing Whether BLACK wants to fire this step.
        /// @return Trigger permission and any new decision.
        Decision Update(const View& view, const Contact& contact, CoverProbe& world, float now, float delta, bool firing);

        /// @return Signed fraction of full reach, positive to the soldier's right.
        float GetAmount() const noexcept
        {
            const float magnitude = phase < 0.f ? -phase : phase;
            return reach * phase * magnitude * (3.f - 2.f * magnitude);
        }

        /// Tests a lateral sweep including a safety margin before applying it to a native origin.
        ///
        /// @param world Collision queries for the active area.
        /// @param from Unshifted eye or barrel.
        /// @param right Horizontal unit vector to the right.
        /// @param amount Signed fraction of full reach.
        /// @return Shifted point, or no point if the sweep meets cover.
        static std::optional<black::Vector3> Shift(CoverProbe& world, const black::Vector3& from, const black::Vector3& right, float amount);

    private:
        /// @param world Collision queries for the active area.
        /// @param view Current barrel and lateral direction.
        /// @param last Previously observed gaze target.
        /// @param amount Signed fraction of full reach.
        /// @return Whether both origins can move there and both lines remain clear.
        bool CanSee(CoverProbe& world, const View& view, const black::Vector3& last, float amount) const;

        float phase = 0.f;          ///< Normalized travel phase, eased before use by eyes, muzzle and skeleton.
        float reach = 1.f;          ///< Smallest unobstructed extension found on entry.
        Actor opponent;             ///< Only this occupant may complete the peek.
        black::Vector3 eye = {};    ///< Latest native eye before applying lean.
        black::Vector3 anchor = {}; ///< Position where this piece of cover was checked.
        float sampled = -1.f;       ///< Last native sight update.
        float entered = -1.f;       ///< First step out of cover.
        float side = 0.f;           ///< Requested direction or zero when withdrawing.
        float retry = 0.f;          ///< Earliest next cover test.
    };
}
