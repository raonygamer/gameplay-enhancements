#include <gameplay/ai/Squad.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <numbers>
#include <ranges>

namespace gameplay::ai
{
    namespace
    {
        using black::Vector3;

        /// @param a First point.
        /// @param b Second point.
        /// @return Displacement on the ground plane from b to a.
        Vector3 Difference(const Vector3& a, const Vector3& b) noexcept
        {
            return { a[0] - b[0], 0.f, a[2] - b[2] };
        }

        /// @param a First horizontal displacement.
        /// @param b Second horizontal displacement.
        /// @return Dot product in the ground plane.
        float Dot(const Vector3& a, const Vector3& b) noexcept
        {
            return a[0] * b[0] + a[2] * b[2];
        }

        /// @param delta Horizontal displacement.
        /// @return Unit vector, or zero when the points coincide.
        Vector3 Direction(const Vector3& delta) noexcept
        {
            const float distance = std::sqrt(Dot(delta, delta));
            if (distance < .01f)
                return {};
            return { delta[0] / distance, 0.f, delta[2] / distance };
        }

        /// @param from Starting position.
        /// @param along Unit direction on the ground plane.
        /// @param distance Metres to move.
        /// @return New position at the original height.
        Vector3 Offset(const Vector3& from, const Vector3& along, float distance) noexcept
        {
            return { from[0] + along[0] * distance, from[1], from[2] + along[2] * distance };
        }

        /// @param other Soldier offering protection.
        /// @param point Last observed opponent position.
        /// @return Whether the shield's front is between the opponent and the soldier.
        bool IsFacing(const Soldier& other, const Vector3& point) noexcept
        {
            const float radians = other.Yaw * (std::numbers::pi_v<float> / 180.f);
            return Dot({ std::sin(radians), 0.f, std::cos(radians) }, Direction(Difference(point, other.Position))) >= .75f;
        }
    }

    WeaponRole GetRole(std::uint64_t name) noexcept
    {
        switch (name)
        {
        case *black::ResourceKey::Encode("BG1_SMG"):
        case *black::ResourceKey::Encode("BG1_SM5"):
        case *black::ResourceKey::Encode("BG1_SM3"):
        case *black::ResourceKey::Encode("BG1_MC5"):
        case *black::ResourceKey::Encode("BG1_SHG"):
        case *black::ResourceKey::Encode("BG1_SH5"):
        case *black::ResourceKey::Encode("BG1_RM1"):
        case *black::ResourceKey::Encode("BG1_RM5"):
            return WeaponRole::Close;
        case *black::ResourceKey::Encode("BG1_ASR"):
        case *black::ResourceKey::Encode("BG1_AS5"):
        case *black::ResourceKey::Encode("BG1_M16"):
        case *black::ResourceKey::Encode("BG1_M45"):
        case *black::ResourceKey::Encode("BG1_AK1"):
        case *black::ResourceKey::Encode("BG1_AK5"):
        case *black::ResourceKey::Encode("BG1_HVY"):
        case *black::ResourceKey::Encode("BG1_HV5"):
            return WeaponRole::Rifle;
        default:
            return WeaponRole::General;
        }
    }

    Contact* Squad::Member::Find(std::int32_t id) noexcept
    {
        for (auto& contact : Contacts)
            if (contact.GetTarget().ID == id)
                return &contact;
        return nullptr;
    }

    auto Squad::Members() noexcept
    {
        return std::views::iota(std::size_t{}, used + 1) | std::views::transform([this](std::size_t page) -> Page&
        {
            return page ? *pages[page - 1] : first;
        }) | std::views::join;
    }

    auto Squad::Members() const noexcept
    {
        return std::views::iota(std::size_t{}, used + 1) | std::views::transform([this](std::size_t page) -> const Page&
        {
            return page ? *pages[page - 1] : first;
        }) | std::views::join;
    }

