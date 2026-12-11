(function (global) {
  "use strict";

  const noop = function () {};

  /**
   * 全域單一命名空間 window.PZ
   * 確保雙人開發時，即使隊友模組尚未實作，呼叫也不會拋出 TypeError
   */
  global.PZ = {
    VERSION: "0.1.0-skeleton",

    // 靜態資料區（組員 B 填寫）
    data: {
      classes: {},
      cards: {},
      weapons: {},
      armors: {},
      accessories: {},
      consumables: {},
      enemies: {},
      perks: [],
      events: []
    },

    // 核心工具（組員 A 實作）
    rng: {
      create: function () { return Math.random; }
    },
    storage: {
      saveRun: noop,
      loadRun: function () { return null; },
      clearRun: noop,
      saveSettings: noop,
      loadSettings: function () { return { muted: false, volume: 0.7 }; }
    },

    // 引擎模組
    dagMap: { generate: function () { return null; } },       // A
    deck: { createPile: function () { return null; } },       // B
    combat: { startBattle: noop, quickShoot: noop },          // B
    sound: { play: noop, setMuted: noop, setVolume: noop },   // A
    selfTest: { runAll: function () { return []; } },         // A

    // UI 模組
    icons: { get: function () { return ""; } },               // A
    mapView: { render: noop },                                // A
    combatView: { render: noop },                             // B
    modals: {                                                 // B
      openShop: noop,
      openEvent: noop,
      openSafehouse: noop,
      openCardReward: noop,
      openPerkUpgrade: noop,
      openDeckViewer: noop,
      openGearPanel: noop,
      close: noop
    },
    devTools: { toggleF1: noop, toggleF2: noop },             // A
    app: { init: noop, switchScreen: noop },                  // A

    // 遊戲執行期狀態（State Schema 契約）
    state: {
      seed: "",
      screen: "title", // "title" | "map" | "combat"
      settings: {
        muted: false,
        volume: 0.7,
        showF1: false
      },
      player: {
        classId: null,
        name: "",
        level: 1,
        exp: 0,
        nextExp: 100,
        hp: 0,
        maxHp: 0,
        armor: 0,
        maxArmor: 0,
        ammo: 0,
        maxAmmo: 0,
        money: 0,
        weaponId: null,
        armorId: null,
        accessoryIds: [],
        consumables: [],
        perks: [],
        deck: [] // 儲存 { uid, cardId, upgraded }
      },
      map: {
        layers: [],
        edges: [],
        currentNodeId: null,
        visitedNodeIds: [],
        currentLayer: -1
      },
      combat: null, // 進入戰鬥後由 combatEngine 初始化
      stats: {
        kills: 0,
        turnsTaken: 0,
        nodesCleared: 0
      }
    }
  };
})(window);