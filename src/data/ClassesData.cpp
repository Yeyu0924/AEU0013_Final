#include "data/GameData.hpp"

#include <unordered_set>

namespace pz {

const std::vector<ClassDef>& GetClassDefs() {
    static const std::vector<ClassDef> classes = {
        {
            ClassId::Assault, u8"突擊兵", u8"火力均衡，擅長持續交戰與壓制。",
            85, 10, "rifle_m4",
            {"rifle_burst", "rifle_burst", "aimed_shot", "double_tap", "suppressing_fire",
             "field_brace", "tactical_cover", "reload_drill", "smoke_screen", "quick_command"}
        },
        {
            ClassId::Recon, u8"狙擊手", u8"以精準射擊與暴擊快速排除高威脅目標。",
            72, 7, "sniper_m24",
            {"aimed_shot", "aimed_shot", "precise_shot", "armor_piercer", "headshot",
             "bleed_round", "evasive_roll", "reload_drill", "tactical_analysis", "flashbang"}
        },
        {
            ClassId::Breacher, u8"重裝工兵", u8"近距離破障專家，擁有較高生命與護甲。",
            100, 16, "shotgun_m4",
            {"close_breach", "close_breach", "scatter_blast", "breaching_charge", "frag_grenade",
             "suppressing_fire", "barricade", "shield_wall", "field_medic", "flashbang"}
        }
    };
    return classes;
}

const ClassDef* GetClassDef(ClassId id) {
    for (const ClassDef& definition : GetClassDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

bool ValidateGameData(std::string* error) {
    const auto fail = [error](const std::string& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    const auto hasUniqueIds = [](const auto& definitions) {
        std::unordered_set<std::string> ids;
        for (const auto& definition : definitions) {
            if (definition.id.empty() || !ids.insert(definition.id).second) return false;
        }
        return true;
    };

    if (GetClassDefs().size() != 3U) return fail("expected exactly three class definitions");
    std::unordered_set<int> classIds;
    for (const ClassDef& classDef : GetClassDefs()) {
        if (!classIds.insert(static_cast<int>(classDef.id)).second || classDef.initialHp <= 0 ||
            classDef.initialArmor < 0 || GetWeaponDef(classDef.initialWeaponId) == nullptr) {
            return fail("class data has duplicate IDs or invalid starting stats/equipment");
        }
        if (classDef.starterCardIds.size() != 10U) return fail("each class must have ten starter cards");
        for (const std::string& cardId : classDef.starterCardIds) {
            if (GetCardDef(cardId) == nullptr) return fail("class starter deck references missing card: " + cardId);
        }
    }

    if (GetCardDefs().size() < 24U || !hasUniqueIds(GetCardDefs())) return fail("card table is too small or has duplicate IDs");
    for (const CardDef& card : GetCardDefs()) {
        const CardDef upgraded = GetEffectiveCardDef(card, true);
        if (card.apCost < 0 || card.ammoCost < 0 || card.hits < 1 || card.damage < 0 ||
            card.statusDuration < 0 || card.price <= 0 || upgraded.apCost < 0 ||
            upgraded.ammoCost < 0 || upgraded.hits < 1 || upgraded.damage < 0 ||
            upgraded.healing < 0 ||
            (card.damage == 0 && (card.armorGain > 0 || card.healing > 0 || card.reloadFull) &&
             card.target != TargetType::Self)) {
            return fail("card has invalid base or upgraded values: " + card.id);
        }
    }

    if (GetWeaponDefs().size() < 8U || !hasUniqueIds(GetWeaponDefs())) return fail("weapon table is too small or has duplicate IDs");
    for (const WeaponDef& weapon : GetWeaponDefs()) {
        if (weapon.maxAmmo < 1 || weapon.bonusDamage < 0 || weapon.price <= 0 ||
            weapon.critChance < 0.0f || weapon.critChance > 1.0f) {
            return fail("weapon has invalid stats: " + weapon.id);
        }
    }
    if (GetArmorDefs().empty() || !hasUniqueIds(GetArmorDefs())) return fail("armor table is empty or has duplicate IDs");
    for (const ArmorDef& armor : GetArmorDefs()) {
        if (armor.maxArmor < 1 || armor.battleStartArmor < 0 ||
            armor.battleStartArmor > armor.maxArmor || armor.price <= 0) {
            return fail("armor has invalid stats: " + armor.id);
        }
    }
    if (GetAccessoryDefs().empty() || !hasUniqueIds(GetAccessoryDefs())) return fail("accessory table is empty or has duplicate IDs");
    for (const AccessoryDef& accessory : GetAccessoryDefs()) {
        if (accessory.critBonus < 0.0f || accessory.ammoBonus < 0 ||
            accessory.firstTurnDrawBonus < 0 || accessory.price <= 0) {
            return fail("accessory has invalid stats: " + accessory.id);
        }
    }
    if (GetConsumableDefs().size() < 4U || !hasUniqueIds(GetConsumableDefs())) return fail("consumable table is incomplete or has duplicate IDs");
    for (const ConsumableDef& item : GetConsumableDefs()) {
        if (item.price <= 0 || item.magnitude < 0) return fail("consumable has invalid stats: " + item.id);
    }
    if (GetPerkDefs().size() < 12U || !hasUniqueIds(GetPerkDefs())) return fail("perk table is too small or has duplicate IDs");
    if (GetEventDefs().size() < 8U || !hasUniqueIds(GetEventDefs())) return fail("event table is too small or has duplicate IDs");

    if (GetEnemyDefs().size() < 6U || !hasUniqueIds(GetEnemyDefs())) return fail("enemy table is incomplete or has duplicate IDs");
    int bossCount = 0;
    for (const EnemyDef& enemy : GetEnemyDefs()) {
        if (enemy.maxHp <= 0 || enemy.startArmor < 0 || enemy.pattern.empty()) {
            return fail("enemy has invalid base stats or an empty intent pattern: " + enemy.id);
        }
        if (enemy.isBoss) ++bossCount;
    }
    if (bossCount != 1) return fail("enemy table must contain exactly one boss");

    for (const EventDef& event : GetEventDefs()) {
        if (event.options.size() < 2U) return fail("event must have at least two options: " + event.id);
        for (const EventOption& option : event.options) {
            if (!option.rewardCardId.empty() && GetCardDef(option.rewardCardId) == nullptr) {
                return fail("event references missing reward card: " + option.rewardCardId);
            }
        }
    }

    if (error != nullptr) error->clear();
    return true;
}

} // namespace pz