    void Squad::ClearObservers() noexcept
    {
        for (auto& member : Members())
            member = {};
        used = 0;
        retry = 0.f;
    }

    Squad::Member* Squad::Get(Actor soldier, float now) noexcept
    {
        auto* oldest = &first.front();
        for (auto& member : Members())
        {
            if (member.State.Self.ID == soldier.ID)
            {
                if (member.State.Self == soldier && now >= member.Updated)
                    return &member;
                member = {};
                oldest = &member;
                break;
            }
            if (member.Retain < oldest->Retain)
                oldest = &member;
        }
        // Prefer a released slot or an idle controller. Do not let a busy scene continuously
        // evict all observations before the soldiers have time to act on them.
        if (oldest->Retain >= now)
        {
            if (used == pages.size())
            {
                if (now < retry)
                    return nullptr;
                try
                {
                    pages.push_back(std::make_unique<Page>());
                }
                catch (const std::bad_alloc&)
                {
                    retry = now + 1.f;
                    return nullptr;
                }
            }
            oldest = &pages[used++]->front();
        }
        *oldest = {};
        oldest->State.Self = soldier;
        oldest->Retain = now + .2f;
        return oldest;
    }

    HabitRecord& Squad::Learn(std::uint64_t player) noexcept
    {
        auto* oldest = &players.front();
        for (auto& knowledge : players)
        {
            if (!knowledge.Seen)
            {
                oldest = &knowledge;
                break;
            }
            if (knowledge.Player == player)
            {
                knowledge.Seen = ++observations;
                return knowledge.Reports;
            }
            if (knowledge.Seen < oldest->Seen)
                oldest = &knowledge;
        }
        *oldest = { player, ++observations, {} };
        return oldest->Reports;
    }

    void Squad::See(Actor observer, Actor target, const Vector3& point, float now, float height) noexcept
    {
        if (observer.ID < 0 || target.ID < 0 || observer.ID == target.ID || !std::isfinite(now) || now < 0.f)
            return;
        auto* self = Get(observer, now);
        auto* contact = self ? self->Find(target.ID) : nullptr;
        if (!contact)
        {
            // A different observer may be the first to see the new occupant of a reused slot.
            for (auto& member : Members())
                if (const auto* prior = member.Find(target.ID))
                {
                    if (prior->GetTarget() != target)
                        Retire(target.ID);
                    break;
                }
            if (!self)
                return;
            // A crowd passing through the field of view must not erase the selected opponent.
            contact = &*std::ranges::min_element(self->Contacts, {}, [selected = self->State.Selected](const Contact& previous)
            {
                if (selected >= 0 && previous.GetTarget().ID == selected)
                    return std::numeric_limits<float>::max();
                return previous.GetTime();
            });
        }
        else if (contact->GetTarget() != target)
            Retire(target.ID);
        const bool moving = self->State.Moving || self->Posture.GetAmount() != 0.f;
        contact->See(target, point, now, target.Player ? &Learn(*target.Player) : nullptr, height, moving);
        self->Retain = std::max(self->Retain, now + Contact::Pursuit);
    }

    void Squad::Block(Actor observer, Actor target, float now) noexcept
    {
        if (observer.ID < 0 || target.ID < 0)
            return;
        for (auto& member : Members())
            if (member.State.Self == observer)
            {
                auto* contact = member.Find(target.ID);
                if (contact && contact->GetTarget() != target)
                    Retire(target.ID);
                else if (contact)
                {
                    contact->Block(now);
                    // The next squadmate may think before this observer does.
                    if (member.Target == target && !contact->IsVisible(now))
                    {
                        member.Target = {};
                        member.Fired = -1.f;
                    }
                }
                return;
            }
    }

