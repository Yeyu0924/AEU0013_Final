#include "data/GameData.hpp"

namespace pz {

const std::vector<PerkDef>& GetPerkDefs() {
    static const std::vector<PerkDef> perks = {
        {"reinforced_lungs", u8"強化肺活量", u8"最大生命值提高 10。", PerkEffect::MaxHp, 10},
        {"ceramic_plates", u8"陶瓷插板", u8"最大護甲提高 4。", PerkEffect::MaxArmor, 4},
        {"hot_load", u8"高壓裝藥", u8"所有武器攻擊傷害提高 2。", PerkEffect::BonusDamage, 2},
        {"deadeye", u8"神射手", u8"暴擊率提高 5 個百分點。", PerkEffect::CritChance, 5},
        {"extended_magazines", u8"加長彈匣", u8"彈匣容量提高 2。", PerkEffect::MaxAmmo, 2},
        {"combat_focus", u8"戰鬥專注", u8"每場戰鬥首回合額外抽 1 張牌。", PerkEffect::FirstTurnDraw, 1},
        {"supply_contract", u8"補給合約", u8"任務開始時獲得 50 點金錢。", PerkEffect::StartingMoney, 50},
        {"field_medic_training", u8"戰地醫療訓練", u8"所有治療效果提高 5。", PerkEffect::HealingBonus, 5},
        {"opening_cover", u8"開場掩護", u8"每場戰鬥開始時獲得 6 點護甲。", PerkEffect::ArmorOnCombatStart, 6},
        {"elite_intelligence", u8"菁英情報", u8"擊敗菁英後額外抽取 1 張牌。", PerkEffect::DrawOnEliteWin, 1},
        {"steady_hands", u8"穩定雙手", u8"暴擊率提高 3 個百分點。", PerkEffect::CritChance, 3},
        {"breacher_drill", u8"破門訓練", u8"戰鬥開始時額外獲得 3 點護甲。", PerkEffect::ArmorOnCombatStart, 3},
        {"scavenger", u8"戰場拾荒者", u8"任務開始時額外獲得 20 點金錢。", PerkEffect::StartingMoney, 20},
        {"quick_reflex", u8"快速反應", u8"每場戰鬥首回合額外抽 2 張牌。", PerkEffect::FirstTurnDraw, 2},
        {"trauma_kit", u8"創傷急救包", u8"最大生命值提高 5。", PerkEffect::MaxHp, 5}
    };
    return perks;
}

const PerkDef* GetPerkDef(const std::string& id) {
    for (const PerkDef& definition : GetPerkDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

} // namespace pz
