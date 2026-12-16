#include "ui/Renderer.hpp"

#include "data/GameData.hpp"
#include "engine/Sound.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <set>
#include <string>
#include <vector>

namespace pz {

namespace Theme {
const Color Background = {11, 15, 19, 255};
const Color Panel = {19, 26, 34, 255};
const Color PanelRaised = {27, 37, 48, 255};
const Color Border = {55, 72, 88, 255};
const Color Green = {34, 197, 94, 255};
const Color Cyan = {56, 189, 248, 255};
const Color Amber = {245, 158, 11, 255};
const Color Red = {239, 68, 68, 255};
const Color Text = {230, 237, 243, 255};
const Color MutedText = {139, 155, 176, 255};
} // namespace Theme

namespace {
Font gFont{};
bool gFontLoaded = false;

struct TimedRectangle {
    Rectangle bounds;
    float elapsed = 0.0f;
    float duration = 0.0f;
};

struct TimedStreak {
    Vector2 start;
    Vector2 target;
    float elapsed = 0.0f;
    float duration = 0.0f;
};

struct FloatingText {
    std::string text;
    Vector2 position;
    FloatingTextType type = FloatingTextType::Damage;
    float elapsed = 0.0f;
    float duration = 0.9f;
};

std::vector<TimedRectangle> gHitFlashes;
std::vector<TimedStreak> gMuzzleFlashes;
std::vector<FloatingText> gFloatingTexts;
float gShakeIntensity = 0.0f;
float gShakeElapsed = 0.0f;
float gShakeDuration = 0.0f;
Vector2 gHitboxInputOffset{0.0f, 0.0f};
bool gHitboxInputEnabled = true;

bool ReadBigEndian16(const unsigned char* data, std::size_t size, std::size_t offset,
                     std::uint16_t& value) {
    if (offset > size || size - offset < 2U) return false;
    value = static_cast<std::uint16_t>((static_cast<std::uint16_t>(data[offset]) << 8U) |
                                       static_cast<std::uint16_t>(data[offset + 1U]));
    return true;
}

bool ReadBigEndian32(const unsigned char* data, std::size_t size, std::size_t offset,
                     std::uint32_t& value) {
    if (offset > size || size - offset < 4U) return false;
    value = (static_cast<std::uint32_t>(data[offset]) << 24U) |
            (static_cast<std::uint32_t>(data[offset + 1U]) << 16U) |
            (static_cast<std::uint32_t>(data[offset + 2U]) << 8U) |
            static_cast<std::uint32_t>(data[offset + 3U]);
    return true;
}

void WriteBigEndian32(std::vector<unsigned char>& data, std::size_t offset,
                      std::uint32_t value) {
    data[offset] = static_cast<unsigned char>((value >> 24U) & 0xFFU);
    data[offset + 1U] = static_cast<unsigned char>((value >> 16U) & 0xFFU);
    data[offset + 2U] = static_cast<unsigned char>((value >> 8U) & 0xFFU);
    data[offset + 3U] = static_cast<unsigned char>(value & 0xFFU);
}

bool ExtractFirstTtcFace(const unsigned char* collection, std::size_t collectionSize,
                         std::vector<unsigned char>& ttfData) {
    if (collection == nullptr || collectionSize < 16U ||
        std::string(reinterpret_cast<const char*>(collection), 4U) != "ttcf") return false;

    std::uint32_t fontCount = 0;
    std::uint32_t faceOffsetRaw = 0;
    if (!ReadBigEndian32(collection, collectionSize, 8U, fontCount) || fontCount == 0U ||
        !ReadBigEndian32(collection, collectionSize, 12U, faceOffsetRaw)) return false;
    const std::size_t faceOffset = static_cast<std::size_t>(faceOffsetRaw);
    std::uint16_t tableCount = 0;
    if (!ReadBigEndian16(collection, collectionSize, faceOffset + 4U, tableCount) || tableCount == 0U) {
        return false;
    }

    const std::size_t directorySize = 12U + static_cast<std::size_t>(tableCount) * 16U;
    if (faceOffset > collectionSize || directorySize > collectionSize - faceOffset) return false;
    constexpr std::size_t kMaxExpandedFontBytes = 128U * 1024U * 1024U;
    if (directorySize > kMaxExpandedFontBytes) return false;

    ttfData.assign(collection + faceOffset, collection + faceOffset + directorySize);
    for (std::size_t index = 0; index < tableCount; ++index) {
        const std::size_t record = 12U + index * 16U;
        const std::size_t sourceRecord = faceOffset + record;
        std::uint32_t tableOffsetRaw = 0;
        std::uint32_t tableLengthRaw = 0;
        if (!ReadBigEndian32(collection, collectionSize, sourceRecord + 8U, tableOffsetRaw) ||
            !ReadBigEndian32(collection, collectionSize, sourceRecord + 12U, tableLengthRaw)) {
            ttfData.clear();
            return false;
        }
        const std::size_t tableOffset = static_cast<std::size_t>(tableOffsetRaw);
        const std::size_t tableLength = static_cast<std::size_t>(tableLengthRaw);
        if (tableOffset > collectionSize || tableLength > collectionSize - tableOffset) {
            ttfData.clear();
            return false;
        }

        const std::size_t alignedSize = (ttfData.size() + 3U) & ~std::size_t(3U);
        if (alignedSize > kMaxExpandedFontBytes ||
            tableLength > kMaxExpandedFontBytes - alignedSize ||
            alignedSize > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max())) {
            ttfData.clear();
            return false;
        }
        ttfData.resize(alignedSize, 0U);
        const std::size_t outputOffset = ttfData.size();
        ttfData.insert(ttfData.end(), collection + tableOffset, collection + tableOffset + tableLength);
        WriteBigEndian32(ttfData, record + 8U, static_cast<std::uint32_t>(outputOffset));
    }
    return !ttfData.empty() && ttfData.size() <= static_cast<std::size_t>(std::numeric_limits<int>::max());
}

void AppendUtf8Codepoints(const std::string& text, std::set<int>& codepoints) {
    for (std::size_t index = 0; index < text.size();) {
        const unsigned char first = static_cast<unsigned char>(text[index]);
        int codepoint = 0;
        std::size_t length = 0;
        if (first < 0x80U) {
            codepoint = first;
            length = 1;
        } else if ((first & 0xE0U) == 0xC0U) {
            codepoint = first & 0x1FU;
            length = 2;
        } else if ((first & 0xF0U) == 0xE0U) {
            codepoint = first & 0x0FU;
            length = 3;
        } else if ((first & 0xF8U) == 0xF0U) {
            codepoint = first & 0x07U;
            length = 4;
        } else {
            ++index;
            continue;
        }
        if (index + length > text.size()) {
            ++index;
            continue;
        }
        bool valid = true;
        for (std::size_t offset = 1; offset < length; ++offset) {
            const unsigned char continuation = static_cast<unsigned char>(text[index + offset]);
            if ((continuation & 0xC0U) != 0x80U) {
                valid = false;
                break;
            }
            codepoint = (codepoint << 6) | (continuation & 0x3FU);
        }
        const int minimum = length == 1 ? 0 : (length == 2 ? 0x80 : (length == 3 ? 0x800 : 0x10000));
        if (valid && codepoint >= minimum && codepoint <= 0x10FFFF &&
            (codepoint < 0xD800 || codepoint > 0xDFFF)) {
            codepoints.insert(codepoint);
            index += length;
        } else {
            ++index;
        }
    }
}

std::set<int> BuildRequiredCodepoints() {
    std::set<int> codepoints;
    for (int codepoint = 0x20; codepoint <= 0x7E; ++codepoint) codepoints.insert(codepoint);

    // Exact non-ASCII text used by the UI screens (deduplicated codepoints).
    const std::string uiText =
        u8"\u00D7\u2014\u2026\u3001\u3002\u4E00\u4E0A\u4E0D\u4E26\u4E2D\u4E3B\u4E45\u4E8B\u4EA1\u4EBA\u4ED8\u4EE5\u4EF6\u4EFB\u4F4D\u4FDD\u4FEE\u500B\u5099\u50B7\u50C5\u5132\u5149\u5165\u5168\u51FA\u5229\u522A\u5230\u5236\u524D\u5269\u529B\u529F\u52A0\u52D5\u52D9\u52DD\u52F5\u5305\u5316\u5323\u5340\u5347\u5361\u53D6\u53EA\u53EF\u5408\u542B\u547D\u54C1\u54E1\u552E"
        u8"\u5546\u555F\u5668\u56DE\u57F7\u5806\u5831\u589E\u58D3\u591A\u5929\u5931\u59CB\u5B57\u5B58\u5B89\u5B8C\u5B98\u5B9A\u5BB3\u5C11\u5C1A\u5C4B\u5DF2\u5E02\u5E97\u5EA6\u5EAB\u5EFA\u5F0F\u5F35\u5F37\u5F48\u5F8C\u5F97\u5FA9\u5FC3\u5FC5\u5FEB\u614B\u6210\u6216\u6230\u6240\u624B\u6253\u627E\u62BD\u6307\u63A2\u63D2\u63DB\u63EE\u63F4\u64C1\u64C7\u64CA\u64CB\u653B\u653E\u6548\u6557\u6574\u6575\u6578\u6583\u6587\u6599\u65B0\u65B9\u65E5\u6642\u66B4\u6700\u6703\u6709\u672A\u672C\u675F\u677F\u67B6\u683C\u68B0\u68C4\u69B4\u69CD\u6A5F\u6A94\u6AA2\u6B04\u6B21\u6B62\u6B64\u6B66\u6B78\u6BCD\u6BCF\u6C38\u6C92\u6D41\u6D88\u6E2C"
        u8"\u6EFF\u6F70\u706B\u7070\u7121\u724C\u7279\u72C0\u72FC\u734E\u7372\u73FE\u751F\u7528\u7532\u7559\u756B\u7642\u767C\u7684\u7686\u76EE\u76F2\u77E5\u7834\u78BA\u793A\u79A6\u79FB\u7A7A\u7ACB\u7B97\u7BC0\u7C21\u7CBE\u7D1A\u7D22\u7D2E\u7D42\u7D44\u7D50\u7D66\u7D93\u7DDA\u7E7C\u7E8C\u7F44\u7F6E\u8017\u80CC\u80FD\u81F3\u81F4\u8207\u82F1\u83C1\u84C4\u85E5\u8840\u884C\u8853\u88AB\u88DC\u88DD\u8907\u8996\u8A66\u8A8C\u8A8D\u8ACB\u8B77\u8CA8\u8CBB\u8CC7\u8CE6\u8D70\u8D77\u8DEF\u8DF3\u8ECD\u8F09\u8F38\u8FD1\u8FD4\u901F\u9032\u904E\u9063\u9078\u907F\u914D\u91AB\u91CD\u91D1\u9322\u9583\u9589\u958B\u95DC\u9632\u9650\u9663\u9664\u968A\u96A8\u96E2\u96F6\u975C\u9762\u97F3\u9805\u9808\u986F\u990A\u9A57\u9B25\u9DF9\u9ED1\u9EDE\uFF01\uFF08\uFF09\uFF0C\uFF1A\uFF1B";
    AppendUtf8Codepoints(uiText, codepoints);
    AppendUtf8Codepoints(u8"雙擊進入目標模式直接點擊敵人選擇目標施放於自己全體敵方傷害治療護甲彈藥不足雙擊卡牌",
                         codepoints);

    for (const ClassDef& value : GetClassDefs()) {
        AppendUtf8Codepoints(value.name, codepoints);
        AppendUtf8Codepoints(value.description, codepoints);
        AppendUtf8Codepoints(value.initialWeaponId, codepoints);
        for (const std::string& id : value.starterCardIds) AppendUtf8Codepoints(id, codepoints);
    }
    for (const CardDef& value : GetCardDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
        AppendUtf8Codepoints(value.description, codepoints);
        AppendUtf8Codepoints(value.upgrade.description, codepoints);
    }
    for (const WeaponDef& value : GetWeaponDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
    }
    for (const ArmorDef& value : GetArmorDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
    }
    for (const AccessoryDef& value : GetAccessoryDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
        AppendUtf8Codepoints(value.description, codepoints);
    }
    for (const ConsumableDef& value : GetConsumableDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
        AppendUtf8Codepoints(value.description, codepoints);
    }
    for (const EnemyDef& value : GetEnemyDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
        for (const EnemyIntent& intent : value.pattern) AppendUtf8Codepoints(intent.label, codepoints);
    }
    for (const PerkDef& value : GetPerkDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.name, codepoints);
        AppendUtf8Codepoints(value.description, codepoints);
    }
    for (const EventDef& value : GetEventDefs()) {
        AppendUtf8Codepoints(value.id, codepoints);
        AppendUtf8Codepoints(value.title, codepoints);
        AppendUtf8Codepoints(value.narrative, codepoints);
        for (const EventOption& option : value.options) {
            AppendUtf8Codepoints(option.label, codepoints);
            AppendUtf8Codepoints(option.resultHint, codepoints);
            AppendUtf8Codepoints(option.rewardCardId, codepoints);
        }
    }
    return codepoints;
}

