#include "raylib.h"

#include "core/Types.hpp"
#include "engine/SelfTest.hpp"
#include "ui/App.hpp"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    // 支援命令列直接執行核心模組自測。
    if (argc > 1 && std::string(argv[1]) == "--test") {
        std::cout << "[TEST] Protocol Zero v" << pz::kVersion << std::endl;
        return pz::RunSelfTests();
    }

    constexpr int kScreenWidth = 1280;
    constexpr int kScreenHeight = 720;
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI);
    InitWindow(kScreenWidth, kScreenHeight, "Protocol Zero | Tactical Roguelike RPG");
    if (!IsWindowReady()) {
        std::cerr << "[ERROR] raylib window initialization failed." << std::endl;
        return 1;
    }
    SetTargetFPS(60);

    pz::App app;
    if (!app.Initialize()) {
        app.Shutdown();
        CloseWindow();
        return 1;
    }
    app.Run();
    app.Shutdown();
    CloseWindow();
    return 0;
}
