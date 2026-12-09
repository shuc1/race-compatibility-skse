#pragma once

#define VANILLA_RACES \
    X(Argonian)       \
    X(DarkElf)        \
    X(HighElf)        \
    X(WoodElf)        \
    X(Breton)         \
    X(Imperial)       \
    X(Nord)           \
    X(Redguard)       \
    X(Khajiit)        \
    X(Orc)

#define HEAD_PART_TYPES \
    VANILLA_RACES       \
    X(Elf)              \
    X(Human)

#define HEAD_PART_LISTS           \
    /* normal races */            \
    X(Argonian)                   \
    X(Elves)                      \
    X(DarkElf)                    \
    X(HighElf)                    \
    X(WoodElf)                    \
    X(Human)                      \
    X(Breton)                     \
    X(Imperial)                   \
    X(Nord)                       \
    X(Redguard)                   \
    X(Khajiit)                    \
    X(Orc)                        \
    X(AllRacesMinusBeastVampires) \
    /* vampire races */           \
    X(ArgonianVampire)            \
    X(HumanoidVampire)            \
    X(HumanVampires)              \
    X(KhajiitVampire)             \
    /* both normal & vampire */   \
    X(ArgonianandVampire)         \
    X(ElvesandVampires)           \
    X(DarkElfandVampire)          \
    X(HighElfandVampire)          \
    X(WoodElfandVampire)          \
    X(HumansandVampires)          \
    X(BretonandVampire)           \
    X(ImperialandVampire)         \
    X(NordandVampire)             \
    X(RedguardandVampire)         \
    X(KhajiitandVampire)          \
    X(OrcandVampire)              \
    X(AllRacesMinusBeast)         \
    X(HumansOrcsandVampires)

namespace rcs::manager
{
    // vampire lord/werewolf transform
    inline std::unordered_map<RE::FormID, const RE::TESRace*> originRaces{};
    inline std::vector<const RE::TESRace*>                    alternateForms{};

    // armor addon
    struct ArmorOverride
    {
        const RE::TESRace*                      proxy;
        RE::BGSBipedObjectForm::BipedObjectSlot slotMask;
    };
    inline std::unordered_map<const RE::TESRace*, std::vector<ArmorOverride>> armorOverrides{};

    // conditions
    inline std::unordered_map<const RE::TESRace*, std::vector<const RE::TESRace*>> conditionProxies{};

    // papyrus and conditions
    struct RaceRecord
    {
        const RE::TESRace* race;
        const RE::TESRace* proxy;
        const std::size_t  offset;  // group number & group start
    };
    inline std::unordered_map<const RE::TESRace*, std::size_t> raceIndices{};  // race -> record index
    inline std::vector<RaceRecord>                             races{};

    // papyrus - get race proxy exclusion
    using FunctionKey = std::pair<RE::BSFixedString, RE::BSFixedString>;  // [name, state]
    using FunctionKeyView = std::pair<const RE::BSFixedString&, const RE::BSFixedString&>;
    struct FunctionKeyHash
    {
        using is_transparent = void;

        [[nodiscard]] static constexpr auto Mix(std::uint32_t x) noexcept -> std::uint32_t
        {
            x ^= x >> 16;
            x *= 0x21f0aaadu;
            x ^= x >> 15;
            x *= 0x735a2d97u;
            x ^= x >> 15;
            return x;
        }

        [[nodiscard]] auto operator()(FunctionKeyView key) const noexcept -> std::uint32_t
        {
            const auto& [name, state] = key;
            const auto nameHash = RE::BSCRC32<RE::BSFixedString>{}(name);
            const auto stateHash = state.empty() ? 0u : RE::BSCRC32<RE::BSFixedString>{}(state);
            return Mix(Mix(0x9e3779b9u + nameHash) + 0x9e3779b9u + stateHash);
        }
    };
    using FunctionExclusions = std::unordered_map<FunctionKey, std::vector<std::size_t>, FunctionKeyHash, std::equal_to<>>;  // sorted and unique group offsets
    inline std::unordered_map<RE::BSFixedString, FunctionExclusions, RE::BSCRC32<RE::BSFixedString>> getRaceExclusions{};

    void Initialize() noexcept;
    // emplace
    void EmplaceRaceProxy(const RE::TESRace* race, const RE::TESRace* proxy, std::size_t offset) noexcept;
    void EmplaceConditionProxies(const RE::TESRace* race, std::vector<const RE::TESRace*>&& proxies) noexcept;
    void EmplaceArmorOverrides(const RE::TESRace* race, std::vector<ArmorOverride>&& overrides) noexcept;
    void AddAlternateForm(const RE::TESRace* race);
    // judge
    [[nodiscard]] auto GetIsRaceByProxy(const RE::TESRace* source_race, const RE::TESRace* target_race) noexcept -> bool;
    [[nodiscard]] auto ResolveArmorParentRace(const RE::TESObjectARMA* armor_addon, const RE::TESRace* race) noexcept -> const RE::TESRace*;
    [[nodiscard]] auto IsAlternateForm(const RE::TESRace* race) noexcept -> bool;
    // get/set race
    [[nodiscard]] auto IsGetRaceExcluded(const RE::BSScript::StackFrame* frame, const RE::TESRace* current) noexcept -> bool;
    [[nodiscard]] auto GetRaceProxy(const RE::TESRace* race) noexcept -> const RE::TESRace*;
    [[nodiscard]] auto ResolveTargetRace(const RE::TESRace* origin, const RE::TESRace* target) noexcept -> const RE::TESRace*;
    [[nodiscard]] auto GetOriginRace(const RE::FormID actor_id) noexcept -> const RE::TESRace*;
    // after successful switch; had_origin is from the pre-switch lookup
    void UpdateOriginRace(RE::FormID actor_id, const RE::TESRace* previous, const RE::TESRace* current, bool had_origin);
    // summary
    void LogSummary();

    namespace headpart
    {
        enum class Type : std::uint32_t
        {
#define X(TYPE) TYPE,
            HEAD_PART_TYPES
#undef X
#define X(TYPE) TYPE##Vampire,
                HEAD_PART_TYPES
#undef X
        };

        class HeadPartFormIdListAdder
        {
        public:
            HeadPartFormIdListAdder();
            [[nodiscard]] bool IsInitialized() const;
            void               AddRace(RE::TESRace* race, std::uint32_t typeMask) const;

        private:
#define X(LIST) RE::BGSListForm*(LIST){ nullptr };
            HEAD_PART_LISTS
#undef X

#define X(TYPE)                              \
    void Add##TYPE(RE::TESRace* race) const; \
    void Add##TYPE##Vampire(RE::TESRace* vampire_race) const;
            HEAD_PART_TYPES
#undef X
        };
    }  // namespace headpart
}  // namespace rcs::manager