std::vector<int> BuildCommonCodepoints() {
    std::set<int> codepoints = BuildRequiredCodepoints();
    for (int codepoint = 0x3000; codepoint <= 0x303F; ++codepoint) codepoints.insert(codepoint);
    for (int codepoint = 0xFF00; codepoint <= 0xFFEF; ++codepoint) codepoints.insert(codepoint);
    return {codepoints.begin(), codepoints.end()};
}

bool HasRequiredGlyphs(const Font& font, const std::set<int>& codepoints) {
    if (font.glyphs == nullptr || font.glyphCount <= 0) return false;
    for (const int codepoint : codepoints) {
        const int glyphIndex = GetGlyphIndex(font, codepoint);
        if (glyphIndex < 0 || glyphIndex >= font.glyphCount ||
            font.glyphs[glyphIndex].value != codepoint) return false;
    }
    return true;
}

} // namespace

bool InitializeRenderer(int fontSize) {
    if (gFontLoaded) return true;
    if (fontSize < 8 || fontSize > 96) fontSize = 24;
    if (!IsWindowReady()) {
        gFont = GetFontDefault();
        std::cerr << "[FONT] Load skipped: raylib window/OpenGL context is not ready.\n";
        return false;
    }

    const std::vector<int> codepoints = BuildCommonCodepoints();
    const std::set<int> requiredCodepoints = BuildRequiredCodepoints();
    const std::vector<std::string> candidates = {
        "C:/Windows/Fonts/msjh.ttc",
        "C:/Windows/Fonts/msyh.ttc",
        "C:/Windows/Fonts/mingliu.ttc",
        "C:/Windows/Fonts/kaiu.ttf"
    };
    const unsigned int defaultTextureId = GetFontDefault().texture.id;
    for (const std::string& path : candidates) {
        int dataSize = 0;
        unsigned char* data = LoadFileData(path.c_str(), &dataSize);
        if (data == nullptr || dataSize <= 0) {
            if (data != nullptr) UnloadFileData(data);
            continue;
        }

        std::vector<unsigned char> extractedTtf;
        const unsigned char* fontBytes = data;
        int fontByteCount = dataSize;
        if (dataSize >= 4 && std::string(reinterpret_cast<const char*>(data), 4U) == "ttcf") {
            if (!ExtractFirstTtcFace(data, static_cast<std::size_t>(dataSize), extractedTtf)) {
                std::cerr << "[FONT] Could not extract face 0 from " << path << '\n';
                UnloadFileData(data);
                continue;
            }
            fontBytes = extractedTtf.data();
            fontByteCount = static_cast<int>(extractedTtf.size());
        }

        Font candidate = LoadFontFromMemory(".ttf", fontBytes, fontByteCount, fontSize,
                                            codepoints.data(), static_cast<int>(codepoints.size()));
        UnloadFileData(data);
        if (candidate.texture.id != 0 && HasRequiredGlyphs(candidate, requiredCodepoints)) {
            gFont = candidate;
            gFontLoaded = true;
            SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
            std::cout << "[FONT] Loaded " << path << " glyphs=" << gFont.glyphCount
                      << " texture.id=" << gFont.texture.id << std::endl;
            return true;
        }
        if (candidate.texture.id != 0 && candidate.texture.id != defaultTextureId) {
            UnloadFont(candidate);
        }
    }

    gFont = GetFontDefault();
    gFontLoaded = false;
    std::cerr << "[FONT] Failed to load a CJK font; required glyphs="
              << requiredCodepoints.size() << ", texture.id=" << gFont.texture.id
              << "; using raylib default font.\n";
    return false;
}

