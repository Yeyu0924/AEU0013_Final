#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace pz {

constexpr const char* kVersion = "0.1.0-cpp-skeleton";

enum class ScreenState {
    Title,
    Map,
    Combat,
    Victory,
    GameOver
};

enum class ClassId {
    Assault,   // 突擊兵
    Recon,     // 狙擊手
    Breacher   // 重裝工兵
};

enum class NodeType {
    Combat,
    Elite,
    Event,
    Shop,
    Safehouse,
    Boss
};

enum class CardCategory {
    Attack,    // 攻擊（紅）
    Defense,   // 防禦（青）
    Tactical   // 戰術（琥珀）
};

enum class TargetType {
    SingleEnemy,
    AllEnemies,
    Self
};

enum class IntentType {
    Attack,
    HeavyCharge, // 蓄力大招（可被閃光彈打斷）
    Defend,
    Debuff,
    Heal,
    Summon
};

enum class StatusType {
    ArmorBreak,  // 破甲 (+35% 易傷)
    Bleed,       // 流血 (無視護甲)
    Suppressed,  // 壓制 (降低敵方輸出)
    Blinded,     // 致盲 (打斷蓄力 / 降低命中)
    Evade        // 煙霧閃避
};

enum class PerkEffect {
    MaxHp,
    MaxArmor,
    BonusDamage,
    CritChance,
    MaxAmmo,
    FirstTurnDraw,
    StartingMoney,
    HealingBonus,
    ArmorOnCombatStart,
    DrawOnEliteWin
};

enum class ConsumableEffect {
    Heal,
    RestoreArmor,
    DamageAllEnemies,
    StunAllEnemies
};

enum class SoundEvent {
    UiClick,
    CardDraw,
    CardPlay,
    ShotRifle,
    ShotSniper,
    ShotShotgun,
    Reload,
    Explosion,
    Flashbang,
    ArmorHit,
    Victory,
    Error
};

struct StatusEffect {
    StatusType type = StatusType::Bleed;
    int stacks = 0;
    int duration = 0;
};

struct ClassDef {
    ClassId id = ClassId::Assault;
    std::string name;
    std::string description;
    int initialHp = 80;
    int initialArmor = 10;
    std::string initialWeaponId;
    std::vector<std::string> starterCardIds;
};

struct CardUpgrade {
    bool available = true;
    int apCostDelta = 0;
    int ammoCostDelta = 0;
    int damageDelta = 0;
    int hitsDelta = 0;
    int armorGainDelta = 0;
    int drawCardsDelta = 0;
    int apGainDelta = 0;
    int healingDelta = 0;
    int statusStacksDelta = 0;
    int statusDurationDelta = 0;
    bool reloadFullOnUpgrade = false;
    bool ignoreArmorOnUpgrade = false;
    bool guaranteedCritOnUpgrade = false;
    bool exhaustOnUpgrade = false;
    std::string description;
};

struct CardDef {
    std::string id;
    std::string name;
    std::string description;
    CardCategory category = CardCategory::Attack;
    TargetType target = TargetType::SingleEnemy;
    int apCost = 1;
    int ammoCost = 0;
    int damage = 0;
    int hits = 1;
    int armorGain = 0;
    int drawCards = 0;
    int apGain = 0;
    bool reloadFull = false;
    bool ignoreArmor = false;
    bool guaranteedCrit = false;
    bool exhaust = false;
    StatusType applyStatus = StatusType::Bleed;
    int statusDuration = 0;
    int price = 60;
    bool isRare = false;
    int healing = 0;
    int statusStacks = 0;
    CardUpgrade upgrade;
};

struct CardInstance {
    uint32_t uid = 0;
    std::string cardId;
    bool upgraded = false;
};

struct WeaponDef {
    std::string id;
    std::string name;
    int bonusDamage = 0;
    int maxAmmo = 6;
    float critChance = 0.15f;
    SoundEvent shotSound = SoundEvent::ShotRifle;
    int price = 120;
};

struct ArmorDef {
    std::string id;
    std::string name;
    int maxArmor = 15;
    int battleStartArmor = 8;
    int price = 100;
};

