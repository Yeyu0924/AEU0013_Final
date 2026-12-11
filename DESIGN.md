# 灰狼特遣隊：零號協議（Protocol Zero）技術設計與分工契約

## 1. 執行環境規範
- 零依賴本地執行：純原生 HTML5 / CSS3 / SVG / Vanilla JS，嚴禁 Node.js、npm、外部 CDN、`<script type="module">` 與 `fetch()`。
- 直接雙擊 `index.html` 於瀏覽器開啟即玩。
- 所有模組使用 IIFE `(function (PZ) { ... })(window.PZ);` 掛載至全域 `window.PZ`。

## 2. 兩人檔案所有權（嚴禁越界修改）

### 組員 A（架構・地圖・視聽・QA）
- `index.html`, `DESIGN.md`, `README.md`, `.gitignore`
- `css/base.css`, `css/map.css`
- `js/core/namespace.js`, `js/core/rng.js`, `js/core/storage.js`
- `js/engine/dagMap.js`, `js/engine/sound.js`, `js/engine/selfTest.js`
- `js/ui/icons.js`, `js/ui/mapView.js`, `js/ui/devTools.js`, `js/ui/app.js`

### 組員 B（卡牌戰鬥・RPG 數值・事件）
- `css/combat.css`, `css/modals.css`
- `js/data/classes.js`, `js/data/cards.js`, `js/data/gear.js`, `js/data/enemies.js`, `js/data/perks.js`, `js/data/events.js`
- `js/engine/deckEngine.js`, `js/engine/combatEngine.js`
- `js/ui/combatView.js`, `js/ui/modals.js`

## 3. 跨模組介面契約（Function Signatures）
- `PZ.rng.create(seedStr)` -> 回傳 `() => number`（0~1 決定性亂數函式）
- `PZ.dagMap.generate(seedStr, layerCount)` -> 回傳 `{ layers, edges }`
- `PZ.deck.createPile(deckList, rngFn)` -> 回傳牌庫控制物件（draw / discard / exhaust / reshuffle）
- `PZ.combat.startBattle(enemyIds, isBoss, onVictory, onDefeat)` -> 啟動戰術卡牌戰鬥
- `PZ.combat.quickShoot(enemyIndex)` -> 未選卡時點擊敵人卡片直接觸發快速射擊
- `PZ.sound.play(eventKey)` -> 播放合成音效（`click` / `card` / `rifle` / `sniper` / `shotgun` / `reload` / `explosion` / `flashbang` / `armorHit` / `victory`）
- `PZ.modals.openShop(onClose)` / `openEvent(onClose)` / `openSafehouse(onClose)` / `openCardReward(isElite, onClose)` / `openPerkUpgrade(onClose)`

## 4. Git 分支規範
- `main`：穩定展示版，僅接受從 `dev` 發起之 PR。
- `dev`：整合開發線，所有功能需透過功能分支發 PR 經對方 Review 後合併。
- 功能分支命名：`feat/<模組>`、`fix/<問題>`、`style/<樣式>`、`test/<測試>`、`docs/<文件>`。