void ShutdownRenderer() {
    if (gFontLoaded) UnloadFont(gFont);
    gFont = {};
    gFontLoaded = false;
}

const Font& RendererFont() {
    if (gFontLoaded) return gFont;
    static Font fallback = GetFontDefault();
    return fallback;
}

void DrawTacticalBackground() {
    const float width = static_cast<float>(GetScreenWidth());
    const float height = static_cast<float>(GetScreenHeight());
    DrawRectangleGradientV(0, 0, static_cast<int>(width), static_cast<int>(height),
                           Color{7, 12, 18, 255}, Color{13, 22, 29, 255});
    const Color grid = {63, 112, 132, 22};
    for (float x = 30.0f; x < width; x += 48.0f) {
        DrawLineEx({x, 0.0f}, {x, height}, 1.0f, grid);
    }
    for (float y = 28.0f; y < height; y += 48.0f) {
        DrawLineEx({0.0f, y}, {width, y}, 1.0f, grid);
    }
    DrawRectangleGradientH(0, 0, static_cast<int>(width), 4,
                           Theme::Green, Fade(Theme::Cyan, 0.35f));
    DrawCircleLines(static_cast<int>(width - 72.0f), 74, 42.0f,
                    Color{72, 131, 147, 30});
    DrawCircleLines(static_cast<int>(width - 72.0f), 74, 26.0f,
                    Color{72, 131, 147, 24});
}

