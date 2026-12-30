#pragma once

#include <gameplay/ai/Squad.hpp>

#include <foundry/GAllocation.hpp>
#include <foundry/game/CodeSite.hpp>

namespace black
{
    struct AIBrain;
    struct Character;
    struct World;
}

namespace foundry
{
    struct ModContext;
}

namespace gameplay
{
    class InsaneRun;

    namespace network
    {
        class CampaignRules;
    }
}

namespace gameplay::ai
{
    /// Adds occasional steps to native infantry combat on the solo game or campaign authority.
    /// Hooks and their guest scratch run on the title thread for the lifetime of Gameplay+.
    class SquadTactics : private CoverProbe
    {
    public:
        /// @param code Search over the running title.
        /// @return Whether the sight, combat and movement sites are supported.
        static bool Supported(const foundry::game::CodeSearch& code);

        /// @param context Borrowed machine and hooks.
        /// @param insane Active difficulty decision.
        /// @param campaign Current owner of the campaign simulation.
        SquadTactics(foundry::ModContext& context, const InsaneRun& insane, const network::CampaignRules& campaign);

        /// @note Read on the simulation thread before submitting the pose.
        /// @param brain Native controller being animated on the authority.
        /// @return Signed fraction of LeanPose::Reach, positive to the soldier's right, or zero at rest.
        float GetLean(const black::AIBrain& brain) const noexcept;

    private:
        /// @return The active authoritative world, or null outside an INSANE firefight.
        const black::World* GetScene() noexcept;

        /// @param brain Observer whose own sight check just ran.
        /// @param target Candidate tested by BLACK.
        /// @param visible Whether the visual test succeeded.
        /// @param height Height above the target's feet of the successful ray, ignored on failure.
        void Observe(const black::AIBrain& brain, const black::Character& target, bool visible, float height) noexcept;

        /// @param context Source of title hooks for the native gaze and shot origins.
        void BindCover(foundry::ModContext& context);

        /// @param from Start of an obstruction check.
        /// @param to End of the segment.
        /// @return First obstruction in the reusable aligned scratch, or null when clear.
        const black::WorldHit* Trace(const black::Vector3& from, const black::Vector3& to) override;

        /// @param brain Controller after its native decisions.
        void Think(black::AIBrain& brain);

        /// Checks a short step using the soldier's own movement handler.
        ///
        /// @param brain Controller requesting the step.
        /// @param step Proposed tactic and reference sighting.
        /// @param end Proposed destination.
        /// @return Whether BLACK accepted the move.
        bool Move(black::AIBrain& brain, const Step& step, const black::Vector3& end);

        const InsaneRun& run;                ///< Current difficulty.
        const network::CampaignRules& rules; ///< Authority supplied by Gameplay+.
        const bool trace;                    ///< Report movement requests during a debug HTTP session.
        foundry::GAllocation scratch;        ///< Single reusable aligned title allocation.
        Squad squad;                         ///< Observations and reservations in the current mission.
        Reaction::Angles before = {};        ///< Angles at entry to the native adjustment on the simulation thread.
        std::uint64_t launch = 0;            ///< Serial of the current INSANE run.
        std::uint64_t session = 0;           ///< Campaign authority, zero for solo play.
        std::uint8_t level = 0;              ///< Current mission on the disc.
        float time = -1.f;                   ///< Last simulation time, negative outside a scene.
        std::int32_t unit = 0;               ///< Last unit before a handover.
    };
}
