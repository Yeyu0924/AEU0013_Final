#pragma once

#include "core/Rng.hpp"
#include "core/Types.hpp"
#include "engine/CombatEngine.hpp"
#include "ui/CombatView.hpp"
#include "ui/Modals.hpp"

#include <string>

namespace pz {

class App {
public:
    bool Initialize();
    void Run();
    void Shutdown();

private:
    GameState state_;
    ClassId selectedClass_ = ClassId::Assault;
    std::string seedInput_ = "AEU0013";
    std::string notice_;
    bool seedInputFocused_ = false;
    bool hasContinueSave_ = false;
    bool initialized_ = false;
    Modals modals_;
    CombatEngine combatEngine_;
    CombatView combatView_;
    Rng combatRng_{0};
    int pendingNodeId_ = -1;
    double noticeUntil_ = 0.0;

    void HandleInput();
    void Draw();
    void DrawMainMenu();
    void DrawHud();
    void DrawMapScreen();
    void DrawCombatScreen();
    void DrawResultScreen(bool victory);
    void DrawDebugOverlays();

    void StartNewRun(ClassId classId, const std::string& seed);
    bool ContinueRun();
    void RefreshContinueAvailability();
    void OpenCurrentNode();
    void CompleteCurrentNode();
    void HandleCombatVictory();
    void HandleCombatDefeat();
    void HandleModalAction(ModalAction action);
    bool OpenPendingLevelUp();
    void EndRun();
    void SaveAndReturnToMenu();
    void SetNotice(const std::string& message, double duration = 3.0);
};

} // namespace pz
