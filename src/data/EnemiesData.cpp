#include "data/GameData.hpp"

namespace pz {
namespace {

EnemyIntent Intent(IntentType type, int value, const char* label) {
    EnemyIntent intent;
    intent.type = type;
    intent.value = value;
    intent.label = label;
    return intent;
}

} // namespace

const std::vector<EnemyDef>& GetEnemyDefs() {
    static const std::vector<EnemyDef> enemies = {
        {"rifleman", u8"敵方步槍兵", 38, 0, false,
         {Intent(IntentType::Attack, 8, u8"單發射擊"), Intent(IntentType::Attack, 8, u8"單發射擊"),
          Intent(IntentType::Defend, 5, u8"尋找掩體")} },
        {"scout_sniper", u8"敵方狙擊手", 32, 0, false,
         {Intent(IntentType::Attack, 7, u8"校準射擊"), Intent(IntentType::HeavyCharge, 18, u8"蓄力狙擊"),
          Intent(IntentType::Attack, 9, u8"狙擊射擊")} },
        {"shield_bearer", u8"盾牌突擊兵", 55, 6, false,
         {Intent(IntentType::Defend, 12, u8"架盾"), Intent(IntentType::Attack, 10, u8"盾擊"),
          Intent(IntentType::Defend, 8, u8"重新架盾")} },
        {"jammer", u8"電子干擾兵", 42, 2, false,
         {Intent(IntentType::Debuff, 1, u8"塞入干擾廢牌"), Intent(IntentType::Attack, 7, u8"近距射擊"),
          Intent(IntentType::Debuff, 1, u8"訊號干擾")} },
        {"support_gunner", u8"支援機槍手", 62, 3, false,
         {Intent(IntentType::Attack, 5, u8"短點放射擊"), Intent(IntentType::Attack, 12, u8"機槍掃射"),
          Intent(IntentType::Summon, 1, u8"呼叫增援")} },
        {"blackhawk_commander", u8"黑鷹指揮官", 210, 24, true,
         {Intent(IntentType::Attack, 12, u8"指揮官點放"), Intent(IntentType::HeavyCharge, 25, u8"蓄力狙擊"),
          Intent(IntentType::Defend, 18, u8"架盾並呼叫護衛"), Intent(IntentType::Debuff, 1, u8"塞入干擾廢牌"),
          Intent(IntentType::Summon, 1, u8"呼叫增援")} }
    };
    return enemies;
}

const EnemyDef* GetEnemyDef(const std::string& id) {
    for (const EnemyDef& definition : GetEnemyDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

} // namespace pz
