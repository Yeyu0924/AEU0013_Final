#include "core/Storage.hpp"

#include "data/GameData.hpp"
#include "engine/DagMap.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace pz {
namespace {

constexpr std::array<char, 4> kMagic{{'P', 'Z', 'S', 'V'}};
constexpr std::uint32_t kSaveVersion = 3;
constexpr const char* kSettingsMagic = "PZCFG";
constexpr std::size_t kMaxSaveBytes = 16U * 1024U * 1024U;
constexpr std::uint32_t kMaxCollectionSize = 100000U;
constexpr std::uint32_t kMaxStringSize = 1024U * 1024U;

struct Writer {
    std::vector<std::uint8_t> bytes;

    template <typename T>
    void Integer(T value) {
        using Unsigned = typename std::make_unsigned<T>::type;
        Unsigned raw = static_cast<Unsigned>(value);
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            bytes.push_back(static_cast<std::uint8_t>((raw >> (i * 8U)) & 0xFFU));
        }
    }

    void Boolean(bool value) { Integer<std::uint8_t>(value ? 1U : 0U); }

    void Count(std::size_t value, std::uint32_t maximum = kMaxCollectionSize) {
        if (value > maximum) throw std::runtime_error("collection exceeds save-file limit");
        Integer<std::uint32_t>(static_cast<std::uint32_t>(value));
    }

    void Float(float value) {
        std::uint32_t bits = 0;
        static_assert(sizeof(bits) == sizeof(value), "unexpected float size");
        std::memcpy(&bits, &value, sizeof(bits));
        Integer(bits);
    }

    void String(const std::string& value) {
        if (value.size() > kMaxStringSize) {
            throw std::runtime_error("string exceeds save-file limit");
        }
        Integer<std::uint32_t>(static_cast<std::uint32_t>(value.size()));
        bytes.insert(bytes.end(), value.begin(), value.end());
    }
};

struct Reader {
    const std::vector<std::uint8_t>& bytes;
    std::size_t offset = 0;

    template <typename T>
    bool Integer(T& value) {
        if (bytes.size() - offset < sizeof(T)) {
            return false;
        }
        using Unsigned = typename std::make_unsigned<T>::type;
        Unsigned raw = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i) {
            raw |= static_cast<Unsigned>(bytes[offset++]) << (i * 8U);
        }
        value = static_cast<T>(raw);
        return true;
    }

    bool Boolean(bool& value) {
        std::uint8_t raw = 0;
        if (!Integer(raw) || raw > 1U) {
            return false;
        }
        value = raw != 0;
        return true;
    }

    bool Float(float& value) {
        std::uint32_t bits = 0;
        if (!Integer(bits)) {
            return false;
        }
        std::memcpy(&value, &bits, sizeof(value));
        return std::isfinite(value);
    }

    bool String(std::string& value) {
        std::uint32_t length = 0;
        if (!Integer(length) || length > kMaxStringSize || bytes.size() - offset < length) {
            return false;
        }
        value.assign(reinterpret_cast<const char*>(bytes.data() + offset), length);
        offset += length;
        return true;
    }

    bool Count(std::uint32_t& count, std::uint32_t maximum = kMaxCollectionSize) {
        return Integer(count) && count <= maximum;
    }
};

