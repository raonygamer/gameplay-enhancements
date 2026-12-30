#include <gameplay/encounters/EncounterPlan.hpp>
#include <gameplay/encounters/Museum.hpp>

#include <foundry/GPointer.hpp>

#include <bjit/guest/Machine.hpp>
#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <set>

/// Synthetic relocated scripts exercise composition without requiring a disc.
namespace
{
    using namespace black;
    using namespace foundry::script;
    using namespace gameplay::encounters;
    using foundry::GPointer;
    using runner::tests::Suite;

    constexpr ScriptKey Earlier = { 17, 19 }; ///< A timer contributed by a preceding subscriber.

    /// One relocated file. The editor owns the appended data independently.
    struct alignas(16) File
    {
        std::array<ScriptRecord, 16> Records; ///< Original table.
        std::array<AreaRecord, 4> Areas;      ///< One entry trigger per post.
        std::array<SpawnRecord, 4> Sources;   ///< Infantry or museum templates.
        TimerRecord Timer;                    ///< Breach relay.
        HoldRecord Order;                     ///< Order used by native attackers.
        std::array<ScriptKey, 4> Links;       ///< Original links.
        std::array<ScriptKey, 4> Deaths;      ///< Original mission outputs.

        /// @tparam T Payload stored in this file.
        /// @param header Script being built.
        /// @param key Stable identity.
        /// @param kind Dispatch index.
        /// @param payload Relocated data to reference.
        template <typename T>
        void Add(StageScript& header, ScriptKey key, std::uint32_t kind, T& payload)
        {
            header.Records = GPointer<ScriptRecord>::Of(Records.data()).GetAddress();
            Records.at(header.Count++) = { kind, std::bit_cast<std::int32_t>(GPointer<T>::Of(&payload).GetAddress()), key };
        }
    };

    /// @tparam Test Assertion group.
    /// @param test Callback given the guest and a zeroed file in its address space.
    template <typename Test>
    void WithFile(Test test)
    {
        bjit::guest::Machine machine;
        foundry::GAllocation original;
        RUNNER_CHECK(original.Reserve(machine, sizeof(File)));
        if (original)
            test(machine, *GPointer<File>(original.GetAddress()));
    }

    /// @param script Shared relocation editor.
    /// @param from Native area or timer that another mod already changed.
    void Extend(UnitScript& script, ScriptKey from)
    {
        const std::array timers = { Addition<TimerRecord>{ Earlier, { 0, 0, 1.f, {} } } };
        const std::array edges = { Link{ from, Earlier } };
        RUNNER_CHECK(script.Apply({ .Timers = timers, .Links = edges }).has_value());
    }

