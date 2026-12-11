# 灰狼特遣隊：零號協議（Protocol Zero）C++17 + raylib 設計契約

## 1. 技術棧與編譯環境
- 語言標準：C++17（MinGW-w64 `g++`）
- 2D 視窗與音訊：`raylib` 5.x（靜態連結 `third_party/raylib/lib/libraylib.a`）
- 編譯方式：於專案根目錄執行 `.\build.bat`，產出獨立 `ProtocolZero.exe`
- 繁體中文字型規範：`raylib` 預設字型僅支援 ASCII。Phase 1 實作 `Renderer` 時，統一讀取 Windows 內建微軟正黑體 `C:/Windows/Fonts/msjh.ttc`（或隨附開源字型）並以 `LoadFontEx` 載入常用繁中字碼表，嚴禁各 View 自行載入字型。

## 2. 模組分工（檔案零重疊）

### 路線一（架構・地圖・渲染・音效・測試）
- `build.bat`, `DESIGN.md`, `README.md`, `src/main.cpp`
- `include/core/*`, `src/core/*` (`Types`, `Rng`, `Storage`)
- `include/engine/DagMap.hpp`, `Sound.hpp`, `SelfTest.hpp` 及對應 `.cpp`
- `include/ui/Renderer.hpp`, `MapView.hpp`, `DevTools.hpp`, `App.hpp` 及對應 `.cpp`

### 路線二（卡牌戰鬥・RPG 數值・彈窗）
- `include/data/GameData.hpp`, `src/data/*` (`Classes`, `Cards`, `Gear`, `Enemies`, `Perks`, `Events`)
- `include/engine/DeckEngine.hpp`, `CombatEngine.hpp` 及對應 `.cpp`
- `include/ui/CombatView.hpp`, `Modals.hpp` 及對應 `.cpp`

## 3. Git 分支規範
- `main`：穩定展示版，僅接受從 `dev` 發起之 PR。
- `dev`：整合開發基準線。
- Phase 1 平行分支：`feat/core-dag-map`、`feat/rpg-data-deck`
- Phase 2 平行分支：`feat/map-ui-app`、`feat/modals-shop-events`
- Phase 3 平行分支：`feat/audio-and-fx`、`feat/combat-engine-ui`
- Phase 4 平行分支：`test/f1-f2-devtools`、`fix/balance-and-polish`