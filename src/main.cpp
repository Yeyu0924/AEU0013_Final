#include "raylib.h"
#include "core/Types.hpp"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    // 支援命令列直接跑演算法單元測試（Phase 4 串接 SelfTest）
    if (argc > 1 && std::string(argv[1]) == "--test") {
        std::cout << "[OK] Protocol Zero v" << pz::kVersion
                  << " CLI test hook ready." << std::endl;
        return 0;
    }

    constexpr int kScreenWidth = 1280;
    constexpr int kScreenHeight = 720;

    SetConfigFlags(FLAG_MSAA_4X_HINT);
    InitWindow(kScreenWidth, kScreenHeight, "Protocol Zero | Phase 0 Skeleton (C++17 + raylib)");
    SetTargetFPS(60);

    const Color kBgDeep     = { 11, 15, 19, 255 };   // #0B0F13
    const Color kBgPanel    = { 19, 26, 34, 255 };   // #131A22
    const Color kBorder     = { 38, 51, 65, 255 };   // #263341
    const Color kAccentGrn  = { 34, 197, 94, 255 };  // #22C55E
    const Color kAccentCyan = { 56, 189, 248, 255 }; // #38BDF8
    const Color kTextMain   = { 230, 237, 243, 255 };
    const Color kTextMuted  = { 139, 155, 176, 255 };

    pz::GameState state;

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_F1)) {
            state.showF1Overlay = !state.showF1Overlay;
        }
        if (IsKeyPressed(KEY_F2)) {
            state.showF2Console = !state.showF2Console;
        }

        Vector2 mouse = GetMousePosition();

        BeginDrawing();
        ClearBackground(kBgDeep);

        // 中央戰術啟動面板
        Rectangle card = { 320, 200, 640, 300 };
        DrawRectangleRec(card, kBgPanel);
        DrawRectangleLinesEx(card, 1.5f, kBorder);
        DrawRectangle(static_cast<int>(card.x), static_cast<int>(card.y),
                      static_cast<int>(card.width), 4, kAccentGrn);

        DrawText("PROTOCOL ZERO // PHASE 0 READY", 352, 232, 18, kAccentGrn);
        DrawText("C++17 + raylib 2D Tactical Roguelike RPG", 352, 268, 26, kTextMain);
        DrawText(TextFormat("Version: %s | Default Seed: %s", pz::kVersion, state.seed.c_str()),
                 352, 314, 18, kTextMuted);
        DrawText("All 20 module stubs linked cleanly. Ready for branch development.",
                 352, 348, 18, kAccentCyan);

        DrawText(TextFormat("Mouse: (%.0f, %.0f)  |  F1 Overlay: %s  |  F2 Console: %s",
                            mouse.x, mouse.y,
                            state.showF1Overlay ? "ON" : "OFF",
                            state.showF2Console ? "ON" : "OFF"),
                 352, 412, 16, kTextMuted);
        DrawText("Press [ESC] or close window to exit.", 352, 452, 16, kTextMuted);

        EndDrawing();
    }

    CloseWindow();
    return 0;
}