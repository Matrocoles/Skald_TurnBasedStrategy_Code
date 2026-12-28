#include "FourArmies.h"
#include "ChampionRules.h"
#include "FighterPawn.h"
#include "Engine/Texture2D.h"
#include "Misc/CommandLine.h"
#include "PlaytestPolicy.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

namespace SkaldArmies
{
struct FArmy
{
    ESkaldFaction Side;
    const TCHAR* Prefix;
    const TCHAR* Title;
};
static const FArmy Armies[] = {
    {ESkaldFaction::Human, TEXT("KIN"), TEXT("The Kingsworn")},
    {ESkaldFaction::Orc, TEXT("IRN"), TEXT("Ironfist Clans")},
    {ESkaldFaction::Dwarf, TEXT("RUN"), TEXT("Runebound Holds")},
    {ESkaldFaction::Elf, TEXT("OME"), TEXT("Omenwood Covenant")}
};

struct FPrinted
{
    const char* Id;
    const char* Title;
    int Cost, HP, Armour, Move, Power, Dice, Reach, Wound, Critical;
    bool Ranged;
    const char* Mesh;
};
static constexpr FPrinted Catalog[] = {
#include "FourArmiesData.inl"
};
static_assert(UE_ARRAY_COUNT(Catalog) == 44, "Incomplete tabletop roster");

bool Enabled()
{
    static const bool Active = !FParse::Param(FCommandLine::Get(),TEXT("SkaldLegacy")) &&
        (SkaldPlaytest::FullTabletop() || FParse::Param(FCommandLine::Get(), TEXT("SkaldFourArmies")));
    return Active;
}

static const FArmy* FindSide(ESkaldFaction Side)
{
    for (const auto& Army : Armies)
        if (Army.Side == Side) return &Army;
    return nullptr;
}

bool Allows(ESkaldFaction Side) { return !Enabled() || FindSide(Side) != nullptr; }

FString Label(ESkaldFaction Side, const FString& Legacy)
{
    if (Enabled())
        if (const auto* Army = FindSide(Side)) return Army->Title;
    return Legacy;
}

int64 Parse(const UEnum* Enum, const FString& Option)
{
    if (!Enabled()) return Enum->GetValueByNameString(Option);
    for (const auto& Army : Armies)
        if (Option == Army.Title) return int64(Army.Side);
    return INDEX_NONE;
}

static const FPrinted* Lookup(FName Id)
{
    static const TMap<FName, const FPrinted*> Index = [] {
        TMap<FName, const FPrinted*> Result;
        for (const auto& Row : Catalog) Result.Add(FName(UTF8_TO_TCHAR(Row.Id)), &Row);
        return Result;
    }();
    return Index.FindRef(Id);
}

FText Name(FName Id)
{
    if (const auto* Row = Lookup(Id)) return FText::FromString(UTF8_TO_TCHAR(Row->Title));
    return FText::FromName(Id);
}

FString MeshPath(FName Id)
{
    const auto* Row = Lookup(Id);
    if (!Row) return FString();
    static const bool UseReviewedAssets = (SkaldPlaytest::FullTabletop() || FParse::Param(FCommandLine::Get(), TEXT("SkaldFourArmiesOptimized")));
    const FString Original = UTF8_TO_TCHAR(Row->Mesh);
    if (!UseReviewedAssets) return Original;
    const FString Candidate = Original.Replace(TEXT("/Tabletop/"), TEXT("/Tabletop/Optimized/"));
    return FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Candidate)) ? Candidate : Original;
}

TArray<FFighterDefinition> Build(ESkaldFaction Side)
{
    TArray<FFighterDefinition> Result;
    const auto* Army = FindSide(Side);
    if (!Army) return Result;
    Result.Reserve(11);
    for (const auto& Row : Catalog)
    {
        const FString Key(UTF8_TO_TCHAR(Row.Id));
        if (!Key.StartsWith(Army->Prefix)) continue;
        auto& Def = Result.AddDefaulted_GetRef();
        Def.Id = FName(*Key);
        Def.MeshClass = AFighterPawn::StaticClass();
        Def.Faction = Side;
        Def.Stats.ArmyCost = Row.Cost;
        Def.Stats.Health = Row.HP;
        Def.Stats.Defence = Row.Armour;
        Def.Stats.Movement = Row.Move;
        Def.Stats.Strength = Row.Power;
        Def.Stats.AttackDice = Row.Dice;
        Def.Stats.AttackRange = Row.Reach;
        Def.Stats.AttackDamage = Row.Wound;
        Def.Stats.CriticalBonusDamage = Row.Critical - Row.Wound;
        Def.AttackType = Row.Ranged ? EFighterAttackType::Ranged : EFighterAttackType::Melee;
        if (!SkaldChampions::Enabled())
        {
            Def.PassiveAbility = GetFactionPassive(Side);
            Def.ActiveAbility = GetFactionActiveAbility(Side, Row.Cost);
        }
        const FString Portrait = TEXT("T_") + Key.Replace(TEXT("-"), TEXT("_"));
        Def.Portrait = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(
            FString::Printf(TEXT("/Game/Skald/Fighters/Portraits/%s.%s"), *Portrait, *Portrait)));
    }
    return Result;
}
}
