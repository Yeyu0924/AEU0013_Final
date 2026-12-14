#pragma once

#include "core/Types.hpp"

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
    bool deckOverlay_ = false;
    bool equipmentOverlay_ = false;
    bool nodeOverlay_ = false;
    bool initialized_ = false;
    int pendingNodeId_ = -1;
    double noticeUntil_ = 0.0;

    void HandleInput();
    void Draw();
    void DrawMainMenu();
    void DrawHud();
    void DrawMapScreen();
    void DrawCombatPlaceholder();
    void DrawNodePlaceholder();
    void DrawResultScreen(bool victory);
    void DrawQuickViewOverlay();
    void DrawDebugOverlays();

    void StartNewRun(ClassId classId, const std::string& seed);
    bool ContinueRun();
    void RefreshContinueAvailability();
    void OpenCurrentNode();
    void CompleteCurrentNode();
    void EndRun();
    void SaveAndReturnToMenu();
    void SetNotice(const std::string& message, double duration = 3.0);
};

} // namespace pz