void DrawPanel(Rectangle bounds, bool highlighted) {
    const float roundness = 0.06f;
    DrawRectangleRounded({bounds.x + 2.0f, bounds.y + 3.0f, bounds.width, bounds.height},
                         roundness, 6, Color{0, 0, 0, 72});
    DrawRectangleRounded(bounds, roundness, 6, highlighted ? Theme::PanelRaised : Theme::Panel);
    DrawRectangleRec({bounds.x + 5.0f, bounds.y + 1.0f, std::max(0.0f, bounds.width - 10.0f), 2.0f},
                     highlighted ? Theme::Green : Color{56, 189, 248, 64});
    DrawRectangleRoundedLinesEx(bounds, roundness, 6, highlighted ? 1.6f : 1.0f,
                                highlighted ? Theme::Cyan : Theme::Border);
}

bool DrawButton(Rectangle bounds, const char* label, bool enabled) {
    const bool hovered = enabled && HitboxHovered(bounds);
    const Color fill = !enabled ? Theme::Panel
        : (hovered ? Theme::PanelRaised : Theme::Panel);
    DrawRectangleRounded({bounds.x + 1.0f, bounds.y + 2.0f, bounds.width, bounds.height},
                         0.1f, 6, Color{0, 0, 0, 90});
    DrawRectangleRounded(bounds, 0.1f, 6, fill);
    DrawRectangleRoundedLinesEx(bounds, 0.1f, 6, hovered ? 2.0f : 1.0f,
                         !enabled ? Theme::Border : (hovered ? Theme::Green : Theme::Border));

    if (label != nullptr) {
        const Font& font = RendererFont();
        const float fontSize = static_cast<float>(font.baseSize > 0 ? font.baseSize : 20);
        const Vector2 textSize = MeasureTextEx(font, label, fontSize, 1.0f);
        const Vector2 position = {
            bounds.x + (bounds.width - textSize.x) * 0.5f,
            bounds.y + (bounds.height - textSize.y) * 0.5f
        };
        DrawTextEx(font, label, position, fontSize, 1.0f,
                   enabled ? Theme::Text : Theme::MutedText);
    }
    const bool clicked = hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
    if (clicked) Sound::play(SoundEvent::UiClick);
    return clicked;
}

