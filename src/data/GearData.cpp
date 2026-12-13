#include "data/GameData.hpp"

namespace pz {

const std::vector<WeaponDef>& GetWeaponDefs() {
    static const std::vector<WeaponDef> weapons = {
        {"rifle_m4", u8"M4A1 突擊步槍", 0, 7, 0.12f, SoundEvent::ShotRifle, 120},
        {"rifle_hk416", u8"HK416 卡賓槍", 2, 7, 0.14f, SoundEvent::ShotRifle, 165},
        {"rifle_scar", u8"SCAR-H 戰鬥步槍", 4, 6, 0.16f, SoundEvent::ShotRifle, 210},
        {"smg_mp5", u8"MP5 衝鋒槍", 1, 10, 0.18f, SoundEvent::ShotRifle, 145},
        {"shotgun_m4", u8"M4 戰術霰彈槍", 5, 5, 0.10f, SoundEvent::ShotShotgun, 190},
        {"sniper_m24", u8"M24 栓動狙擊步槍", 8, 4, 0.24f, SoundEvent::ShotSniper, 260},
        {"sniper_50cal", u8"M82A1 反器材步槍", 12, 3, 0.28f, SoundEvent::ShotSniper, 340},
        {"smg_p90", u8"P90 個人防衛武器", 2, 12, 0.15f, SoundEvent::ShotRifle, 220},
        {"rifle_mk18", u8"MK18 短管突擊步槍", 3, 8, 0.17f, SoundEvent::ShotRifle, 235}
    };
    return weapons;
}

const WeaponDef* GetWeaponDef(const std::string& id) {
    for (const WeaponDef& definition : GetWeaponDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

const std::vector<ArmorDef>& GetArmorDefs() {
    static const std::vector<ArmorDef> armors = {
        {"armor_carrier_light", u8"輕型防彈背心", 12, 7, 90},
        {"armor_carrier_standard", u8"標準防彈背心", 18, 11, 150},
        {"armor_carrier_heavy", u8"重型防彈背心", 25, 16, 230}
    };
    return armors;
}

const ArmorDef* GetArmorDef(const std::string& id) {
    for (const ArmorDef& definition : GetArmorDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

const std::vector<AccessoryDef>& GetAccessoryDefs() {
    static const std::vector<AccessoryDef> accessories = {
        {"optic_reflex", u8"紅點瞄具", u8"提升近距離射擊精度。", 0.03f, 0, 0, 85},
        {"optic_acog", u8"ACOG 光學瞄具", u8"提高精準射擊的暴擊率。", 0.07f, 0, 0, 145},
        {"extended_mag", u8"延長彈匣", u8"增加彈匣容量。", 0.0f, 2, 0, 125},
        {"combat_stims", u8"戰鬥興奮劑", u8"首回合抽牌數增加。", 0.0f, 0, 1, 155},
        {"laser_designator", u8"雷射指示器", u8"標定目標，提升暴擊率。", 0.05f, 0, 0, 175},
        {"quickdraw_holster", u8"快拔槍套", u8"首回合獲得額外戰術牌。", 0.0f, 0, 2, 190}
    };
    return accessories;
}

const AccessoryDef* GetAccessoryDef(const std::string& id) {
    for (const AccessoryDef& definition : GetAccessoryDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

const std::vector<ConsumableDef>& GetConsumableDefs() {
    static const std::vector<ConsumableDef> consumables = {
        {"medkit", u8"醫療包", u8"恢復 25 點生命。", 55, ConsumableEffect::Heal, 25},
        {"armor_plate", u8"防彈插板", u8"恢復 18 點護甲。", 50, ConsumableEffect::RestoreArmor, 18},
        {"frag_grenade_item", u8"破片手榴彈", u8"對所有敵人造成 20 點傷害。", 65, ConsumableEffect::DamageAllEnemies, 20},
        {"flashbang_item", u8"閃光震撼彈", u8"使所有敵人失明並打斷蓄力。", 60, ConsumableEffect::StunAllEnemies, 1}
    };
    return consumables;
}

const ConsumableDef* GetConsumableDef(const std::string& id) {
    for (const ConsumableDef& definition : GetConsumableDefs()) {
        if (definition.id == id) return &definition;
    }
    return nullptr;
}

} // namespace pz