    void Squad::Retire(std::int32_t id) noexcept
    {
        if (id < 0)
            return;
        for (auto& member : Members())
        {
            if (member.State.Self.ID < 0)
                continue;
            if (member.State.Self.ID == id)
            {
                member = {};
                continue;
            }
            if (member.Assisting.ID == id || member.State.Selected == id)
                member.Until = 0.f;
            if (member.Opponent == id || member.Cover.ID == id)
            {
                member.Opponent = -1;
                member.Reserved = 0.f;
                member.Cover = {};
            }
            if (member.Target.ID == id)
            {
                member.Target = {};
                member.Fired = -1.f;
            }
            if (member.State.Selected == id)
            {
                member.Facing = {};
                member.Posture = {};
            }
            if (auto* contact = member.Find(id))
                *contact = {};
        }
    }

    void Squad::Handover() noexcept
    {
        ClearObservers();
        for (auto& knowledge : players)
            knowledge.Reports.Handover();
    }

    void Squad::Reset() noexcept
    {
        ClearObservers();
        players.fill({});
        observations = 0;
    }

    bool Squad::Turn(const Soldier& soldier, const Reaction::Angles& before, Reaction::Angles& after, float desired, float now, float delta) noexcept
    {
        if (soldier.Self.ID < 0 || !std::isfinite(now) || now < 0.f)
            return true;
        auto* found = Get(soldier.Self, now);
        if (!found)
            return true;
        auto& self = *found;
        const auto* sight = soldier.Selected < 0 ? nullptr : self.Find(soldier.Selected);
        const float seen = sight && sight->IsVisible(now) ? sight->GetTime() : -1.f;
        return self.Facing.Turn(before, after, desired, soldier.Selected, seen, now, delta);
    }

    float Squad::SetEye(Actor soldier, const Vector3& eye, float now) noexcept
    {
        for (auto& member : Members())
            if (member.State.Self == soldier)
            {
                if (now < member.Updated || now - member.Updated > .2f)
                    member.Posture = {};
                member.Posture.SetEye(eye, now);
                return member.Posture.GetAmount();
            }
        return 0.f;
    }

    CornerPeek::Decision Squad::Peek(const Soldier& soldier, const std::optional<CornerPeek::View>& view, CoverProbe& world, float now, float delta)
    {
        if (soldier.Self.ID < 0 || !std::isfinite(now) || now < 0.f)
            return {};
        auto* found = Get(soldier.Self, now);
        if (!found)
            return {};
        auto& self = *found;
        const auto* sight = soldier.Selected < 0 ? nullptr : self.Find(soldier.Selected);
        // Low ammunition rules out a new peek. Pulling back in mid-burst would put the muzzle
        // behind cover while BLACK still sees the target from the previous sight test.
        const bool unavailable = soldier.Interrupted || (soldier.LowAmmo && !self.Posture.GetAmount());
        if (!view || !sight || !soldier.Mobile || soldier.Moving || soldier.Shield || unavailable || now < self.Reserved)
        {
            self.Posture = {};
            return {};
        }
        return self.Posture.Update(*view, *sight, world, now, delta, soldier.Firing);
    }