void DrawHealthArmorBar(Rectangle bounds, int hp, int maxHp, int armor, int maxArmor) {
    DrawRectangleRec(bounds, Theme::PanelRaised);
    const float hpRatio = maxHp > 0 ? std::clamp(static_cast<float>(hp) / maxHp, 0.0f, 1.0f) : 0.0f;
    const float armorRatio = maxArmor > 0 ? std::clamp(static_cast<float>(armor) / maxArmor, 0.0f, 1.0f) : 0.0f;
    const float gap = 3.0f;
    const float halfHeight = std::max(1.0f, (bounds.height - gap) * 0.5f);
    Rectangle hpBar{bounds.x, bounds.y, bounds.width * hpRatio, halfHeight};
    Rectangle armorBar{bounds.x, bounds.y + halfHeight + gap,
                       bounds.width * armorRatio, halfHeight};
    if (hpBar.width > 0.0f) DrawRectangleRec(hpBar, hpRatio <= 0.25f ? Theme::Red : Theme::Green);
    if (armorBar.width > 0.0f) DrawRectangleRec(armorBar, Theme::Cyan);
    DrawRectangleLinesEx(bounds, 1.0f, Theme::Border);
}

void DrawNodeIcon(NodeType type, Vector2 center, float size, Color tint) {
    const float half = size * 0.5f;
    switch (type) {
        case NodeType::Combat:
            DrawCircleLines(static_cast<int>(center.x), static_cast<int>(center.y), half * 0.72f, tint);
            DrawCircleV(center, std::max(1.0f, size * 0.08f), tint);
            DrawLineEx({center.x - half, center.y}, {center.x + half, center.y}, 2.0f, tint);
            DrawLineEx({center.x, center.y - half}, {center.x, center.y + half}, 2.0f, tint);
            break;
        case NodeType::Elite: {
            const Vector2 points[4] = {{center.x, center.y - half}, {center.x + half, center.y},
                                       {center.x, center.y + half}, {center.x - half, center.y}};
            DrawTriangle(points[0], points[3], points[1], tint);
            DrawTriangle(points[2], points[1], points[3], tint);
            break;
        }
        case NodeType::Event:
            DrawCircleV(center, half, tint);
            DrawTextEx(RendererFont(), "!", {center.x - size * 0.12f, center.y - size * 0.39f},
                       size * 0.78f, 1.0f, Theme::Background);
            break;
        case NodeType::Shop:
            DrawRectangleRec({center.x - half * 0.8f, center.y - half * 0.45f,
                              size * 0.8f, size * 0.85f}, tint);
            DrawRectangleRec({center.x - half, center.y - half * 0.8f,
                              size, size * 0.28f}, tint);
            DrawLineEx({center.x - half * 0.35f, center.y + half * 0.4f},
                       {center.x - half * 0.35f, center.y - half * 0.2f}, 2.0f, Theme::Background);
            break;
        case NodeType::Safehouse:
            DrawRectangleRec({center.x - half * 0.8f, center.y - half * 0.45f,
                              size * 0.8f, size * 0.85f}, tint);
            DrawTriangle({center.x - half, center.y - half * 0.4f},
                         {center.x + half, center.y - half * 0.4f},
                         {center.x, center.y - half}, tint);
            DrawRectangleRec({center.x - size * 0.1f, center.y + size * 0.05f,
                              size * 0.2f, size * 0.35f}, Theme::Background);
            break;
        case NodeType::Boss:
            for (int i = 0; i < 8; ++i) {
                const float angle = static_cast<float>(i) * 0.78539816339f;
                const float inner = half * 0.3f;
                const Vector2 start{center.x + std::cos(angle) * inner,
                                    center.y + std::sin(angle) * inner};
                const Vector2 end{center.x + std::cos(angle) * half,
                                  center.y + std::sin(angle) * half};
                DrawLineEx(start, end, 2.0f, tint);
            }
            DrawCircleV(center, half * 0.28f, tint);
            break;
    }
}

