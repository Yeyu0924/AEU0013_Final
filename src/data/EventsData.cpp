#include "data/GameData.hpp"

namespace pz {
namespace {

EventOption Option(const char* label, const char* hint, int hpDelta = 0,
                   int moneyDelta = 0, int expDelta = 0,
                   const char* rewardCardId = "", bool removeRandomCard = false) {
    EventOption option;
    option.label = label;
    option.resultHint = hint;
    option.hpDelta = hpDelta;
    option.moneyDelta = moneyDelta;
    option.expDelta = expDelta;
    option.rewardCardId = rewardCardId;
    option.removeRandomCard = removeRandomCard;
    return option;
}

} // namespace

const std::vector<EventDef>& GetEventDefs() {
    static const std::vector<EventDef> events = {
        {"downed_operator", u8"失聯的前進觀測員", u8"你在瓦礫間找到一名受傷的友軍。他握有敵方巡邏路線，但傷勢危急。",
         {Option(u8"立即包紮並護送", u8"生命 +8，經驗 +15。", 8, 0, 15),
          Option(u8"取走情報後繼續任務", u8"獲得 45 點金錢與經驗 +25。", 0, 45, 25)}},
        {"supply_cache", u8"隱藏補給箱", u8"一個尚未被敵軍發現的補給箱，封條上標示著前線單位編號。",
         {Option(u8"拆封補給", u8"獲得戰場回收卡與 20 點金錢。", 0, 20, 0, "ammo_scavenge"),
          Option(u8"保持低調離開", u8"獲得 55 點金錢。", 0, 55, 0)}},
        {"intercepted_comms", u8"截獲敵方通訊", u8"干擾器捕捉到敵軍正在調整部署，你有時間破解部分頻道。",
         {Option(u8"冒險破解頻道", u8"生命 -5，經驗 +40。", -5, 0, 40),
          Option(u8"出售加密模組", u8"獲得 70 點金錢。", 0, 70, 0)}},
        {"drone_wreck", u8"墜毀的偵察無人機", u8"無人機的攝影模組仍可讀取，但殘骸附近可能有敵軍埋伏。",
         {Option(u8"回收影像模組", u8"獲得精準射擊卡與經驗 +20。", 0, 0, 20, "precise_shot"),
          Option(u8"搜刮電池與零件", u8"生命 -4，獲得 65 點金錢。", -4, 65, 0)}},
        {"prisoner_exchange", u8"臨時戰俘交換", u8"友軍聯絡官提出以一批補給交換被俘的情報員。",
         {Option(u8"支付交換費", u8"金錢 -35，獲得經驗 +35。", 0, -35, 35),
          Option(u8"拒絕並帶走裝備", u8"獲得 50 點金錢，友軍情報損失。", 0, 50, 0)}},
        {"field_medic", u8"野戰醫療站", u8"一名軍醫在臨時掩體內提供急救，但醫療物資所剩不多。",
         {Option(u8"接受急救", u8"生命 +18，金錢 -25。", 18, -25, 0),
          Option(u8"用情報換取醫療品", u8"生命 +10，經驗 +20。", 10, 0, 20)}},
        {"night_raid", u8"夜間突襲機會", u8"敵方補給車隊即將經過。夜色提供掩護，也讓狀況更難預測。",
         {Option(u8"突襲車隊", u8"生命 -10，獲得 95 點金錢與經驗 +25。", -10, 95, 25),
          Option(u8"等待並觀察", u8"獲得經驗 +35。", 0, 0, 35)}},
        {"abandoned_armory", u8"廢棄軍械庫", u8"軍械庫裡有可用裝備，也有一批過時的訓練彈與重量過大的器材。",
         {Option(u8"挑選有效裝備", u8"獲得破門清場卡並移除一張隨機牌。", 0, 0, 0, "breach_and_clear", true),
          Option(u8"拆解器材出售", u8"獲得 80 點金錢。", 0, 80, 0)}}
    };
    return events;
}

const EventDef* GetEventDef(const std::string& id) {
    for (const EventDef& definition : GetEventDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

} // namespace pz
