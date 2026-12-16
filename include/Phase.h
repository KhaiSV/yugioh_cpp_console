#pragma once

// [Design pattern] State (enum-based finite state machine).
// The turn is a fixed sequence of states; GameManager::runTurn() moves through them and each state decides what the player
// may do (see interactivePhase / handleMainPhase / handleBattlePhase).
enum class Phase {
    DRAW_PHASE,
    STANDBY_PHASE,
    MAIN_PHASE_1,
    BATTLE_PHASE,
    MAIN_PHASE_2,
    END_PHASE
};
