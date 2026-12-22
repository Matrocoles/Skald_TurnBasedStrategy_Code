#pragma once
#include "CoreMinimal.h"

// The Fates of Skald, Volume II 4.1. Names and effects follow printed order.
namespace SkaldFate {
constexpr int32 AtlasColumns = 5;
constexpr int32 AtlasRows = 6;
constexpr int32 AtlasCellPixels = 229;
constexpr int32 AtlasWidth = AtlasColumns * AtlasCellPixels;
constexpr int32 AtlasHeight = AtlasRows * AtlasCellPixels;

inline FBox2f ArtworkUV(int32 Id) {
    // Two source pixels on each edge exclude the printed grid divider and
    // prevent filtering from sampling a neighbouring card.
    const int32 Column = (Id - 1) % AtlasColumns;
    const int32 Row = (Id - 1) / AtlasColumns;
    const FVector2f Min(float(Column * AtlasCellPixels + 2) / AtlasWidth,
                        float(Row * AtlasCellPixels + 2) / AtlasHeight);
    const FVector2f Max(float((Column + 1) * AtlasCellPixels - 2) / AtlasWidth,
                        float((Row + 1) * AtlasCellPixels - 2) / AtlasHeight);
    return FBox2f(Min, Max);
}

struct Face { const TCHAR* Name; const TCHAR* Category; const TCHAR* Rule; bool Reference; };
inline const Face& Lookup(int Id) {
    static const Face Cards[] = {
        {TEXT(""), TEXT(""), TEXT(""), false},
        {TEXT("The Long Winter"), TEXT("Environment"), TEXT("All fighters suffer -1 MOV in tabletop battles, minimum modified MOV 1 in (Volume I Sec. 10.9)."), false},
        {TEXT("The White Mist"), TEXT("Environment"), TEXT("Personal ranged and spell Attack maximum distances are capped at 6 in, subject to printed minimum and maximum ranges (Volume I Sec. 10.9)."), false},
        {TEXT("The Great Tempest"), TEXT("Environment"), TEXT("Add one troop-point loss to each great-ocean attrition result, even a normal zero-loss result; cap at the army's remaining strength. Ordinary sea routes are unaffected."), false},
        {TEXT("The Great Harvest"), TEXT("Environment"), TEXT("Each player receives +2 reinforcement points this round."), false},
        {TEXT("The Great Famine"), TEXT("Environment"), TEXT("Reduce each player's ordinary base reinforcement allotment by 2, minimum zero; realm and artifact bonuses are unchanged."), false},
        {TEXT("The Endless Rain"), TEXT("Environment"), TEXT("Reduce personal bow and crossbow maximum Attack ranges by 3 in; minimum ranges remain unchanged (Volume I Sec. 10.9)."), true},
        {TEXT("Seeds of Rebellion"), TEXT("Politics"), TEXT("Apply an additional -1 to every revolt check."), false},
        {TEXT("An Age of Loyalty"), TEXT("Politics"), TEXT("Apply an additional +1 to every revolt check."), false},
        {TEXT("The People's Defiance"), TEXT("Politics"), TEXT("Each newly formed revolutionary army has one additional troop point above its normal rounded-up half-strength calculation, without deducting that point from the territory owner."), false},
        {TEXT("Royal Amnesty"), TEXT("Politics"), TEXT("Once in their Revolt Phase, each player may reroll one D6 that resulted in revolt after modifiers, before forming the revolutionary army. Apply the same modifiers and accept the replacement result."), false},
        {TEXT("The Mercenary Guilds"), TEXT("Politics"), TEXT("At revelation, record which player controls strictly fewer territories (including capitals; exclude neutral territories). That player receives +2 reinforcement points this round if they control a capital at their Reinforcement Phase. A tie grants neither player points; later ownership changes do not change the recorded beneficiary."), false},
        {TEXT("The Uprising"), TEXT("Politics"), TEXT("At the start of each player's Revolt Phase, randomly select one owned non-capital territory without a pending revolt marker (uniformly using cards or numbered tokens). Add a temporary revolt marker and resolve one ordinary revolt check for it alongside the scheduled checks. If none is eligible, skip. The extra check occurs even if the territory previously cleared a revolt; remove its marker after resolution. Normal modifiers and outcomes apply."), false},
        {TEXT("Age of Invention"), TEXT("Military"), TEXT("Each player gains one additional Engineering-only End-of-Turn Action, subject to the one-use-per-capital limit."), false},
        {TEXT("Forced March"), TEXT("Military"), TEXT("Each player gains one additional Fortification-only End-of-Turn Action, with ordinary movement and once-per-point/token restrictions."), false},
        {TEXT("The Call to Arms"), TEXT("Military"), TEXT("Each player receives +3 reinforcement points this round."), false},
        {TEXT("The Field Physicians"), TEXT("Military"), TEXT("After each completed battle, each attacking warband may reroll one eligible surviving fighter's recovery D10, before applying its recovery. Accept the replacement even if lower. No recovery between siege phases."), false},
        {TEXT("The Warrior's Resolve"), TEXT("Military"), TEXT("Each fighting side may reroll one failed ordinary Disengage die per battle, before concluding the action; accept the replacement. Other checks still must pass (Volume I Sec. 10.9)."), true},
        {TEXT("An Age of Steel"), TEXT("Military"), TEXT("Each player may construct one normal set of three scaling ladders at one eligible owned capital as an additional Engineering action. The chosen capital must not already have used Engineering that turn; construction consumes that capital's normal once-per-turn Engineering allowance but not one of the three normal End-of-Turn Actions."), false},
        {TEXT("Blood Moon"), TEXT("Supernatural"), TEXT("After a fighting side suffers its first fighter death in a battle, its controller may unlock one surviving participating friendly fighter's unique ability (Volume I Sec. 10.9)."), true},
        {TEXT("Ancestral Awakening"), TEXT("Supernatural"), TEXT("Each fighting side may unlock one chosen deployed fighter's unique ability before deployment, after rosters are fixed (Volume I Sec. 10.9)."), true},
        {TEXT("The Curse of Kings"), TEXT("Supernatural"), TEXT("All artifact combat bonuses and abilities are inactive (including Dominion, additional damage, rerolls, movement exceptions and self-healing); carrying, dropping, capture, transfer, discovery and cash-in rules are unchanged (Volume I Sec. Sec. 10.9, 14)."), false},
        {TEXT("Age of Discovery"), TEXT("Supernatural"), TEXT("Eligible Artifact Search succeeds on D4 results 3–4 instead of only 4. Rarity, unique pool, search limits, ownership and discovery-turn movement rules remain unchanged."), false},
        {TEXT("The Arcane Eclipse"), TEXT("Supernatural"), TEXT("Personal spell Attacks against fighters suffer -1 POW, minimum modified POW 1 (Volume I Sec. 10.9)."), true},
        {TEXT("Whispers of the Fallen"), TEXT("Supernatural"), TEXT("Each fighting side may reroll one of its own battle-round priority dice per battle; accept the replacement (Volume I Sec. 10.9)."), true},
        {TEXT("Fortune Favours the Bold"), TEXT("Fortune"), TEXT("Each player may reroll one ordinary random battlefield-selection D6 they personally roll during the campaign round, including when controlling neutral defenders or rolling for their own non-capital revolt. Accept the replacement. No reroll for automatic Harbour, Town or siege selection. Track usage per human player across both campaign turns."), true},
        {TEXT("The Hidden Hoard"), TEXT("Fortune"), TEXT("Each player gains one additional Artifact Search-only End-of-Turn Action, subject to all eligibility, remaining ownership searches and same-phase restrictions. It spends one of the territory's normal searches. If the artifact pool is exhausted, the action is unavailable."), false},
        {TEXT("The King's Ransom"), TEXT("Fortune"), TEXT("Artifacts legally cashed in this round are worth +1 troop point each: major +6, lesser +4. Placement and waiting period unchanged."), false},
        {TEXT("Safe Passage"), TEXT("Fortune"), TEXT("Skip the great-ocean attrition D10 for crossings reaching their attrition step while this card is active; no points lost to that step. Travel still takes two own turns; escort, capacity and landing conditions are unchanged."), false},
        {TEXT("The Age of Prosperity"), TEXT("Fortune"), TEXT("Each player gains one additional unrestricted End-of-Turn Action (Engineering, Artifact Search or Fortification); all ordinary eligibility and specific limits apply."), false},
        {TEXT("The Silent Age"), TEXT("Fortune"), TEXT("No special effect."), false},
    };
    return Cards[Id>=1 && Id<=30 ? Id : 0];
}
}
