#include <gameplay/encounters/Soldiers.hpp>

#include <foundry/black/ResourceKey.hpp>

#include <algorithm>
#include <span>

namespace gameplay::encounters
{
    bool Soldiers::Install(const black::CharacterModels& source, black::CharacterModels& unit)
    {
        using black::CharacterModels;
        using black::ModelEntry;
        using foundry::GPointer;
        // The unit's regular and the level's squad keep their own animation tracks.
        // The fortress has both kinds of shields, their damaged pieces and the shotgunner.
        constexpr std::array Dictionaries = { &CharacterModels::Models, &CharacterModels::Types, &CharacterModels::Animations,
                                              &CharacterModels::Clips, &CharacterModels::Skeletons };
        constexpr auto Commando = *black::ResourceKey::Encode("COM");
        constexpr auto Basic = *black::ResourceKey::Encode("BC1_AAP");
        constexpr auto Shared = *black::ResourceKey::Encode("BA1_GEN");
        if (!source.Has(38) || !source.Has(40) || !source.Has(42))
            return false;
        std::array<std::uint32_t, Dictionaries.size()> counts = {};
        for (std::size_t i = 0; i < Dictionaries.size(); ++i)
        {
            const auto base = unit.*Dictionaries[i];
            const auto extra = source.*Dictionaries[i];
            auto& entries = Catalogs[i].Entries;
            if (!base || !extra || (base->Count && !base->Entries) || !extra->Entries ||
                base->Count > entries.size() || extra->Count > entries.size())
                return false;
            auto& count = counts[i];
            count = base->Count;
            if (count && base->Entries.Get() != entries.data())
                std::copy_n(base->Entries.Get(), count, entries.begin());
            for (const auto& entry : std::span(extra->Entries.Get(), extra->Count))
            {
                const auto key = entry.ID();
                if (key == Commando || key == Basic || key == Shared || std::ranges::contains(std::span(entries.data(), count), key, &ModelEntry::ID))
                    continue;
                if (count >= entries.size())
                    return false;
                entries[count++] = entry;
            }
        }
        for (std::size_t i = 0; i < Dictionaries.size(); ++i)
        {
            auto& dictionary = *(unit.*Dictionaries[i]);
            dictionary.Entries = GPointer<ModelEntry>::Of(Catalogs[i].Entries.data());
            dictionary.Count = counts[i];
        }
        return true;
    }
}
