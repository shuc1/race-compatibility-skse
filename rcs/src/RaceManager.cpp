#include "RaceManager.h"

namespace rcs::manager
{
    namespace
    {
        std::uintptr_t scriptVtable{};
    }

    void Initialize() noexcept
    {
        scriptVtable = RE::BSScript::Internal::ScriptFunction::VTABLE[0].address();
    }

    void EmplaceRaceProxy(const RE::TESRace* race, const RE::TESRace* proxy, std::size_t offset) noexcept
    {
        raceIndices.emplace(race, manager::races.size());
        races.emplace_back(race, proxy, offset);
    }

    void EmplaceConditionProxies(const RE::TESRace* race, std::vector<const RE::TESRace*>&& proxies) noexcept
    {
        if (race && !proxies.empty()) {
            conditionProxies.try_emplace(race, std::move(proxies));
        }
    }

    void EmplaceArmorOverrides(const RE::TESRace* race, std::vector<ArmorOverride>&& overrides) noexcept
    {
        if (race && !overrides.empty()) {
            armorOverrides.try_emplace(race, std::move(overrides));
        }
    }

    void AddAlternateForm(const RE::TESRace* race)
    {
        if (!race || IsAlternateForm(race)) {
            return;
        }
        alternateForms.emplace_back(race);
    }

    auto GetIsRaceByProxy(const RE::TESRace* source_race, const RE::TESRace* target_race) noexcept
        -> bool
    {
        if (source_race == target_race) {
            return true;
        }
        if (!source_race || !target_race) {
            return false;
        }
        if (GetRaceProxy(source_race) == target_race) {
            return true;
        }
        const auto it = conditionProxies.find(source_race);
        return it != conditionProxies.end() && std::ranges::contains(it->second, target_race);
    }

    auto ResolveArmorParentRace(const RE::TESObjectARMA* armor_addon, const RE::TESRace* race) noexcept
        -> const RE::TESRace*
    {
        if (const auto it = armorOverrides.find(race);
            it != armorOverrides.end()) {
            auto& slots = armor_addon->bipedModelData.bipedObjectSlots;
            for (const auto& [proxy, slotMask] : it->second) {
                if (slots.any(slotMask)) {
                    return proxy;
                }
            }
        }
        return race->armorParentRace;
    }

    auto IsAlternateForm(const RE::TESRace* race) noexcept
        -> bool
    {
        return race && std::ranges::contains(alternateForms, race);
    }

    auto IsGetRaceExcluded(const RE::BSScript::StackFrame* frame, const RE::TESRace* current) noexcept
        -> bool
    {
        // non-null GetRace caller frame should be a ScriptFunction.
        // owningObjectType should be non-null.
        // check anyway

        if (!frame->owningObjectType || !frame->owningFunction) {
            return false;
        }
        const auto script = getRaceExclusions.find(frame->owningObjectType->name);
        if (script == getRaceExclusions.end()) {
            return false;
        }

        using ScriptFunction = RE::BSScript::Internal::ScriptFunction;
        const auto*    binding = frame->owningFunction.get();
        std::uintptr_t vtable;
        std::memcpy(&vtable, reinterpret_cast<const std::byte*>(binding), sizeof(vtable));
        if (vtable != scriptVtable) {
            return false;
        }
        const auto* function = static_cast<const ScriptFunction*>(binding);
        const auto  it = script->second.find(FunctionKeyView{ function->name, function->stateName });
        if (it == script->second.end()) {
            return false;
        }
        if (it->second.empty()) {
            return true;
        }
        const auto offset = races[raceIndices.find(current)->second].offset;
        return !std::ranges::contains(it->second, offset);
    }

    auto GetRaceProxy(const RE::TESRace* race) noexcept
        -> const RE::TESRace*
    {
        if (const auto it = raceIndices.find(race);
            it != raceIndices.end()) {
            return races[it->second].proxy;
        }
        return nullptr;
    }

    auto ResolveTargetRace(const RE::TESRace* origin, const RE::TESRace* target) noexcept
        -> const RE::TESRace*
    {
        if (!origin || !target || target == origin) {
            return target;
        }
        const auto it = raceIndices.find(origin);
        if (it == raceIndices.end()) {
            // not recorded
            return target;
        }
        const auto& originRecord = races[it->second];
        for (std::size_t i = originRecord.offset; i < races.size() && races[i].offset == originRecord.offset; i++) {
            // proxy in same group shouldn't replicate
            if (races[i].proxy == target) {
                return races[i].race;
            }
        }
        return target;
    }

    auto GetOriginRace(const RE::FormID actor_id) noexcept
        -> const RE::TESRace*
    {
        const auto it = originRaces.find(actor_id);
        return it != originRaces.end() ? it->second : nullptr;
    }

    void UpdateOriginRace(RE::FormID actor_id, const RE::TESRace* previous, const RE::TESRace* current, bool had_origin)
    {
        if (!IsAlternateForm(current)) {
            if (had_origin) {
                originRaces.erase(actor_id);
            }
            return;
        }
        if (had_origin || IsAlternateForm(previous)) {
            return;
        }
        // only proxied race needs this
        if (GetRaceProxy(previous)) {
            originRaces.try_emplace(actor_id, previous);
        }
    }

