#include "ui/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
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

std::vector<int> BuildCommonCodepoints() {
    std::vector<int> codepoints;
    for (int codepoint = 32; codepoint <= 126; ++codepoint) codepoints.push_back(codepoint);

    // Frequently used Traditional Chinese UI/game vocabulary and punctuation.
    const std::string common = u8"　，。！？；：「」『』（）【】《》、…—～＃％＋－×÷＝／\n"
        u8"灰狼特遣隊零號協議返回開始繼續新遊戲設定音量靜音確定取消退出離開"
        u8"戰鬥菁英事件商店安全屋頭目首領地圖路線節點第層已完成未探索選擇"
        u8"生命護甲血量彈藥金錢等級經驗值武器裝備配件消耗品技能卡牌抽牌回合"
        u8"攻擊防禦戰術敵人玩家傷害治療獎勵失敗勝利任務進度存檔讀取載入保存"
        u8"突擊兵狙擊手重裝工兵幽靈種子重新生成繼續遊戲音效主選單確認返回"
        u8"普通困難稀有傳奇快速射擊裝填閃避流血壓制致盲破甲蓄力防守行動點"
        u8"一三上下不並中久也了亡交介仍他付令以伏但位低佔作你使供俘修個倒偵"
        u8"僅像儲光內兩具冒分列刪刮到前剩創劑功加勢包化匣區升危即友反受只叫"
        u8"召可名含告呼員售啟喚因在均型埋執報場塞墜增外多夜大天套奮威字學官"
        u8"宣容密察實封將專尋對少尚屏巡市帶幕干庫廢延建式張強影待後得從復心"
        u8"必急恢息情應或截所打批找拆拒拔招拾持指挑捉捕掃排接推掩提插換握揮"
        u8"援損搜撼擁擅擬擾攝支收放救散整數斃文料斷方施明易時暴更替最會本材"
        u8"束板析果架栓校核格條械棄榴槍標模機檢欄次止正此步歸殘段毀母每永池"
        u8"決沒況法注活清測準滾滿潰火炸為無煙爆牆片物狀獲率珀現琥瓦瓷用由留"
        u8"畫發百的皆盡直盾瞄知短礫示神移穩穿窗立站算管箱築簡精約紅素紮終組"
        u8"結絕絡給編練罄置署翻者聯肺背脅腎腺臨自至與興色荒著藏處衛衝衡表被"
        u8"裂補裡複襲視觀解觸訊訓記試調請讓負貨責費資賓賦走起足距跳車軍較輕"
        u8"輯輸近送造連遇過道遭邏部醫野鋒長門閉間關附降限陣除陶障隨險隱雙雷"
        u8"電震霧霰青面項須預頻額顯養骸體高鷹黑"
        u8"商店安全屋Boss START BOSS HP ARMOR READY PROTOCOL ZERO";

    for (std::size_t i = 0; i < common.size();) {
        const unsigned char first = static_cast<unsigned char>(common[i]);
        int codepoint = 0;
        std::size_t length = 1;
        if ((first & 0x80U) == 0) {
            codepoint = first;
        } else if ((first & 0xE0U) == 0xC0U && i + 1 < common.size()) {
            codepoint = first & 0x1FU;
            length = 2;
        } else if ((first & 0xF0U) == 0xE0U && i + 2 < common.size()) {
            codepoint = first & 0x0FU;
            length = 3;
        } else if ((first & 0xF8U) == 0xF0U && i + 3 < common.size()) {
            codepoint = first & 0x07U;
            length = 4;
        } else {
            ++i;
            continue;
        }
        if (length > 1) {
            for (std::size_t j = 1; j < length; ++j) {
                codepoint = (codepoint << 6) | (static_cast<unsigned char>(common[i + j]) & 0x3F);
            }
        }
        codepoints.push_back(codepoint);
        i += length;
    }

    std::sort(codepoints.begin(), codepoints.end());
    codepoints.erase(std::unique(codepoints.begin(), codepoints.end()), codepoints.end());
    return codepoints;
}

} // namespace

bool InitializeRenderer(int fontSize) {
    if (gFontLoaded) return true;
    if (fontSize < 8 || fontSize > 96) fontSize = 24;

    std::vector<int> codepoints = BuildCommonCodepoints();
    const std::vector<std::string> candidates = {
        "assets/fonts/msjh.ttc",
        "C:/Windows/Fonts/msjh.ttc",
        "C:/Windows/Fonts/msjhbd.ttc"
    };
    for (const std::string& path : candidates) {
        std::error_code error;
        if (!std::filesystem::exists(path, error) || error) continue;
        gFont = LoadFontEx(path.c_str(), fontSize, codepoints.data(),
                           static_cast<int>(codepoints.size()));
        if (gFont.texture.id != 0) {
            gFontLoaded = true;
            SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
            return true;
        }
    }
    gFont = GetFontDefault();
    gFontLoaded = false;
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

void DrawPanel(Rectangle bounds, bool highlighted) {
    DrawRectangleRec(bounds, highlighted ? Theme::PanelRaised : Theme::Panel);
    DrawRectangleLinesEx(bounds, 1.0f, highlighted ? Theme::Cyan : Theme::Border);
}

bool DrawButton(Rectangle bounds, const char* label, bool enabled) {
    const bool hovered = enabled && HitboxHovered(bounds);
    const Color fill = !enabled ? Theme::Panel
        : (hovered ? Theme::PanelRaised : Theme::Panel);
    DrawRectangleRec(bounds, fill);
    DrawRectangleLinesEx(bounds, hovered ? 2.0f : 1.0f,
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
    return hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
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
            DrawTextEx(GetFontDefault(), "!", {center.x - size * 0.12f, center.y - size * 0.39f},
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

bool HitboxContains(Rectangle bounds, Vector2 point) {
    return CheckCollisionPointRec(point, bounds);
}

bool HitboxHovered(Rectangle bounds) {
    return HitboxContains(bounds, GetMousePosition());
}

bool HitboxClicked(Rectangle bounds, int mouseButton) {
    return HitboxHovered(bounds) && IsMouseButtonPressed(mouseButton);
}

} // namespace pz