    /// @param machine Synthetic stage's guest.
    /// @param file Storage for the original area and templates.
    /// @param posts All arrivals selected for one unit.
    void Exercise(bjit::guest::Machine& machine, File& file, std::span<const Post> posts)
    {
        file = {};
        StageScript header = {};
        for (std::size_t i = 0; i < posts.size(); ++i)
        {
            const auto& post = posts[i];
            auto& area = file.Areas[i];
            file.Links[i] = post.Output;
            area.Armed = 1;
            area.Links = GPointer<ScriptKey>::Of(&file.Links[i]).GetAddress();
            area.LinkCount = 1;
            file.Add(header, post.Area, AreaRecord::Kind, area);

            auto& source = file.Sources[i];
            file.Deaths[i] = post.Area;
            source.Class = post.Class;
            source.Difficulties = 7;
            source.Count = 1;
            source.Links = GPointer<ScriptKey>::Of(&file.Deaths[i]).GetAddress();
            source.LinkCount = 1;
            source.Targets = source.Routes = source.Links;
            source.TargetCount = source.RouteCount = 1;
            source.Delay = 10.f;
            source.GrenadeCount = 2;
            source.ThrowsGrenades = 1;
            file.Add(header, post.Source, SpawnRecord::FirstEnemy + post.Class, source);
            ++header.Spawns;
        }

        UnitScript script(machine, header);
        Extend(script, posts.front().Area);
        const auto start = header.Records;
        std::array changed = { posts.front() };
        changed.front().Output = {};
        RUNNER_CHECK(!EncounterPlan::Install(script, changed));
        auto& last = file.Sources[posts.size() - 1];
        last.Enabled = 1;
        RUNNER_CHECK(!EncounterPlan::Install(script, posts));
        RUNNER_CHECK(header.Records == start && !script.Find(posts.front().GetKey()));
        last.Enabled = 0;
        last.Difficulties = 3;
        RUNNER_CHECK(!EncounterPlan::Install(script, posts));
        last.Difficulties = 7;
        auto& gate = file.Areas[posts.size() - 1];
        gate.Armed = 0;
        // A prior subscriber may already have relocated the first area.
        if (posts.size() > 1)
            RUNNER_CHECK(!EncounterPlan::Install(script, posts));
        gate.Armed = 1;
        RUNNER_CHECK(header.Records == start && !script.Find(posts.front().GetKey()));
        RUNNER_CHECK(EncounterPlan::Install(script, posts).has_value());
        RUNNER_CHECK(header.Spawns == 2 * posts.size());
        RUNNER_CHECK(header.OtherCounts[StageScript::OrderList] == posts.size());

        for (const auto& post : posts)
        {
            const auto* order = script.GetHold(post.GetOrder());
            const auto* point = script.GetSpawn(post.GetKey());
            RUNNER_CHECK(order && point);
            if (!order || !point)
                continue;
            RUNNER_CHECK(order->Placement == post.Placement && order->Radius == post.Radius && order->Animations == HoldRecord::NoAnimations);
            RUNNER_CHECK(point->Placement == post.Placement && point->Order == post.GetOrder() && point->Class == post.Class);
            RUNNER_CHECK(point->Weapon[0] == static_cast<std::uint32_t>(post.Weapon) && point->Weapon[1] == post.Weapon >> 32);
            RUNNER_CHECK(!point->Targets && !point->Routes && !point->TargetCount && !point->RouteCount && !point->GrenadeCount && !point->ThrowsGrenades);
            RUNNER_CHECK(!point->Enabled && point->Count == 1 && point->Difficulties == 4 && point->Delay == 0.f);
            RUNNER_CHECK(script.GetLinks(post.GetKey()).empty() && script.GetLinks(post.Source).size() == 1);
            const auto links = script.GetLinks(post.Area);
            RUNNER_CHECK(links.size() == (&post == posts.data() ? 3 : 2));
            RUNNER_CHECK(links.front() == post.Output && links.back() == post.GetKey());
        }
        RUNNER_CHECK(script.GetLinks(posts.front().Area)[1] == Earlier);
        const auto committed = header.Records;
        RUNNER_CHECK(!EncounterPlan::Install(script, posts));
        RUNNER_CHECK(header.Records == committed && header.Spawns == 2 * posts.size());
    }

