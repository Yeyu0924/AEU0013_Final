#include "data/GameData.hpp"

namespace pz {
namespace {

CardDef MakeCard(const char* id, const char* name, const char* description,
                 CardCategory category, int apCost, int ammoCost, int damage = 0,
                 int hits = 1, TargetType target = TargetType::SingleEnemy) {
    CardDef card;
    card.id = id;
    card.name = name;
    card.description = description;
    card.category = category;
    card.target = target;
    card.apCost = apCost;
    card.ammoCost = ammoCost;
    card.damage = damage;
    card.hits = hits;
    card.price = category == CardCategory::Attack ? 65 : 55;
    return card;
}

void SetUpgrade(CardDef& card, const char* description, int damage = 0,
                int armor = 0, int draw = 0, int ap = 0, int ammo = 0,
                int statusDuration = 0) {
    card.upgrade.description = description;
    card.upgrade.damageDelta = damage;
    card.upgrade.armorGainDelta = armor;
    card.upgrade.drawCardsDelta = draw;
    card.upgrade.apCostDelta = ap;
    card.upgrade.ammoCostDelta = ammo;
    card.upgrade.statusDurationDelta = statusDuration;
}

} // namespace

const std::vector<CardDef>& GetCardDefs() {
    static const std::vector<CardDef> cards = [] {
        std::vector<CardDef> result;
        result.reserve(34);

        auto card = MakeCard("rifle_burst", u8"步槍點放", u8"造成 8 點傷害。", CardCategory::Attack, 1, 1, 8);
        SetUpgrade(card, u8"傷害 +3。", 3); result.push_back(card);
        card = MakeCard("aimed_shot", u8"穩定瞄準", u8"造成 14 點傷害。", CardCategory::Attack, 1, 1, 14);
        SetUpgrade(card, u8"傷害 +4。", 4); result.push_back(card);
        card = MakeCard("double_tap", u8"雙連射", u8"連射兩發，每發造成 6 點傷害。", CardCategory::Attack, 1, 2, 6, 2);
        SetUpgrade(card, u8"每發傷害 +2。", 2); result.push_back(card);
        card = MakeCard("suppressing_fire", u8"壓制射擊", u8"三發射擊，每發 4 點傷害並壓制目標。", CardCategory::Attack, 2, 3, 4, 3);
        card.applyStatus = StatusType::Suppressed; card.statusStacks = 1; card.statusDuration = 1;
        SetUpgrade(card, u8"壓制持續回合 +1。", 0, 0, 0, 0, 0, 1); result.push_back(card);
        card = MakeCard("armor_piercer", u8"穿甲彈", u8"造成 12 點無視護甲傷害。", CardCategory::Attack, 1, 1, 12);
        card.ignoreArmor = true; SetUpgrade(card, u8"傷害 +4。", 4); result.push_back(card);
        card = MakeCard("execution_round", u8"處決彈", u8"造成 18 點傷害並必定暴擊。", CardCategory::Attack, 2, 2, 18);
        card.guaranteedCrit = true; SetUpgrade(card, u8"傷害 +5。", 5); result.push_back(card);
        card = MakeCard("scatter_blast", u8"散射爆破", u8"對所有敵人造成 3 次、每次 5 點傷害。", CardCategory::Attack, 2, 2, 5, 3, TargetType::AllEnemies);
        SetUpgrade(card, u8"每段傷害 +2。", 2); result.push_back(card);
        card = MakeCard("headshot", u8"精準爆頭", u8"造成 20 點傷害並施加破甲。", CardCategory::Attack, 2, 1, 20);
        card.applyStatus = StatusType::ArmorBreak; card.statusStacks = 1; card.statusDuration = 2;
        SetUpgrade(card, u8"傷害 +5。", 5); result.push_back(card);
        card = MakeCard("bleed_round", u8"裂傷彈", u8"造成 7 點傷害並使目標流血 2 回合。", CardCategory::Attack, 1, 1, 7);
        card.applyStatus = StatusType::Bleed; card.statusStacks = 2; card.statusDuration = 2;
        SetUpgrade(card, u8"流血持續回合 +1。", 0, 0, 0, 0, 0, 1); result.push_back(card);
        card = MakeCard("frag_grenade", u8"破片手榴彈", u8"對所有敵人造成 11 點傷害；打出後消耗。", CardCategory::Attack, 2, 0, 11, 1, TargetType::AllEnemies);
        card.exhaust = true; SetUpgrade(card, u8"傷害 +5。", 5); result.push_back(card);
        card = MakeCard("precise_shot", u8"屏息射擊", u8"造成 16 點傷害。", CardCategory::Attack, 2, 1, 16);
        SetUpgrade(card, u8"費用降低 1 AP。", 0, 0, 0, -1); result.push_back(card);
        card = MakeCard("close_breach", u8"近距突入", u8"造成 11 點傷害。", CardCategory::Attack, 1, 1, 11);
        SetUpgrade(card, u8"傷害 +4。", 4); result.push_back(card);
        card = MakeCard("breaching_charge", u8"破門炸藥", u8"對所有敵人造成 15 點無視護甲傷害；打出後消耗。", CardCategory::Attack, 2, 0, 15, 1, TargetType::AllEnemies);
        card.ignoreArmor = true; card.exhaust = true; SetUpgrade(card, u8"傷害 +5。", 5); result.push_back(card);
        card = MakeCard("counterfire", u8"反制射擊", u8"造成 10 點傷害並抽 1 張牌。", CardCategory::Attack, 1, 1, 10);
        card.drawCards = 1; SetUpgrade(card, u8"傷害 +3。", 3); result.push_back(card);
        card = MakeCard("field_brace", u8"戰術架勢", u8"獲得 7 點護甲。", CardCategory::Defense, 1, 0, 0, 1, TargetType::Self);
        card.armorGain = 7; SetUpgrade(card, u8"護甲 +3。", 0, 3); result.push_back(card);
        card = MakeCard("tactical_cover", u8"交替掩護", u8"獲得 4 點護甲並抽 1 張牌。", CardCategory::Defense, 1, 0, 0, 1, TargetType::Self);
        card.armorGain = 4; card.drawCards = 1; SetUpgrade(card, u8"護甲 +3。", 0, 3); result.push_back(card);
        card = MakeCard("barricade", u8"快速築掩體", u8"獲得 10 點護甲。", CardCategory::Defense, 2, 0, 0, 1, TargetType::Self);
        card.armorGain = 10; SetUpgrade(card, u8"護甲 +4。", 0, 4); result.push_back(card);
        card = MakeCard("shield_wall", u8"盾牆推進", u8"獲得 6 點護甲並抽 1 張牌。", CardCategory::Defense, 1, 0, 0, 1, TargetType::Self);
        card.armorGain = 6; card.drawCards = 1; SetUpgrade(card, u8"抽牌數 +1。", 0, 0, 1); result.push_back(card);
        card = MakeCard("field_medic", u8"戰地急救", u8"恢復 12 點生命。", CardCategory::Defense, 1, 0, 0, 1, TargetType::Self);
        card.healing = 12; SetUpgrade(card, u8"治療 +5。", 0); card.upgrade.healingDelta = 5; result.push_back(card);
        card = MakeCard("evasive_roll", u8"戰術翻滾", u8"獲得 1 層閃避，持續 1 回合。", CardCategory::Defense, 1, 0, 0, 1, TargetType::Self);
        card.applyStatus = StatusType::Evade; card.statusStacks = 1; card.statusDuration = 1;
        SetUpgrade(card, u8"閃避持續回合 +1。", 0, 0, 0, 0, 0, 1); result.push_back(card);
        card = MakeCard("reload_drill", u8"快速換匣", u8"填滿彈匣。", CardCategory::Defense, 0, 0, 0, 1, TargetType::Self);
        card.reloadFull = true; SetUpgrade(card, u8"獲得 1 點 AP。"); card.upgrade.apGainDelta = 1; result.push_back(card);
        card = MakeCard("smoke_screen", u8"煙幕掩護", u8"獲得 1 層閃避與 4 點護甲。", CardCategory::Defense, 1, 0, 0, 1, TargetType::Self);
        card.armorGain = 4; card.applyStatus = StatusType::Evade; card.statusStacks = 1; card.statusDuration = 1;
        SetUpgrade(card, u8"護甲 +3，閃避持續回合 +1。", 0, 3, 0, 0, 0, 1); result.push_back(card);
        card = MakeCard("flashbang", u8"閃光震撼彈", u8"致盲所有敵人 1 回合並中斷蓄力；打出後消耗。", CardCategory::Tactical, 1, 0, 0, 1, TargetType::AllEnemies);
        card.applyStatus = StatusType::Blinded; card.statusStacks = 1; card.statusDuration = 1; card.exhaust = true;
        SetUpgrade(card, u8"致盲持續回合 +1。", 0, 0, 0, 0, 0, 1); result.push_back(card);
        card = MakeCard("tactical_analysis", u8"戰術分析", u8"抽 2 張牌。", CardCategory::Tactical, 1, 0, 0, 1, TargetType::Self);
        card.drawCards = 2; SetUpgrade(card, u8"抽牌數 +1。", 0, 0, 1); result.push_back(card);
        card = MakeCard("quick_command", u8"快速指令", u8"獲得 1 點 AP。", CardCategory::Tactical, 0, 0, 0, 1, TargetType::Self);
        card.apGain = 1; card.exhaust = true; SetUpgrade(card, u8"抽 1 張牌。"); card.upgrade.drawCardsDelta = 1; result.push_back(card);
        card = MakeCard("mark_target", u8"標記目標", u8"造成 5 點傷害並使目標破甲 2 回合。", CardCategory::Tactical, 1, 0, 5);
        card.applyStatus = StatusType::ArmorBreak; card.statusStacks = 1; card.statusDuration = 2;
        SetUpgrade(card, u8"傷害 +3，破甲持續回合 +1。", 3, 0, 0, 0, 0, 1); result.push_back(card);
        card = MakeCard("adrenaline", u8"腎上腺素", u8"恢復 6 點生命並抽 1 張牌；打出後消耗。", CardCategory::Tactical, 1, 0, 0, 1, TargetType::Self);
        card.healing = 6; card.drawCards = 1; card.exhaust = true;
        SetUpgrade(card, u8"治療 +4。", 0); card.upgrade.healingDelta = 4; result.push_back(card);
        card = MakeCard("ammo_scavenge", u8"戰場回收", u8"填滿彈匣並抽 1 張牌；打出後消耗。", CardCategory::Tactical, 1, 0, 0, 1, TargetType::Self);
        card.reloadFull = true; card.drawCards = 1; card.exhaust = true;
        SetUpgrade(card, u8"費用降低 1 AP。"); card.upgrade.apCostDelta = -1; result.push_back(card);
        card = MakeCard("concussive_round", u8"震撼彈頭", u8"造成 8 點傷害並壓制目標 1 回合。", CardCategory::Tactical, 1, 1, 8);
        card.applyStatus = StatusType::Suppressed; card.statusStacks = 1; card.statusDuration = 1;
        SetUpgrade(card, u8"傷害 +3。", 3); result.push_back(card);
        card = MakeCard("overwatch", u8"預備射擊", u8"造成 10 點傷害，並抽 1 張牌。", CardCategory::Tactical, 1, 1, 10);
        card.drawCards = 1; SetUpgrade(card, u8"傷害 +3。", 3); result.push_back(card);
        card = MakeCard("combat_stim", u8"戰鬥興奮劑", u8"獲得 2 點 AP；打出後消耗。", CardCategory::Tactical, 0, 0, 0, 1, TargetType::Self);
        card.apGain = 2; card.exhaust = true; SetUpgrade(card, u8"抽 1 張牌。"); card.upgrade.drawCardsDelta = 1; result.push_back(card);
        card = MakeCard("last_stand", u8"最後防線", u8"獲得 12 點護甲並抽 1 張牌。", CardCategory::Defense, 2, 0, 0, 1, TargetType::Self);
        card.armorGain = 12; card.drawCards = 1; SetUpgrade(card, u8"護甲 +5。", 0, 5); result.push_back(card);
        card = MakeCard("breach_and_clear", u8"破門清場", u8"造成 12 點傷害並獲得 4 點護甲。", CardCategory::Attack, 2, 1, 12);
        card.armorGain = 4; SetUpgrade(card, u8"傷害 +4，護甲 +2。", 4, 2); result.push_back(card);

        return result;
    }();
    return cards;
}

const CardDef* GetCardDef(const std::string& id) {
    for (const CardDef& definition : GetCardDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

CardDef GetEffectiveCardDef(const CardDef& card, bool upgraded) {
    if (!upgraded || !card.upgrade.available) return card;
    CardDef result = card;
    result.apCost = result.apCost + card.upgrade.apCostDelta < 0 ? 0 : result.apCost + card.upgrade.apCostDelta;
    result.ammoCost = result.ammoCost + card.upgrade.ammoCostDelta < 0 ? 0 : result.ammoCost + card.upgrade.ammoCostDelta;
    result.damage += card.upgrade.damageDelta;
    result.hits += card.upgrade.hitsDelta;
    result.armorGain += card.upgrade.armorGainDelta;
    result.drawCards += card.upgrade.drawCardsDelta;
    result.apGain += card.upgrade.apGainDelta;
    result.healing += card.upgrade.healingDelta;
    result.statusStacks += card.upgrade.statusStacksDelta;
    result.statusDuration += card.upgrade.statusDurationDelta;
    result.reloadFull = result.reloadFull || card.upgrade.reloadFullOnUpgrade;
    result.ignoreArmor = result.ignoreArmor || card.upgrade.ignoreArmorOnUpgrade;
    result.guaranteedCrit = result.guaranteedCrit || card.upgrade.guaranteedCritOnUpgrade;
    result.exhaust = result.exhaust || card.upgrade.exhaustOnUpgrade;
    result.description += u8"（+）";
    if (!card.upgrade.description.empty()) result.description += card.upgrade.description;
    return result;
}

} // namespace pz
