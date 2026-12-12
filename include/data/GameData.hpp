#pragma once

#include "core/Types.hpp"

#include <string>
#include <vector>

namespace pz {

const std::vector<ClassDef>& GetClassDefs();
const ClassDef* GetClassDef(ClassId id);

const std::vector<CardDef>& GetCardDefs();
const CardDef* GetCardDef(const std::string& id);
CardDef GetEffectiveCardDef(const CardDef& card, bool upgraded);

const std::vector<WeaponDef>& GetWeaponDefs();
const WeaponDef* GetWeaponDef(const std::string& id);

const std::vector<ArmorDef>& GetArmorDefs();
const ArmorDef* GetArmorDef(const std::string& id);

const std::vector<AccessoryDef>& GetAccessoryDefs();
const AccessoryDef* GetAccessoryDef(const std::string& id);

const std::vector<ConsumableDef>& GetConsumableDefs();
const ConsumableDef* GetConsumableDef(const std::string& id);

const std::vector<EnemyDef>& GetEnemyDefs();
const EnemyDef* GetEnemyDef(const std::string& id);

const std::vector<PerkDef>& GetPerkDefs();
const PerkDef* GetPerkDef(const std::string& id);

const std::vector<EventDef>& GetEventDefs();
const EventDef* GetEventDef(const std::string& id);

// Verifies unique IDs and cross-references such as class starter cards and event rewards.
bool ValidateGameData(std::string* error = nullptr);

} // namespace pz