    std::optional<Step> Squad::Update(const Soldier& soldier, float now, CoverProbe* world)
    {
        if (soldier.Self.ID < 0 || !std::isfinite(now) || now < 0.f || !std::ranges::all_of(soldier.Position, [](float n)
        {
            return std::isfinite(n);
        }))
            return {};
        auto* found = Get(soldier.Self, now);
        if (!found)
            return {};
        auto& self = *found;
        // A fresh hit or a nearly spent magazine takes priority over an offensive
        // cooldown, but never cancels a step the title is still executing.
        if (world && soldier.IsExposed() && !self.State.IsExposed())
            self.Consider = std::min(self.Consider, std::max(now, self.Reserved));
        self.State = soldier;
        self.Updated = now;
        self.Retain = std::max(self.Retain, now + .2f);
        if (self.Opponent >= 0 && (!soldier.Mobile || soldier.Selected != self.Opponent))
        {
            self.Opponent = -1;
            self.Reserved = 0.f;
            self.Cover = {};
        }
        auto* sight = soldier.Selected >= 0 ? self.Find(soldier.Selected) : nullptr;
        const auto target = sight && sight->IsVisible(now) ? sight->GetTarget() : Actor{};
        if (self.Target != target)
        {
            self.Target = target;
            self.Until = 0.f;
            self.Fired = -1.f;
        }
        if (soldier.Moving || !soldier.Mobile || self.Fired < 0.f || now - self.Fired > 1.2f)
            self.Engaged = -1.f;
        if (target.ID >= 0 && soldier.Firing)
        {
            self.Fired = now;
            if (self.Engaged < 0.f && now >= self.Until && soldier.Mobile && !soldier.Moving)
                self.Engaged = now;
        }
        if (!soldier.Mobile)
            self.Posture = {};
        if (!sight || !soldier.Mobile || soldier.Moving || soldier.Shield || self.Posture.GetAmount() || now < self.Consider)
            return {};
        const auto habit = sight->GetPattern(now);
        if (target.ID < 0 && habit != Habit::Peek)
            return {};

        // Keep probing independent of frame rate. A rejected move makes no reservation.
        self.Consider = now + .25f;
        if (world && soldier.IsExposed() && target.ID >= 0 && now >= self.Reserved)
        {
            // Don't abandon a protected reload to take shelter behind an ally.
            const auto& feet = soldier.Position;
            if (world->Trace({ feet[0], feet[1] + 1.35f, feet[2] }, sight->GetAim()))
                return {};
            if (auto cover = Shelter(self, *sight, *world))
            {
                self.Consider = now + .5f;
                return cover;
            }
        }
        const auto step = Plan(self, *sight, habit);
        if (step)
            self.Consider = now + .65f;
        return step;
    }

    void Squad::Accepted(Actor soldier, const Step& step, float now) noexcept
    {
        if (soldier.ID < 0 || !std::isfinite(now) || now < 0.f)
            return;
        auto* found = Get(soldier, now);
        if (!found)
            return;
        auto& self = *found;
        const auto delta = Difference(step.Destination, self.State.Position);
        self.Reserved = now + std::clamp(.75f + std::sqrt(Dot(delta, delta)) / 1.65f, 1.8f, 2.8f);
        // A sighting at any point during the move expires before this reservation loses priority.
        self.Retain = self.Reserved + Contact::Pursuit;
        if (step.Partner.ID >= 0)
            for (auto& gun : Members())
                if (gun.State.Self == step.Partner)
                {
                    gun.Engaged = -1.f;
                    gun.Assisting = soldier;
                    gun.Until = self.Reserved;
                    break;
                }
        self.Engaged = -1.f;
        self.Opponent = self.State.Selected;
        self.Destination = step.Destination;
        self.Consider = now + 3.25f;
        self.Cover = {};
        if (step.Reason == Tactic::Shield || step.Reason == Tactic::Screen)
        {
            self.Cover = step.Partner;
            // Reconsider the firing lane shortly before BLACK resumes its return to the post.
            self.Consider = self.Reserved - .4f;
            self.Exit = now + 4.f;
        }
    }

    bool Squad::IsAdvancing(Actor soldier, std::int32_t target, const black::Vector4& destination, float now) const noexcept
    {
        if (soldier.ID < 0 || target < 0)
            return false;
        for (const auto& member : Members())
            if (member.State.Self == soldier)
                return member.Opponent == target && now >= member.Updated && now < member.Reserved &&
                       member.Destination[0] == destination[0] && member.Destination[1] == destination[1] && member.Destination[2] == destination[2];
        return false;
    }

    float Squad::GetLean(Actor soldier, std::int32_t target, float now) const noexcept
    {
        if (soldier.ID < 0 || target < 0)
            return 0.f;
        for (const auto& member : Members())
            if (member.State.Self == soldier && member.State.Selected == target && now >= member.Updated && now - member.Updated <= .2f)
                return member.Posture.GetAmount();
        return 0.f;
    }