void SetHitboxInputOffset(Vector2 offset) {
    gHitboxInputOffset = offset;
}

void SetHitboxInputEnabled(bool enabled) {
    gHitboxInputEnabled = enabled;
}

bool HitboxInputEnabled() {
    return gHitboxInputEnabled;
}

Vector2 HitboxMousePosition() {
    const Vector2 mouse = GetMousePosition();
    return {mouse.x + gHitboxInputOffset.x, mouse.y + gHitboxInputOffset.y};
}

bool HitboxContains(Rectangle bounds, Vector2 point) {
    return gHitboxInputEnabled && CheckCollisionPointRec(point, bounds);
}

bool HitboxHovered(Rectangle bounds) {
    return HitboxContains(bounds, HitboxMousePosition());
}

bool HitboxClicked(Rectangle bounds, int mouseButton) {
    return HitboxHovered(bounds) && IsMouseButtonPressed(mouseButton);
}

void triggerScreenShake(float intensity, float duration) {
    if (!std::isfinite(intensity) || !std::isfinite(duration) || intensity <= 0.0f || duration <= 0.0f) return;
    gShakeIntensity = std::clamp(std::max(gShakeIntensity, intensity), 0.0f, 40.0f);
    gShakeDuration = std::max(gShakeDuration, duration);
    gShakeElapsed = 0.0f;
}

