# Protocol Zero｜灰狼特遣隊：零號協議

以 C++17 與 raylib 製作的繁體中文戰術 Roguelike RPG。玩家選擇特種兵職業、輸入 seed、沿戰區路線前進，使用卡牌與武器擊敗敵軍並挑戰「黑鷹指揮官」。

## 環境需求

- Windows 10/11
- MSYS2 MinGW-w64 UCRT64（GCC/G++）
- 專案附帶的 raylib 5.x headers、import library 與 `raylib.dll`
- 字型優先使用 Windows 微軟正黑體；若要攜帶字型，請放到 `assets/fonts/msjh.ttc`

在 MSYS2 UCRT64 Shell 安裝編譯器：

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc
```

將 `C:\msys64\ucrt64\bin` 加入 Windows 使用者 `Path`，重新開啟終端機，確認：

```powershell
g++ --version
where.exe g++
```

## Build 與執行

於專案根目錄執行：

```powershell
.\build.bat
.\ProtocolZero.exe
```

`build.bat` 會用 C++17、`-Wall -Wextra` 編譯 `src` 下所有 `.cpp`，並將 `raylib.dll` 複製到 exe 旁。直接發佈時，至少將 `ProtocolZero.exe`、`raylib.dll` 與可選的 `assets/fonts/msjh.ttc` 放在同一資料夾；在沒有微軟正黑體的 Windows 系統上，請附上可合法散佈的字型。

執行自動化測試：

```powershell
.\ProtocolZero.exe --test
```

測試會逐項輸出 `[PASS]`／`[FAIL]` 與總結；所有測試通過時退出碼為 `0`，否則為非零。

## 操作

- 主畫面選擇職業與 seed，再按「開始行動」；seed 僅接受英文字母與數字。
- 地圖上點選目前節點的可連結下一站；戰鬥單擊卡牌可選取，雙擊單體卡進入選敵模式，再點敵人施放；雙擊自身／全體卡會直接施放，不需選目標。也可沿用選卡後點敵人或按確認按鈕。
- `F1`：演算法與戰鬥狀態監控。
- `F2`：自動測試結果與展示作弊控制台。
- 戰鬥支援快速射擊、快速換彈、使用消耗品、結束回合；事件、商店、安全屋與升級透過畫面彈窗操作。

F2 作弊不會立即寫入存檔；Boss 測試戰結束可恢復進入前的進度。

## 核心資料結構與演算法

- `GameState`：玩家、地圖、戰鬥、設定與統計的執行期狀態。
- `Rng`：`std::mt19937` 搭配字串 FNV-1a seed；整數採含端點範圍，容器洗牌使用 Fisher–Yates。
- `DagMapData`：第 0 層起點、第 8 層固定 Boss；相鄰層間以單調鄰接邊連接，並以 BFS 驗證可達與無交叉。
- 戰鬥依目前地圖深度逐步提高敵軍生命、護甲與攻防意圖值；普通／菁英／Boss 有各自的生命成長係數，戰鬥與節點獎勵也隨深度增加。
- `DeckPile`：抽牌堆、手牌、棄牌堆、消耗堆。抽牌堆用盡時洗回棄牌堆；消耗牌不會回洗。
- 靜態資料由 `GameData.hpp` 查詢，定義包含職業、卡牌與升級差異、裝備、敵人意圖、天賦和事件。
- `Storage`：`save.dat` 有版本與 checksum，保存地圖、玩家、統計與待處理菁英勝利抽牌獎勵；設定存於 `settings.cfg`，採暫存檔替換避免半寫入。

## 自動測試涵蓋

`--test` 包含 PRNG 可重現性、靜態資料交叉參照、Fisher–Yates 洗牌與牌堆重洗、128 組 DAG seeds 的連通／無交叉驗證、存檔毀損防護，以及戰鬥 FSM、狀態效果與傷害管線測試。

## 截圖

實機截圖應放在 `docs/screenshots/`，建議至少提供主選單、戰區地圖、戰鬥與 F1/F2 展示工具畫面。請使用目前 build 的實際執行畫面，不要以示意圖代替；目前 repo 尚未納入這些截圖。

## Git 協作摘要

- `main`：穩定展示版。
- `dev`：整合開發基準線。
- Phase 1：`feat/core-dag-map`、`feat/rpg-data-deck`。
- Phase 2：`feat/map-ui-app`、`feat/modals-shop-events`。
- Phase 3：`feat/audio-and-fx`、`feat/combat-engine-ui`。
- Phase 4：`test/f1-f2-devtools`、`fix/balance-and-polish`。

功能分支以 `dev` 為基準，完成後整合回 `dev`；經展示與回歸確認後再由 `dev` 發佈到 `main`。
<video controls width="640" preload="metadata">
  <source src="./demo.mp4" type="video/mp4">
</video>