    bool Squad::IsClear(const Member& self, const Vector3& end) const noexcept
    {
        const auto& from = self.State.Position;
        const auto delta = Difference(end, from);
        const float length = Dot(delta, delta);
        if (!(length >= .65f * .65f && length <= 3.4f * 3.4f))
            return false;
        for (const auto& other : Members())
        {
            if (&other == &self || other.Updated < 0.f || self.Updated - other.Updated > .2f ||
                std::abs(other.State.Position[1] - from[1]) > 1.2f)
                continue;
            // Reserve the swept segment, including its goal, until the move finishes.
            const auto near = [&](const Vector3& point)
            {
                const auto gap = Difference(point, from);
                const float t = std::clamp(Dot(gap, delta) / length, 0.f, 1.f);
                const auto separation = Offset(gap, delta, -t);
                return Dot(separation, separation) < .8f * .8f;
            };
            const auto gap = Difference(other.State.Position, from);
            if (near(other.State.Position))
            {
                const auto finish = Difference(other.State.Position, end);
                if (Dot(gap, delta) > 0.f || Dot(finish, finish) < .8f * .8f)
                    return false;
            }
            if (self.Updated >= other.Reserved)
                continue;
            if (near(other.Destination))
                return false;
            const auto travel = Difference(other.Destination, other.State.Position);
            const float span = Dot(travel, travel);
            if (span < .0001f)
                continue;
            const auto toEnd = Difference(end, other.State.Position);
            const auto closest = Offset(toEnd, travel, -std::clamp(Dot(toEnd, travel) / span, 0.f, 1.f));
            if (Dot(closest, closest) < .8f * .8f)
                return false;
            const auto cross = [](const Vector3& a, const Vector3& b)
            {
                return a[0] * b[2] - a[2] * b[0];
            };
            const float divider = cross(delta, travel);
            if (std::abs(divider) < .0001f)
                continue;
            const float t = cross(gap, travel) / divider;
            const float u = cross(gap, delta) / divider;
            if (t > 0.f && t < 1.f && u > 0.f && u < 1.f)
                return false;
        }
        return true;
    }

    std::optional<Step> Squad::Shelter(const Member& self, const Contact& sight, CoverProbe& world) const
    {
        const auto& from = self.State.Position;
        const auto threat = sight.GetAim();
        const auto gap = Difference(threat, from);
        if (Dot(gap, gap) < 4.f * 4.f)
            return {};
        const auto ahead = Direction(gap);
        const Vector3 side = { ahead[2], 0.f, -ahead[0] };
        const Vector3 eye = { from[0], from[1] + 1.35f, from[2] };
        const float preferred = (self.State.Self.ID & 1) ? 1.f : -1.f;
        std::optional<Step> cover;
        // Include a retreat around the near edge when a bound has carried the
        // shooter past cover. A straight line back through that wall is invalid.
        constexpr std::array<std::array<float, 2>, 5> Positions = {
            { { 1.f, 0.f }, { 1.25f, 1.3f }, { 1.9f, 0.f }, { 1.65f, 2.f }, { 2.8f, 0.f } }
        };
        for (const auto& [width, retreat] : Positions)
        {
            const auto centre = Offset(from, ahead, -retreat);
            for (float sign : { preferred, -preferred })
            {
                const auto end = Offset(centre, side, width * sign);
                const Vector3 shoulder = { end[0], eye[1], end[2] };
                const auto* wall = world.Trace(shoulder, threat);
                if (!wall || std::abs(wall->Normal[1]) > .4f || wall->Normal[0] * wall->Normal[0] + wall->Normal[2] * wall->Normal[2] < .8f)
                    continue;
                const auto separation = Difference({ wall->Point[0], wall->Point[1], wall->Point[2] }, end);
                const float distance = Dot(separation, separation);
                if (!(distance >= .15f * .15f && distance <= 2.25f * 2.25f) ||
                    world.Trace(eye, shoulder) || !world.Trace({ end[0], end[1] + .85f, end[2] }, threat) || !IsClear(self, end))
                    continue;
                // A post or the last few centimetres of an edge may protect the
                // centreline alone. Leave room for both shoulders during the reload.
                if (!world.Trace(Offset(shoulder, side, -.2f), threat) || !world.Trace(Offset(shoulder, side, .2f), threat))
                    continue;
                if (cover)
                {
                    cover->Alternate = end;
                    return cover;
                }
                cover = Step{ Tactic::Shelter, end, sight.GetPosition(), {}, {} };
            }
        }
        return cover;
    }