void triggerHitFlash(Rectangle area, float duration) {
    if (!std::isfinite(duration) || duration <= 0.0f) return;
    if (gHitFlashes.size() >= 64U) gHitFlashes.erase(gHitFlashes.begin());
    gHitFlashes.push_back({area, 0.0f, duration});
}

void triggerMuzzleFlash(Vector2 start, Vector2 target, float duration) {
    if (!std::isfinite(duration) || duration <= 0.0f) return;
    if (gMuzzleFlashes.size() >= 64U) gMuzzleFlashes.erase(gMuzzleFlashes.begin());
    gMuzzleFlashes.push_back({start, target, 0.0f, duration});
}

void addFloatingText(const std::string& text, Vector2 position, FloatingTextType type) {
    if (text.empty()) return;
    if (gFloatingTexts.size() >= 128U) gFloatingTexts.erase(gFloatingTexts.begin());
    gFloatingTexts.push_back({text, position, type, 0.0f, type == FloatingTextType::Critical ? 1.05f : 0.9f});
}

Vector2 getShakeOffset() {
    if (gShakeDuration <= 0.0f || gShakeElapsed >= gShakeDuration) return {0.0f, 0.0f};
    const float remaining = std::clamp(1.0f - gShakeElapsed / gShakeDuration, 0.0f, 1.0f);
    const float envelope = remaining * remaining;
    const float time = gShakeElapsed * 57.0f;
    return {std::sin(time * 1.73f) * gShakeIntensity * envelope,
            std::cos(time * 2.11f) * gShakeIntensity * envelope};
}