    void LogSummary()
    {
        logs::info("{:*^30}"sv, "SUMMARY"sv);
        logs::info("Race proxies recorded: {}"sv, std::ranges::count_if(races, [](const auto& race) { return race.proxy != nullptr; }));
        logs::info("Race extra condition proxies recorded: {}"sv, conditionProxies.size());
        logs::info("ArmorRace overrides recorded: {}"sv, armorOverrides.size());
        logs::info("Alternate forms recorded: {}"sv, alternateForms.size());
        logs::info("GetRace related scripts recorded: {}"sv, getRaceExclusions.size());
    }

    namespace headpart
    {
        namespace
        {
            template <typename... Args>
            void AddRaceTo(RE::TESRace* race, Args... args)
            {
                if (race) {
                    ((args->HasForm(race) ? void() : args->AddForm(race)), ...);
                }
            }
        }

        HeadPartFormIdListAdder::HeadPartFormIdListAdder()
        {
#define X(LIST) LIST = RE::TESForm::LookupByEditorID<RE::BGSListForm>("HeadParts" #LIST##sv);
            HEAD_PART_LISTS
#undef X
        }

        auto HeadPartFormIdListAdder::IsInitialized() const -> bool
        {
#define X(LIST) LIST&&
            return HEAD_PART_LISTS true;
#undef X
        }

        void HeadPartFormIdListAdder::AddRace(RE::TESRace* race, std::uint32_t typeMask) const
        {
            for (auto mask = typeMask; mask; mask &= mask - 1) {
                switch (static_cast<headpart::Type>(std::countr_zero(mask))) {
#define X(TYPE)                   \
    case Type::TYPE:              \
        Add##TYPE(race);          \
        break;                    \
    case Type::TYPE##Vampire:     \
        Add##TYPE##Vampire(race); \
        break;
                    HEAD_PART_TYPES
#undef X
                }
            }
        }

// race lists
// non-beast
#define NON_BEAST_RACES AllRacesMinusBeastVampires, AllRacesMinusBeast
#define NON_BEAST_VAMPIRE_RACES AllRacesMinusBeast

// elf
#define ELF_RACES NON_BEAST_RACES, Elves, ElvesandVampires
#define ELF_VAMPIRE_RACES NON_BEAST_VAMPIRE_RACES, HumanoidVampire, ElvesandVampires

// human
#define HUMAN_RACES NON_BEAST_RACES, Human, HumansandVampires, HumansOrcsandVampires
#define HUMAN_VAMPIRE_RACES NON_BEAST_VAMPIRE_RACES, HumanVampires, HumanoidVampire, HumansandVampires, HumansOrcsandVampires

#define ADD_HEAD_PART_FUNCTION(TYPE, RACE, ...)                      \
    void HeadPartFormIdListAdder::Add##TYPE(RE::TESRace* RACE) const \
    {                                                                \
        AddRaceTo(RACE, __VA_ARGS__);                                \
    }

        ADD_HEAD_PART_FUNCTION(Argonian, race, Argonian, ArgonianandVampire)
        ADD_HEAD_PART_FUNCTION(ArgonianVampire, vampire_race, ArgonianVampire, ArgonianandVampire)
        ADD_HEAD_PART_FUNCTION(Elf, race, ELF_RACES)
        ADD_HEAD_PART_FUNCTION(ElfVampire, vampire_race, ELF_VAMPIRE_RACES)

#define ADD_ELF_FUNCTION(ELF)                                          \
    ADD_HEAD_PART_FUNCTION(ELF, race, ELF_RACES, ELF, ELF##andVampire) \
    ADD_HEAD_PART_FUNCTION(ELF##Vampire, vampire_race, ELF_VAMPIRE_RACES, ELF##andVampire)
        ADD_ELF_FUNCTION(DarkElf)
        ADD_ELF_FUNCTION(HighElf)
        ADD_ELF_FUNCTION(WoodElf)
#undef ADD_ELF_FUNCTION

        ADD_HEAD_PART_FUNCTION(Human, race, HUMAN_RACES)
        ADD_HEAD_PART_FUNCTION(HumanVampire, vampire_race, HUMAN_VAMPIRE_RACES)

#define ADD_HUMAN_FUNCTION(HUMAN)                                              \
    ADD_HEAD_PART_FUNCTION(HUMAN, race, HUMAN_RACES, HUMAN, HUMAN##andVampire) \
    ADD_HEAD_PART_FUNCTION(HUMAN##Vampire, vampire_race, HUMAN_VAMPIRE_RACES, HUMAN##andVampire)
        ADD_HUMAN_FUNCTION(Breton)
        ADD_HUMAN_FUNCTION(Imperial)
        ADD_HUMAN_FUNCTION(Nord)
        ADD_HUMAN_FUNCTION(Redguard)
#undef ADD_HUMAN_FUNCTION

        ADD_HEAD_PART_FUNCTION(Khajiit, race, Khajiit, KhajiitandVampire)
        ADD_HEAD_PART_FUNCTION(KhajiitVampire, vampire_race, KhajiitVampire, KhajiitandVampire)
        ADD_HEAD_PART_FUNCTION(Orc, race, NON_BEAST_RACES, Orc, OrcandVampire, HumansOrcsandVampires)
        ADD_HEAD_PART_FUNCTION(OrcVampire, vampire_race, NON_BEAST_VAMPIRE_RACES, HumanoidVampire, OrcandVampire, HumansOrcsandVampires)
#undef ADD_HEAD_PART_FUNCTION
    }  // namespace headpart
}  // namespace rcs::manager
