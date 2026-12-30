#include <gameplay/encounters/Museum.hpp>
#include <runner/tests/Suite.hpp>

#include <algorithm>
#include <limits>

namespace
{
    using gameplay::encounters::Museum;
    using runner::tests::Suite;

    /// Original attackers keep their equipment and script links. Additional soldiers have distinct orders in time.
    void Attack()
    {
        RUNNER_CHECK(Museum::Wave.size() == 4);
        constexpr std::array<unsigned, 4> Bodies = { 42, 38, 40, 40 };
        constexpr std::array<unsigned, 4> Classes = { 6, 2, 4, 4 };
        for (std::size_t i = 0; i < Museum::Wave.size(); ++i)
        {
            RUNNER_CHECK(Museum::Wave[i].GetCharacterType() == Bodies[i]);
            RUNNER_CHECK(Museum::Wave[i].GetClass() == Classes[i]);
        }
        unsigned elite = 0;
        unsigned shock = 0;
        unsigned riot = 0;
        float last = 0.f;
        for (const auto& entry : Museum::Wave)
        {
            RUNNER_CHECK(entry.Delay > last);
            last = entry.Delay;
            RUNNER_CHECK(std::ranges::count(Museum::Wave, entry.ID, &Museum::Arrival::ID) == 1);
            RUNNER_CHECK(!Museum::Armament({ entry.Entrance, Museum::District }));
            RUNNER_CHECK(Museum::Armament(entry.ID) == entry.Weapon);
            elite += entry.Kind == 9 && entry.Weapon == Museum::Revolver;
            shock += entry.Kind == 5 && entry.Weapon == Museum::Shotgun;
            riot += entry.Kind == 7 && entry.Weapon == Museum::MachinePistol;
        }
        RUNNER_CHECK(elite == 1 && shock == 1 && riot == 2);
        RUNNER_CHECK(!Museum::Armament(Museum::Breach));
    }

    /// Only the rifle in the sealed room should leave through the window.
    void Window()
    {
        RUNNER_CHECK(Museum::Armament(Museum::Window) == Museum::Rifle);
        RUNNER_CHECK(!Museum::Armament({ Museum::Window[0], Museum::District + 1 }));
        constexpr std::array<float, 4> fall = { -20.95f, 2.05f, 31.75f };
        RUNNER_CHECK(Museum::AtWindow(Museum::Rifle, fall));
        RUNNER_CHECK(!Museum::AtWindow(Museum::Shotgun, fall));
        RUNNER_CHECK(!Museum::AtWindow(Museum::Rifle, { -20.95f, -3.58f, 31.75f }));
        RUNNER_CHECK(!Museum::AtWindow(Museum::Rifle, { -19.71f, -3.46f, 34.15f }));
        RUNNER_CHECK(!Museum::AtWindow(Museum::Rifle, { -20.95f, std::numeric_limits<float>::quiet_NaN(), 31.75f }));
    }

    const Suite Wave(BRUNNER_TEST_NAME, "attack", Attack); ///< Additions to the existing wave.
    const Suite Drop(BRUNNER_TEST_NAME, "window", Window); ///< Window-specific equipment and loot.
}