    std::optional<Step> Squad::Plan(const Member& self, const Contact& sight, Habit habit) const noexcept
    {
        const auto& soldier = self.State;
        const auto& from = soldier.Position;
        const auto& point = sight.GetPosition();
        const auto distance = Difference(point, from);
        if (Dot(distance, distance) < 5.f * 5.f || Dot(distance, distance) > 45.f * 45.f)
            return {};

        const float now = self.Updated;
        const auto ahead = Direction(distance);
        const Vector3 right = { ahead[2], 0.f, -ahead[0] };
        const Soldier* shooter = nullptr;
        const Soldier* partner = nullptr;
        float support = 14.f * 14.f;
        float nearest = 14.f * 14.f;
        std::optional<Step> cover;
        float cost = 0.f;
        bool emerge = false;
        for (const auto& other : Members())
        {
            const auto& ally = other.State;
            if (&other == &self || other.Updated < 0.f || now - other.Updated > .2f ||
                ally.Group != soldier.Group || std::abs(ally.Position[1] - from[1]) > 1.2f)
                continue;
            const auto gap = Difference(ally.Position, from);
            const float range = Dot(gap, gap);
            if (range > 14.f * 14.f)
                continue;
            // A committed pair keeps its firing lane. Other pairs can still move.
            if (now < other.Reserved || (now < other.Until && other.Assisting != soldier.Self))
                continue;
            if (self.Cover == ally.Self && now <= self.Exit && range < 2.4f * 2.4f && Dot(gap, ahead) > 0.f && std::abs(Dot(gap, right)) < .8f)
                emerge = true;
            if (other.Target != sight.GetTarget() || (ally.IsExposed() && !ally.Shield))
                continue;
            // A moving rifle can still support a flank while firing. Only a stationary one makes cover.
            const bool covering = !ally.IsExposed() && other.Fired >= 0.f && now - other.Fired < 1.f && (!ally.Moving || ally.Firing);
            const bool pair = (soldier.Role == WeaponRole::Close && ally.Role == WeaponRole::Rifle) ||
                              (soldier.Role == WeaponRole::Rifle && ally.Role == WeaponRole::Close);
            if (pair && covering && !ally.Shield && range < support)
            {
                partner = &ally;
                support = range;
            }
            if (covering && range < nearest)
            {
                shooter = &ally;
                nearest = range;
            }
            const bool shield = ally.Shield && IsFacing(ally, point);
            // During a burst only tuck in if the shield bearer can keep up the fire.
            const bool wait = (soldier.Firing && !covering) || habit == Habit::Route || habit == Habit::Peek || now < self.Exit;
            if (ally.Moving || range > 4.5f * 4.5f || std::abs(ally.Position[1] - from[1]) > .45f ||
                (!shield && (!soldier.IsExposed() || !covering)) || (ally.Shield && !shield) ||
                (!soldier.IsExposed() && wait))
                continue;

            // Line up behind the chest or shield, never through the ally. Prefer an intact shield.
            auto end = Offset(ally.Position, Direction(Difference(ally.Position, point)), 1.2f);
            end[1] = from[1];
            const auto delta = Difference(end, from);
            const float effort = Dot(delta, delta) + (shield ? 0.f : 12.f);
            if ((!cover || effort < cost) && IsClear(self, end))
            {
                cover = { shield ? Tactic::Shield : Tactic::Screen, end, point, ally.Self, {} };
                cost = effort;
            }
        }

        if (now < self.Until || (now < self.Reserved && (!emerge || soldier.IsExposed())))
            return {};
        if (cover)
            return cover;
        const bool pinned = self.Engaged >= 0.f && now - self.Engaged >= 1.35f;
        if (soldier.IsExposed() || (!emerge && !shooter && habit == Habit::None && !pinned))
            return {};
        if (partner && !emerge && habit != Habit::Route && habit != Habit::Peek)
            shooter = partner;

        // Spread away from the gun keeping pressure on the target. A witnessed route instead
        // suggests which side to cut off. A repeated peek can be challenged during a brief absence.
        float side = (soldier.Self.ID & 1) ? 1.f : -1.f;
        if (shooter)
            side = std::copysign(1.f, Dot(right, Difference(from, shooter->Position)));
        Tactic reason = shooter ? Tactic::Flank : Tactic::Displace;
        if (emerge)
            reason = Tactic::Clear;
        else if (habit == Habit::Peek)
            reason = Tactic::Peek;
        else if (habit == Habit::Hold)
            reason = Tactic::Hold;
        else if (habit == Habit::Route)
        {
            reason = Tactic::Route;
            const float across = Dot(sight.GetTravel(), right);
            if (std::abs(across) > .6f)
                side = std::copysign(1.f, across);
        }

        const bool pressing = !emerge && habit != Habit::None;
        float forward = pressing ? 1.1f : .35f;
        float width = pressing ? 3.f : 2.2f;
        if (emerge)
            width = 1.4f;
        float alternateWidth = 1.55f;
        if (reason == Tactic::Clear || (!shooter && reason != Tactic::Route))
            alternateWidth = emerge ? -1.4f : -2.2f;
        if (partner && (reason == Tactic::Flank || reason == Tactic::Hold))
        {
            // Leave the other gun firing. Move nearer only with actual rifle support,
            // peeling out to one side instead of crossing the covering fire.
            if (soldier.Role == WeaponRole::Close && Dot(distance, distance) >= 9.f * 9.f)
            {
                reason = Tactic::Advance;
                forward = 2.25f;
                width = 1.6f;
                alternateWidth = .95f;
            }
            else if (soldier.Role == WeaponRole::Rifle)
            {
                const auto gap = Difference(partner->Position, from);
                // When there is already a clean supporting angle, keep it.
                if (Dot(gap, ahead) >= 2.f && std::abs(Dot(gap, right)) >= 1.5f)
                    return {};
                reason = Tactic::Support;
                forward = Dot(gap, ahead) < 2.f ? -1.6f : 0.f;
                width = 1.9f;
                alternateWidth = 1.15f;
            }
        }
        const auto origin = Offset(from, ahead, forward);
        // A scripted post can pull the soldier back to the start of a completed move.
        // Don't expose him at exactly the same place on the next independent bound.
        if (!shooter && !emerge && reason != Tactic::Route && soldier.Selected == self.Opponent && now < self.Reserved + 6.f)
        {
            const auto repeat = Difference(Offset(origin, right, side * width), self.Destination);
            if (Dot(repeat, repeat) < 1.5f * 1.5f)
                side = -side;
        }
        const auto end = Offset(origin, right, side * width);
        const auto alternate = Offset(origin, right, side * alternateWidth);
        const bool primary = IsClear(self, end);
        const bool second = IsClear(self, alternate);
        if (!primary && !second)
            return {};
        Step step = { reason, primary ? end : alternate, point, shooter ? shooter->Self : Actor{}, {} };
        if (primary && second)
            step.Alternate = alternate;
        return step;
    }
}
