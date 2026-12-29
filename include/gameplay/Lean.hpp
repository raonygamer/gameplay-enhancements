#pragma once

#include <gameplay/LeanPose.hpp>

#include <foundry/Mod.hpp>
#include <foundry/events/EventBus.hpp>
#include <foundry/game/CodeSite.hpp>
#include <foundry/input/controls/ModAction.hpp>

#include <optional>

namespace gameplay
{
    namespace network
    {
        class CampaignRules;
    }

    /// Resolves the same first-person eye locally and for each player under server control.
    class GAMEPLAY_API Lean
    {
    public:
        /// After the view is written, before BLACK places the weapon and tests muzzle clearance.
        static const std::array<foundry::game::CodeSite, 1> Sites;

        /// Registers both directions and installs the view hook for the lifetime of the mod.
        ///
        /// @param context Borrowed loader services.
        /// @param campaign Current admission and input routes.
        /// @param local Whether this title has a controllable local view.
        Lean(foundry::ModContext& context, network::CampaignRules& campaign, bool local);

    private:
        /// Registered only for a playable local camera.
        struct Actions
        {
            /// @param context Borrowed loader services.
            explicit Actions(foundry::ModContext& context);

            foundry::input::ModAction Left;  ///< Hold to look around the left edge.
            foundry::input::ModAction Right; ///< Hold to look around the right edge.
            LeanPose Pose;                   ///< Local prediction.
        };

        /// Aligned inputs and output for BLACK's world collision query.
        struct Probe
        {
            black::WorldHit Hit;  ///< Nearest obstruction.
            black::Vector4 Start; ///< Unmodified eye.
            black::Vector4 End;   ///< Extended sweep endpoint.
        };

        /// Applies one collision-constrained pose after placing the player's eye.
        /// @param pose Independent state for this player.
        /// @param view Unmodified world transform shared by aiming and the weapon rig.
        /// @param delta Simulation seconds.
        /// @param direction Held input or zero to centre.
        void Apply(LeanPose& pose, black::CameraMatrix& view, float delta, float direction);

        /// Probes scenery and props with aligned arguments in title memory.
        ///
        /// @param eye Centre of the unmodified view.
        /// @param sweep Requested displacement.
        /// @return Borrowed result valid until the next probe, null on allocation failure.
        const black::WorldHit* Trace(const black::Vector3& eye, const black::Vector3& sweep);

        std::optional<Actions> actions;                ///< Absent on a headless authority.
        foundry::GPointer<Probe> probe;                ///< Aligned title scratch shared by sequential title-thread traces.
        foundry::events::EventBus::Subscription views; ///< Authority view callbacks withdrawn before teardown.
    };
}
