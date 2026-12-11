(function (PZ) {
  "use strict";

  function init() {
    // 預先綁定 F1 / F2 快捷鍵給期末演算法展示工具
    document.addEventListener("keydown", function (e) {
      if (e.key === "F1") {
        e.preventDefault();
        PZ.devTools.toggleF1();
      } else if (e.key === "F2") {
        e.preventDefault();
        PZ.devTools.toggleF2();
      }
    });

    // Phase 0 骨架健康檢查顯示
    const statusEl = document.getElementById("boot-status");
    if (statusEl) {
      statusEl.textContent =
        "[OK] window.PZ v" + PZ.VERSION + " 已就緒 | 20 個模組載入完成，可開始分枝開發。";
    }
  }

  PZ.app.init = init;
  document.addEventListener("DOMContentLoaded", init);
})(window.PZ);