void updateFX(float dt) {
    if (!std::isfinite(dt) || dt < 0.0f) dt = 0.0f;
    dt = std::min(dt, 0.25f);
    if (gShakeDuration > 0.0f) {
        gShakeElapsed += dt;
        if (gShakeElapsed >= gShakeDuration) {
            gShakeElapsed = 0.0f;
            gShakeDuration = 0.0f;
            gShakeIntensity = 0.0f;
        }
    }
    for (TimedRectangle& flash : gHitFlashes) flash.elapsed += dt;
    for (TimedStreak& streak : gMuzzleFlashes) streak.elapsed += dt;
    for (FloatingText& floating : gFloatingTexts) floating.elapsed += dt;
    gHitFlashes.erase(std::remove_if(gHitFlashes.begin(), gHitFlashes.end(),
        [](const TimedRectangle& flash) { return flash.elapsed >= flash.duration; }), gHitFlashes.end());
    gMuzzleFlashes.erase(std::remove_if(gMuzzleFlashes.begin(), gMuzzleFlashes.end(),
        [](const TimedStreak& streak) { return streak.elapsed >= streak.duration; }), gMuzzleFlashes.end());
    gFloatingTexts.erase(std::remove_if(gFloatingTexts.begin(), gFloatingTexts.end(),
        [](const FloatingText& floating) { return floating.elapsed >= floating.duration; }), gFloatingTexts.end());
}

void drawFX() {
    for (const TimedRectangle& flash : gHitFlashes) {
        const float progress = std::clamp(flash.elapsed / flash.duration, 0.0f, 1.0f);
        DrawRectangleRec(flash.bounds, Fade(Theme::Red, (1.0f - progress) * 0.48f));
    }

    for (const TimedStreak& streak : gMuzzleFlashes) {
        const float progress = std::clamp(streak.elapsed / streak.duration, 0.0f, 1.0f);
        const float alpha = 1.0f - progress;
        DrawLineEx(streak.start, streak.target, 6.0f * alpha, Fade(Theme::Amber, alpha));
        DrawLineEx(streak.start, streak.target, 2.0f * alpha, Fade(WHITE, alpha));
        DrawCircleV(streak.target, 3.0f * alpha, Fade(WHITE, alpha));
    }

    for (const FloatingText& floating : gFloatingTexts) {
        const float progress = std::clamp(floating.elapsed / floating.duration, 0.0f, 1.0f);
        Color color = Theme::Red;
        float size = 21.0f;
        switch (floating.type) {
            case FloatingTextType::Damage: color = Theme::Red; break;
            case FloatingTextType::Critical: color = Theme::Amber; size = 28.0f; break;
            case FloatingTextType::Block: color = Theme::Cyan; break;
            case FloatingTextType::Heal: color = Theme::Green; break;
        }
        const float rise = EaseOutCubic(progress) * 48.0f;
        const Vector2 position{floating.position.x, floating.position.y - rise};
        DrawTextEx(RendererFont(), floating.text.c_str(), position, size, 1.0f,
                   Fade(color, 1.0f - progress));
    }
}

float Lerp(float start, float end, float amount) {
    return start + (end - start) * std::clamp(amount, 0.0f, 1.0f);
}

float EaseOutCubic(float amount) {
    const float t = std::clamp(amount, 0.0f, 1.0f);
    const float inverse = 1.0f - t;
    return 1.0f - inverse * inverse * inverse;
}

float EaseInOutCubic(float amount) {
    const float t = std::clamp(amount, 0.0f, 1.0f);
    return t < 0.5f ? 4.0f * t * t * t
                    : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) * 0.5f;
}

} // namespace pz
