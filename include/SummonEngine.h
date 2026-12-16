#pragma once
#include "Player.h"
#include "Field.h"
#include "MonsterCard.h"
#include <vector>
#include <memory>
#include <string>

struct SummonResult {
    bool success;
    std::string message;
};

// [Design pattern] Stateless service / rule engine (all static): Master Rule 5 summon rules live here, not in the UI.
// Every perform...() validates first and mutates only when everything is legal (all-or-nothing, "validate then commit").
class SummonEngine {
public:
    // Zones a Fusion/Synchro/Xyz/Link monster could be summoned to once `removed` materials have left the field
    static std::vector<ZoneLocation> getZonesAfterRemoval(const Field& field, int playerIdx,
                                                          MonsterCategory category,
                                                          const std::vector<ZoneLocation>& removed);

    // Normal / Tribute Summon or Set
    static int getRequiredTributes(const MonsterCard& card);
    static bool canNormalSummon(const Player& player, const MonsterCard& card);
    static SummonResult performNormalSummon(Player& player, Field& field, int playerIdx,
                                           std::shared_ptr<MonsterCard> card,
                                           int targetMMZ,
                                           BattlePosition position,
                                           const std::vector<ZoneLocation>& tributes,
                                           int currentTurn);

    // Fusion Summon (generic 2+ materials from Hand/Field)
    static SummonResult performFusionSummon(Player& player, Field& field, int playerIdx,
                                            std::shared_ptr<MonsterCard> fusionMonster,
                                            ZoneLocation targetZone,
                                            BattlePosition position,
                                            const std::vector<std::shared_ptr<Card>>& handMaterials,
                                            const std::vector<ZoneLocation>& fieldMaterials,
                                            int currentTurn);

    // Synchro Summon (1 Tuner + 1+ Non-Tuners matching level)
    static bool canSynchroSummon(const Field& field, int playerIdx,
                                 const MonsterCard& synchroMonster,
                                 ZoneLocation tunerLoc,
                                 const std::vector<ZoneLocation>& nonTunerLocs);
    static SummonResult performSynchroSummon(Player& player, Field& field, int playerIdx,
                                             std::shared_ptr<MonsterCard> synchroMonster,
                                             ZoneLocation targetZone,
                                             BattlePosition position,
                                             ZoneLocation tunerLoc,
                                             const std::vector<ZoneLocation>& nonTunerLocs,
                                             int currentTurn);

    // Xyz Summon (2+ monsters of same Level matching Rank, overlaid)
    static bool canXyzSummon(const Field& field, int playerIdx,
                             const MonsterCard& xyzMonster,
                             const std::vector<ZoneLocation>& materialLocs);
    static SummonResult performXyzSummon(Player& player, Field& field, int playerIdx,
                                         std::shared_ptr<MonsterCard> xyzMonster,
                                         ZoneLocation targetZone,
                                         BattlePosition position,
                                         const std::vector<ZoneLocation>& materialLocs,
                                         int currentTurn);

    // Link Summon (Materials matching Link Rating, valid MR5 zone)
    static bool canLinkSummon(const Field& field, int playerIdx,
                              const MonsterCard& linkMonster,
                              const std::vector<ZoneLocation>& materialLocs,
                              ZoneLocation targetZone);
    static SummonResult performLinkSummon(Player& player, Field& field, int playerIdx,
                                          std::shared_ptr<MonsterCard> linkMonster,
                                          ZoneLocation targetZone,
                                          const std::vector<ZoneLocation>& materialLocs,
                                          int currentTurn);

    // Position change & Flip Summon
    static SummonResult changeBattlePosition(Player& player, Field& field, int playerIdx,
                                             ZoneLocation loc, BattlePosition newPos,
                                             int currentTurn);
};