std::uint64_t Checksum(const std::uint8_t* data, std::size_t size) {
    std::uint64_t hash = 14695981039346656037ULL;
    for (std::size_t i = 0; i < size; ++i) {
        hash ^= data[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

void WriteCard(Writer& writer, const CardInstance& card) {
    writer.Integer(card.uid);
    writer.String(card.cardId);
    writer.Boolean(card.upgraded);
}

bool ReadCard(Reader& reader, CardInstance& card) {
    return reader.Integer(card.uid) && reader.String(card.cardId) && reader.Boolean(card.upgraded);
}

void WritePlayer(Writer& writer, const PlayerState& player) {
    writer.Integer(static_cast<std::int32_t>(player.classId));
    writer.String(player.callsign);
    writer.Integer<std::int32_t>(player.level);
    writer.Integer<std::int32_t>(player.exp);
    writer.Integer<std::int32_t>(player.nextExp);
    writer.Integer<std::int32_t>(player.hp);
    writer.Integer<std::int32_t>(player.maxHp);
    writer.Integer<std::int32_t>(player.armor);
    writer.Integer<std::int32_t>(player.maxArmor);
    writer.Integer<std::int32_t>(player.ammo);
    writer.Integer<std::int32_t>(player.maxAmmo);
    writer.Integer<std::int32_t>(player.money);
    writer.String(player.weaponId);
    writer.String(player.armorId);

    const auto writeStrings = [&writer](const std::vector<std::string>& values) {
        writer.Count(values.size(), 10000U);
        for (const std::string& value : values) writer.String(value);
    };
    writeStrings(player.accessoryIds);
    writeStrings(player.consumables);
    writeStrings(player.perkIds);
    writeStrings(player.ownedWeaponIds);
    writeStrings(player.ownedArmorIds);
    writeStrings(player.ownedAccessoryIds);

    writer.Count(player.masterDeck.size(), 10000U);
    for (const CardInstance& card : player.masterDeck) WriteCard(writer, card);
}

bool ReadPlayer(Reader& reader, PlayerState& player, std::uint32_t saveVersion) {
    std::int32_t classId = 0;
    if (!reader.Integer(classId) || classId < static_cast<int>(ClassId::Assault) ||
        classId > static_cast<int>(ClassId::Breacher)) return false;
    player.classId = static_cast<ClassId>(classId);
    if (!reader.String(player.callsign) || !reader.Integer(player.level) ||
        !reader.Integer(player.exp) || !reader.Integer(player.nextExp) ||
        !reader.Integer(player.hp) || !reader.Integer(player.maxHp) ||
        !reader.Integer(player.armor) || !reader.Integer(player.maxArmor) ||
        !reader.Integer(player.ammo) || !reader.Integer(player.maxAmmo) ||
        !reader.Integer(player.money) || !reader.String(player.weaponId) ||
        !reader.String(player.armorId)) return false;

    const auto readStrings = [&reader](std::vector<std::string>& values) {
        std::uint32_t count = 0;
        if (!reader.Count(count, 10000U)) return false;
        values.resize(count);
        for (std::string& value : values) if (!reader.String(value)) return false;
        return true;
    };
    if (!readStrings(player.accessoryIds) || !readStrings(player.consumables) ||
        !readStrings(player.perkIds)) return false;
    if (saveVersion >= 2U) {
        if (!readStrings(player.ownedWeaponIds) || !readStrings(player.ownedArmorIds) ||
            !readStrings(player.ownedAccessoryIds)) return false;
    } else {
        player.ownedWeaponIds.clear();
        player.ownedArmorIds.clear();
        player.ownedAccessoryIds.clear();
        if (!player.weaponId.empty()) player.ownedWeaponIds.push_back(player.weaponId);
        if (!player.armorId.empty()) player.ownedArmorIds.push_back(player.armorId);
        player.ownedAccessoryIds = player.accessoryIds;
    }

    const auto includeOwned = [](std::vector<std::string>& values, const std::string& id) {
        if (!id.empty() && std::find(values.begin(), values.end(), id) == values.end()) {
            values.push_back(id);
        }
    };
    includeOwned(player.ownedWeaponIds, player.weaponId);
    includeOwned(player.ownedArmorIds, player.armorId);
    for (const std::string& id : player.accessoryIds) includeOwned(player.ownedAccessoryIds, id);

    std::uint32_t cardCount = 0;
    if (!reader.Count(cardCount, 10000U)) return false;
    player.masterDeck.resize(cardCount);
    for (CardInstance& card : player.masterDeck) if (!ReadCard(reader, card)) return false;

    return player.level >= 1 && player.maxHp >= 1 && player.hp >= 0 &&
           player.maxArmor >= 0 && player.armor >= 0 && player.maxAmmo >= 0 &&
           player.ammo >= 0 && player.money >= 0;
}

void WriteMap(Writer& writer, const DagMapData& map) {
    writer.Integer<std::int32_t>(map.layerCount);
    writer.Integer<std::int32_t>(map.currentNodeId);
    writer.Count(map.nodes.size(), 10000U);
    for (const MapNode& node : map.nodes) {
        writer.Integer<std::int32_t>(node.id);
        writer.Integer<std::int32_t>(node.layer);
        writer.Integer<std::int32_t>(node.col);
        writer.Integer<std::int32_t>(static_cast<std::int32_t>(node.type));
        writer.Boolean(node.visited);
        writer.Boolean(node.cleared);
        writer.Count(node.nextNodeIds.size(), 10000U);
        for (int id : node.nextNodeIds) writer.Integer<std::int32_t>(id);
    }
}

bool ReadMap(Reader& reader, DagMapData& map) {
    if (!reader.Integer(map.layerCount) || !reader.Integer(map.currentNodeId)) return false;
    std::uint32_t nodeCount = 0;
    if (!reader.Count(nodeCount, 10000U)) return false;
    map.nodes.resize(nodeCount);
    for (MapNode& node : map.nodes) {
        std::int32_t type = 0;
        if (!reader.Integer(node.id) || !reader.Integer(node.layer) || !reader.Integer(node.col) ||
            !reader.Integer(type) || type < static_cast<int>(NodeType::Combat) ||
            type > static_cast<int>(NodeType::Boss) || !reader.Boolean(node.visited) ||
            !reader.Boolean(node.cleared)) return false;
        node.type = static_cast<NodeType>(type);
        std::uint32_t edgeCount = 0;
        if (!reader.Count(edgeCount, 10000U)) return false;
        node.nextNodeIds.resize(edgeCount);
        for (int& id : node.nextNodeIds) if (!reader.Integer(id)) return false;
    }
    if (map.nodes.empty()) {
        if (map.layerCount != kDagMapLayerCount || map.currentNodeId != -1) return false;
    } else {
        std::string validationError;
        if (!ValidateDagMap(map, &validationError)) return false;
    }
    return true;
}

void AppendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (unsigned int i = 0; i < 4; ++i) bytes.push_back(static_cast<std::uint8_t>((value >> (i * 8U)) & 0xFFU));
}

void AppendU64(std::vector<std::uint8_t>& bytes, std::uint64_t value) {
    for (unsigned int i = 0; i < 8; ++i) bytes.push_back(static_cast<std::uint8_t>((value >> (i * 8U)) & 0xFFU));
}

bool ReadU32(const std::vector<std::uint8_t>& bytes, std::size_t& offset, std::uint32_t& value) {
    if (bytes.size() - offset < 4) return false;
    value = 0;
    for (unsigned int i = 0; i < 4; ++i) value |= static_cast<std::uint32_t>(bytes[offset++]) << (i * 8U);
    return true;
}

bool ReadU64(const std::vector<std::uint8_t>& bytes, std::size_t& offset, std::uint64_t& value) {
    if (bytes.size() - offset < 8) return false;
    value = 0;
    for (unsigned int i = 0; i < 8; ++i) value |= static_cast<std::uint64_t>(bytes[offset++]) << (i * 8U);
    return true;
}

StorageResult WriteAtomically(const std::filesystem::path& path,
                              const std::vector<std::uint8_t>& bytes) {
    std::error_code ec;
    if (path.has_parent_path()) {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec) return {false, "could not create storage directory: " + ec.message()};
    }

    std::filesystem::path temporary = path;
    temporary += L".tmp";
    {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        if (!output) return {false, "could not open temporary file for writing"};
        if (!bytes.empty()) {
            output.write(reinterpret_cast<const char*>(bytes.data()),
                          static_cast<std::streamsize>(bytes.size()));
        }
        output.flush();
        if (!output) return {false, "failed while writing temporary file"};
    }

    if (!MoveFileExW(temporary.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD code = GetLastError();
        std::filesystem::remove(temporary, ec);
        return {false, "could not replace storage file (Windows error " + std::to_string(code) + ")"};
    }
    return {true, "ok"};
}

StorageResult ReadFile(const std::filesystem::path& path, std::vector<std::uint8_t>& bytes) {
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input) return {false, "file does not exist or cannot be opened"};
    const std::streamoff length = input.tellg();
    if (length < 0 || static_cast<std::uint64_t>(length) > kMaxSaveBytes) {
        return {false, "file size is invalid or exceeds the safety limit"};
    }
    bytes.resize(static_cast<std::size_t>(length));
    input.seekg(0, std::ios::beg);
    if (!bytes.empty()) input.read(reinterpret_cast<char*>(bytes.data()), length);
    if (!input && !bytes.empty()) return {false, "file could not be read completely"};
    return {true, "ok"};
}

bool ValidatePlayerReferences(const PlayerState& player, std::string* error) {
    const auto fail = [error](const std::string& message) {
        if (error != nullptr) *error = message;
        return false;
    };
    if (GetClassDef(player.classId) == nullptr ||
        (!player.weaponId.empty() && GetWeaponDef(player.weaponId) == nullptr) ||
        (!player.armorId.empty() && GetArmorDef(player.armorId) == nullptr)) {
        return fail("player references an unknown class or equipped item");
    }
    for (const std::string& id : player.accessoryIds) {
        if (GetAccessoryDef(id) == nullptr) return fail("player references an unknown accessory");
    }
    for (const std::string& id : player.ownedWeaponIds) {
        if (GetWeaponDef(id) == nullptr) return fail("inventory references an unknown weapon");
    }
    for (const std::string& id : player.ownedArmorIds) {
        if (GetArmorDef(id) == nullptr) return fail("inventory references unknown armor");
    }
    for (const std::string& id : player.ownedAccessoryIds) {
        if (GetAccessoryDef(id) == nullptr) return fail("inventory references an unknown accessory");
    }
    for (const std::string& id : player.consumables) {
        if (GetConsumableDef(id) == nullptr) return fail("inventory references an unknown consumable");
    }
    for (const std::string& id : player.perkIds) {
        if (GetPerkDef(id) == nullptr) return fail("player references an unknown perk");
    }
    for (const CardInstance& card : player.masterDeck) {
        const CardDef* definition = GetCardDef(card.cardId);
        if (definition == nullptr || (card.upgraded && !definition->upgrade.available)) {
            return fail("deck references an unknown or un-upgradable card");
        }
    }

    const long long maxHp = player.maxHp;
    const long long maxArmor = player.maxArmor;
    long long ammoCapacity = player.maxAmmo;
    for (const std::string& id : player.accessoryIds) {
        ammoCapacity += GetAccessoryDef(id)->ammoBonus;
    }
    if (player.level < 1 || player.exp < 0 || player.nextExp < 1 || maxHp < 1 ||
        player.hp < 0 || player.hp > maxHp || maxArmor < 0 || player.armor < 0 ||
        player.armor > maxArmor || player.maxAmmo < 1 || player.ammo < 0 ||
        player.ammo > ammoCapacity || player.money < 0) {
        return fail("player stats are outside their legal ranges");
    }
    if (error != nullptr) error->clear();
    return true;
}

std::string Trim(const std::string& value) {
    const std::size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const std::size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

} // namespace

StorageResult SaveGame(const GameState& state, const std::filesystem::path& path) {
    std::string playerError;
    if (!ValidatePlayerReferences(state.player, &playerError)) {
        return {false, "refusing to save invalid player state: " + playerError};
    }
    if (state.stats.kills < 0 || state.stats.turnsTaken < 0 || state.stats.nodesCleared < 0 ||
        state.stats.pendingEliteDrawBonus < 0) {
        return {false, "refusing to save invalid run statistics"};
    }
    if (state.map.nodes.empty()) {
        if (state.map.layerCount != kDagMapLayerCount || state.map.currentNodeId != -1) {
            return {false, "refusing to save invalid empty map state"};
        }
    } else {
        std::string error;
        if (!ValidateDagMap(state.map, &error)) return {false, "refusing to save invalid map: " + error};
    }
    try {
        Writer payload;
        payload.String(state.seed);
        WriteMap(payload, state.map);
        WritePlayer(payload, state.player);
        payload.Integer<std::int32_t>(state.stats.kills);
        payload.Integer<std::int32_t>(state.stats.turnsTaken);
        payload.Integer<std::int32_t>(state.stats.nodesCleared);
        payload.Integer<std::int32_t>(state.stats.pendingEliteDrawBonus);
        if (payload.bytes.size() > kMaxSaveBytes - 24U) return {false, "save data exceeds size limit"};

        std::vector<std::uint8_t> file(kMagic.begin(), kMagic.end());
        AppendU32(file, kSaveVersion);
        AppendU64(file, static_cast<std::uint64_t>(payload.bytes.size()));
        AppendU64(file, Checksum(payload.bytes.data(), payload.bytes.size()));
        file.insert(file.end(), payload.bytes.begin(), payload.bytes.end());
        return WriteAtomically(path, file);
    } catch (const std::exception& exception) {
        return {false, exception.what()};
    }
}

StorageResult LoadGame(GameState& state, const std::filesystem::path& path) {
    std::vector<std::uint8_t> file;
    StorageResult read = ReadFile(path, file);
    if (!read) return read;
    if (file.size() < 24U || !std::equal(kMagic.begin(), kMagic.end(), file.begin())) {
        return {false, "invalid save-file header"};
    }

    std::size_t offset = 4;
    std::uint32_t version = 0;
    std::uint64_t payloadLength = 0;
    std::uint64_t expectedChecksum = 0;
    if (!ReadU32(file, offset, version) || !ReadU64(file, offset, payloadLength) ||
        !ReadU64(file, offset, expectedChecksum)) return {false, "truncated save-file header"};
    if (version < 1U || version > kSaveVersion) return {false, "unsupported save-file version"};
    if (payloadLength != file.size() - offset) return {false, "save-file length does not match header"};
    if (Checksum(file.data() + offset, static_cast<std::size_t>(payloadLength)) != expectedChecksum) {
        return {false, "save-file checksum mismatch"};
    }

    std::vector<std::uint8_t> payload(file.begin() + static_cast<std::ptrdiff_t>(offset), file.end());
    Reader reader{payload};
    GameState loaded = state;
    if (!reader.String(loaded.seed) || !ReadMap(reader, loaded.map) ||
        !ReadPlayer(reader, loaded.player, version) ||
        !reader.Integer(loaded.stats.kills) || !reader.Integer(loaded.stats.turnsTaken) ||
        !reader.Integer(loaded.stats.nodesCleared)) {
        return {false, "save-file payload is malformed"};
    }
    if (version >= 3U) {
        if (!reader.Integer(loaded.stats.pendingEliteDrawBonus)) {
            return {false, "save-file payload is malformed"};
        }
    } else {
        loaded.stats.pendingEliteDrawBonus = 0;
    }
    if (reader.offset != payload.size()) return {false, "save-file payload is malformed"};
    std::string playerError;
    if (!ValidatePlayerReferences(loaded.player, &playerError) || loaded.stats.kills < 0 ||
        loaded.stats.turnsTaken < 0 || loaded.stats.nodesCleared < 0 ||
        loaded.stats.pendingEliteDrawBonus < 0) {
        return {false, "save-file contains invalid player or run statistics: " + playerError};
    }
    state.seed = std::move(loaded.seed);
    state.map = std::move(loaded.map);
    state.player = std::move(loaded.player);
    state.stats = loaded.stats;
    return {true, "ok"};
}

StorageResult SaveSettings(const AudioSettings& settings, const std::filesystem::path& path) {
    if (!std::isfinite(settings.masterVolume)) return {false, "master volume must be finite"};
    const float volume = std::max(0.0f, std::min(1.0f, settings.masterVolume));
    std::ostringstream text;
    text.precision(7);
    text << kSettingsMagic << "\n"
         << "version=1\n"
         << "master_volume=" << volume << "\n"
         << "muted=" << (settings.muted ? "true" : "false") << "\n";
    const std::string contents = text.str();
    std::vector<std::uint8_t> bytes(contents.begin(), contents.end());
    return WriteAtomically(path, bytes);
}

StorageResult LoadSettings(AudioSettings& settings, const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return {false, "settings file does not exist or cannot be opened"};
    std::string line;
    AudioSettings loaded;
    bool foundMagic = false;
    bool foundVersion = false;
    bool foundVolume = false;
    bool foundMuted = false;
    std::size_t totalBytes = 0;
    while (std::getline(input, line)) {
        totalBytes += line.size();
        if (line.size() > 4096U || totalBytes > 65536U) {
            return {false, "settings file exceeds the safety limit"};
        }
        line = Trim(line);
        if (line.empty() || line[0] == '#') continue;
        if (!foundMagic) {
            if (line != kSettingsMagic) return {false, "invalid settings-file header"};
            foundMagic = true;
            continue;
        }
        const std::size_t separator = line.find('=');
        if (separator == std::string::npos) return {false, "malformed settings line"};
        const std::string key = Trim(line.substr(0, separator));
        const std::string value = Trim(line.substr(separator + 1));
        try {
            if (key == "version") {
                if (value != "1") return {false, "unsupported settings version"};
                foundVersion = true;
            } else if (key == "master_volume") {
                std::size_t consumed = 0;
                const float volume = std::stof(value, &consumed);
                if (consumed != value.size() || !std::isfinite(volume)) {
                    return {false, "invalid master volume"};
                }
                loaded.masterVolume = std::max(0.0f, std::min(1.0f, volume));
                foundVolume = true;
            } else if (key == "muted") {
                if (value == "true" || value == "1") loaded.muted = true;
                else if (value == "false" || value == "0") loaded.muted = false;
                else return {false, "invalid muted setting"};
                foundMuted = true;
            }
        } catch (const std::exception&) {
            return {false, "invalid value in settings file"};
        }
    }
    if (!input.eof()) return {false, "failed while reading settings file"};
    if (!foundMagic || !foundVersion || !foundVolume || !foundMuted) {
        return {false, "settings file is incomplete"};
    }
    settings = loaded;
    return {true, "ok"};
}

} // namespace pz