    /// Each optional post has a stable key and a distinct approach. Original mission edges survive.
    void Campaign()
    {
        WithFile([](bjit::guest::Machine& machine, File& file)
        {
            std::set<ScriptKey> keys;
            for (const auto& arrival : Museum::Wave)
                keys.insert(arrival.ID);
            constexpr unsigned Units[] = { 1, 5, 0, 5, 7, 7, 7, 3, 7 };
            constexpr unsigned Expected[] = { 2, 2, 0, 5, 4, 5, 7, 4, 9 };
            static_assert(std::size(Units) == EncounterPlan::LevelCount && std::size(Units) == std::size(Expected));
            for (unsigned level = 0; level < std::size(Units); ++level)
            {
                unsigned additions = 0;
                for (unsigned unit = 1; unit <= Units[level]; ++unit)
                {
                    const auto posts = EncounterPlan::GetPosts(level, unit);
                    RUNNER_CHECK(posts.size() <= EncounterPlan::Limit);
                    for (const auto& post : posts)
                    {
                        ++additions;
                        RUNNER_CHECK(post.Level == level && post.Unit == unit && post.Number);
                        RUNNER_CHECK(keys.insert(post.GetKey()).second && keys.insert(post.GetOrder()).second);
                        RUNNER_CHECK(EncounterPlan::Find(post.GetKey()) == &post && !EncounterPlan::Find(post.GetOrder()));
                        RUNNER_CHECK(post.Radius >= 3.f && post.Radius <= 5.f && post.Placement[3] >= 0.f && post.Placement[3] < 360.f);
                        for (const auto& other : posts)
                        {
                            if (&other == &post)
                                continue;
                            RUNNER_CHECK(other.Area != post.Area);
                            RUNNER_CHECK(std::hypot(post.Placement[0] - other.Placement[0], post.Placement[2] - other.Placement[2]) > 20.f);
                        }
                    }
                    if (!posts.empty())
                        Exercise(machine, file, posts);
                }
                RUNNER_CHECK(additions == Expected[level]);
            }
            RUNNER_CHECK(EncounterPlan::GetPosts(0, 0).empty() && EncounterPlan::GetPosts(255, -1).empty());
            RUNNER_CHECK(!EncounterPlan::Find(Museum::Window));
        });
    }

    /// The original three attackers, an earlier mod and the four new arrivals share a single timer.
    void Breach()
    {
        WithFile([](bjit::guest::Machine& machine, File& file)
        {
            constexpr ScriptKey Hold = { 33, 44 };
            StageScript header = {};
            header.OtherCounts[StageScript::OrderList] = 1;
            header.Spawns = 4;
            header.Counts[StageScript::TimerList] = 1;
            file.Add(header, Hold, HoldRecord::Kind, file.Order);
            file.Add(header, Museum::Window, SpawnRecord::FirstEnemy, file.Sources[3]);
            file.Timer.Links = GPointer<ScriptKey>::Of(file.Links.data()).GetAddress();
            file.Timer.LinkCount = 3;
            file.Timer.Delay = 2.f;
            file.Add(header, Museum::Breach, TimerRecord::Kind, file.Timer);
            for (unsigned i = 0; i < 3; ++i)
            {
                file.Links[i] = { Museum::Wave[i].Entrance, Museum::District };
                auto& point = file.Sources[i];
                point.Order = Hold;
                point.Links = file.Timer.Links;
                point.LinkCount = 3;
                point.Count = 1;
                point.Difficulties = 7;
                file.Add(header, file.Links[i], SpawnRecord::FirstEnemy, point);
            }
            UnitScript script(machine, header);
            Extend(script, Museum::Breach);
            file.Sources[2].Enabled = 1;
            RUNNER_CHECK(!Museum::Install(script) && header.Spawns == 4 && script.GetLinks(Museum::Breach).size() == 4);
            file.Sources[2].Enabled = 0;
            RUNNER_CHECK(Museum::Install(script).has_value());
            const auto links = script.GetLinks(Museum::Breach);
            RUNNER_CHECK(links.size() == 8 && links[3] == Earlier && script.GetTimer(Museum::Breach)->Delay == file.Timer.Delay);
            for (std::size_t i = 0; i < Museum::Wave.size(); ++i)
            {
                const auto& entry = Museum::Wave[i];
                const auto* point = script.GetSpawn(entry.ID);
                RUNNER_CHECK(links[4 + i] == entry.ID && point && point->Order == Hold && !point->LinkCount && point->Delay == entry.Delay);
            }
            RUNNER_CHECK(!Museum::Install(script) && header.Spawns == 8);
        });
    }

    const Suite Posts(BRUNNER_TEST_NAME, "posts", Campaign);     ///< Entire campaign and conflicting edits.
    const Suite MuseumWave(BRUNNER_TEST_NAME, "breach", Breach); ///< Shared timer, distinct entrances and no duplicate outputs.
}