struct AccessoryDef {
    std::string id;
    std::string name;
    std::string description;
    float critBonus = 0.0f;
    int ammoBonus = 0;
    int firstTurnDrawBonus = 0;
    int price = 110;
};

struct ConsumableDef {
    std::string id;
    std::string name;
    std::string description;
    int price = 50;
    ConsumableEffect effect = ConsumableEffect::Heal;
    int magnitude = 0;
};

struct PerkDef {
    std::string id;
    std::string name;
    std::string description;
    PerkEffect effect = PerkEffect::MaxHp;
    int magnitude = 0;
};

struct EventOption {
    std::string label;
    std::string resultHint;
    int hpDelta = 0;
    int moneyDelta = 0;
    int expDelta = 0;
    std::string rewardCardId;
    bool removeRandomCard = false;
};

struct EventDef {
    std::string id;
    std::string title;
    std::string narrative;
    std::vector<EventOption> options;
};

struct EnemyIntent {
    IntentType type = IntentType::Attack;
    int value = 0;
    std::string label;
};

struct EnemyDef {
    std::string id;
    std::string name;
    int maxHp = 40;
    int startArmor = 0;
    bool isBoss = false;
    std::vector<EnemyIntent> pattern;
};

struct EnemyInstance {
    std::string defId;
    std::string name;
    int hp = 40;
    int maxHp = 40;
    int armor = 0;
    int patternIndex = 0;
    int intentDamageBonus = 0;
    bool isCharging = false;
    EnemyIntent currentIntent;
    std::vector<StatusEffect> statuses;
};

struct MapNode {
    int id = 0;
    int layer = 0;
    int col = 0;
    NodeType type = NodeType::Combat;
    bool visited = false;
    bool cleared = false;
    std::vector<int> nextNodeIds;
};

struct DagMapData {
    int layerCount = 9;
    std::vector<MapNode> nodes;
    int currentNodeId = -1;
};

struct DeckPile {
    std::vector<CardInstance> drawPile;
    std::vector<CardInstance> hand;
    std::vector<CardInstance> discardPile;
    std::vector<CardInstance> exhaustPile;
};

enum class CombatPhase {
    PlayerTurn,
    EnemyTurn,
    Victory,
    Defeat
};

struct CombatState {
    CombatPhase phase = CombatPhase::PlayerTurn;
    int turnNumber = 1;
    int depth = 0;
    int ap = 3;
    int maxAp = 3;
    int selectedHandIndex = -1; // -1 表示未選卡，直接點敵人將觸發快速射擊
    bool isBossBattle = false;
    bool isEliteBattle = false;
    DeckPile pile;
    std::vector<EnemyInstance> enemies;
    std::vector<StatusEffect> playerStatuses;
    std::vector<std::string> battleLog;
};

struct PlayerState {
    ClassId classId = ClassId::Assault;
    std::string callsign = "GHOST-01";
    int level = 1;
    int exp = 0;
    int nextExp = 100;
    int hp = 80;
    int maxHp = 80;
    int armor = 10;
    int maxArmor = 15;
    int ammo = 6;
    int maxAmmo = 6;
    int money = 100;
    std::string weaponId;
    std::string armorId;
    std::vector<std::string> accessoryIds;
    std::vector<std::string> consumables;
    std::vector<std::string> perkIds;
    std::vector<CardInstance> masterDeck;
    // Owned inventory is separate from the currently equipped IDs above.
    std::vector<std::string> ownedWeaponIds;
    std::vector<std::string> ownedArmorIds;
    std::vector<std::string> ownedAccessoryIds;
};

struct RunStats {
    int kills = 0;
    int turnsTaken = 0;
    int nodesCleared = 0;
    int pendingEliteDrawBonus = 0;
};

struct AudioSettings {
    bool muted = false;
    float masterVolume = 0.7f;
};

struct GameState {
    std::string seed = "AEU0013";
    ScreenState screen = ScreenState::Title;
    bool showF1Overlay = false;
    bool showF2Console = false;
    AudioSettings audio;
    PlayerState player;
    DagMapData map;
    CombatState combat;
    RunStats stats;
};

} // namespace pz