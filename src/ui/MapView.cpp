#include "ui/MapView.hpp"

#include "engine/DagMap.hpp"
#include "engine/Sound.hpp"
#include "ui/Renderer.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace pz {
namespace {

struct PlacedNode {
    const MapNode* node = nullptr;
    Vector2 center{};
};

Color WithAlpha(Color color, unsigned char alpha) {
    color.a = alpha;
    return color;
}

const char* NodeName(NodeType type) {
    switch (type) {
        case NodeType::Combat: return u8"戰鬥";
        case NodeType::Elite: return u8"菁英";
        case NodeType::Event: return u8"事件";
        case NodeType::Shop: return u8"商店";
        case NodeType::Safehouse: return u8"安全屋";
        case NodeType::Boss: return "BOSS";
    }
    return "UNKNOWN";
}

Color NodeColor(NodeType type) {
    switch (type) {
        case NodeType::Combat: return Theme::Cyan;
        case NodeType::Elite: return Theme::Red;
        case NodeType::Event: return Theme::Amber;
        case NodeType::Shop: return {196, 146, 255, 255};
        case NodeType::Safehouse: return Theme::Green;
        case NodeType::Boss: return {255, 104, 85, 255};
    }
    return Theme::MutedText;
}

void DrawLabel(const std::string& text, Vector2 position, float size, Color tint) {
    DrawTextEx(RendererFont(), text.c_str(), position, size, 1.0f, tint);
}

} // namespace

int DrawMapView(const DagMapData& map) {
    const float screenWidth = static_cast<float>(GetScreenWidth());
    const float screenHeight = static_cast<float>(GetScreenHeight());
    const Rectangle bounds{20.0f, 98.0f, screenWidth - 40.0f, screenHeight - 116.0f};
    DrawPanel(bounds);

    DrawLabel(u8"戰區路線 // DAG", {bounds.x + 22.0f, bounds.y + 13.0f}, 22.0f, Theme::Text);
    DrawLabel(TextFormat("%d ROUTE SEGMENTS  |  START > BOSS",
                         std::max(0, map.layerCount - 1)),
              {bounds.x + 265.0f, bounds.y + 18.0f}, 16.0f, Theme::MutedText);

    if (map.layerCount <= 0 || map.nodes.empty()) {
        DrawLabel(u8"目前沒有可顯示的路線資料。", {bounds.x + 30.0f, bounds.y + 90.0f},
                  22.0f, Theme::MutedText);
        return -1;
    }

    const int layerCount = map.layerCount;
    std::vector<std::vector<const MapNode*>> layers(static_cast<std::size_t>(layerCount));
    for (const MapNode& node : map.nodes) {
        if (node.layer >= 0 && node.layer < layerCount) {
            layers[static_cast<std::size_t>(node.layer)].push_back(&node);
        }
    }
    for (auto& layer : layers) {
        std::sort(layer.begin(), layer.end(), [](const MapNode* left, const MapNode* right) {
            return left->col < right->col;
        });
    }

    const float plotLeft = bounds.x + 100.0f;
    const float plotRight = bounds.x + bounds.width - 74.0f;
    const float plotTop = bounds.y + 72.0f;
    const float plotBottom = bounds.y + bounds.height - 133.0f;
    const float layerSpan = std::max(0.0f, plotBottom - plotTop);
    const float denominator = static_cast<float>(std::max(1, layerCount - 1));

    std::vector<PlacedNode> placed;
    placed.reserve(map.nodes.size());
    for (int layerIndex = 0; layerIndex < layerCount; ++layerIndex) {
        const auto& layer = layers[static_cast<std::size_t>(layerIndex)];
        const float y = plotTop + layerSpan * static_cast<float>(layerIndex) / denominator;
        const float rowWidth = plotRight - plotLeft;
        for (std::size_t index = 0; index < layer.size(); ++index) {
            const float slot = static_cast<float>(index + 1U) /
                               static_cast<float>(layer.size() + 1U);
            placed.push_back({layer[index], {plotLeft + rowWidth * slot, y}});
        }

        std::string layerLabel;
        if (layerIndex == 0) layerLabel = "START";
        else if (layerIndex == layerCount - 1) layerLabel = "BOSS";
        else layerLabel = "L" + (layerIndex < 10 ? std::string("0") : std::string()) +
                          std::to_string(layerIndex);
        DrawLabel(layerLabel, {bounds.x + 25.0f, y - 9.0f}, 15.0f,
                  (layerIndex == 0 || layerIndex == layerCount - 1)
                      ? Theme::Amber : Theme::MutedText);
        DrawLineEx({plotLeft - 20.0f, y}, {plotRight + 20.0f, y}, 1.0f,
                   WithAlpha(Theme::Border, 85));
    }

    const MapNode* current = FindMapNode(map, map.currentNodeId);
    const bool mayAdvance = current != nullptr && current->cleared;
    std::vector<int> availableIds;
    if (mayAdvance) availableIds = current->nextNodeIds;

    for (const PlacedNode& source : placed) {
        if (source.node == nullptr) continue;
        for (int nextId : source.node->nextNodeIds) {
            const auto target = std::find_if(placed.begin(), placed.end(), [nextId](const PlacedNode& item) {
                return item.node != nullptr && item.node->id == nextId;
            });
            if (target == placed.end()) continue;

            const bool traveled = source.node->visited && source.node->cleared && target->node->visited;
            const bool available = mayAdvance && source.node->id == map.currentNodeId &&
                std::find(availableIds.begin(), availableIds.end(), nextId) != availableIds.end();
            const Color tint = traveled ? WithAlpha(Theme::Green, 220)
                : (available ? WithAlpha(Theme::Amber, 210) : WithAlpha(Theme::Border, 115));
            DrawLineEx(source.center, target->center, traveled || available ? 2.5f : 1.5f, tint);
        }
    }

    const Vector2 mouse = HitboxMousePosition();
    int hoveredNodeId = -1;
    int selectedNodeId = -1;
    const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(GetTime()) * 4.0f);
    for (const PlacedNode& item : placed) {
        if (item.node == nullptr) continue;
        const MapNode& node = *item.node;
        const bool isCurrent = node.id == map.currentNodeId;
        const bool isAvailable = mayAdvance &&
            std::find(availableIds.begin(), availableIds.end(), node.id) != availableIds.end() &&
            !node.visited;
        const Rectangle hitbox{item.center.x - 19.0f, item.center.y - 19.0f, 38.0f, 38.0f};
        const bool hovered = HitboxHovered(hitbox);
        const bool clickable = isAvailable;
        if (hovered) hoveredNodeId = node.id;

        Color tint = NodeColor(node.type);
        if (node.visited && !isCurrent) tint = WithAlpha(tint, 155);
        else if (!isCurrent && !isAvailable) tint = WithAlpha(Theme::MutedText, 95);
        else if (isAvailable) tint = Theme::Amber;

        const float iconSize = isCurrent ? 32.0f : 26.0f;
        if (isCurrent) {
            const float ringRadius = 21.0f + pulse * 4.0f;
            DrawCircleLines(static_cast<int>(item.center.x), static_cast<int>(item.center.y),
                            ringRadius, WithAlpha(Theme::Cyan, 100 + static_cast<unsigned char>(pulse * 120.0f)));
            DrawRectangleLinesEx({item.center.x - 23.0f, item.center.y - 23.0f, 46.0f, 46.0f},
                                 1.5f, Theme::Cyan);
        }
        if (hovered && clickable) {
            DrawCircleV(item.center, 21.0f, WithAlpha(Theme::Amber, 35));
        }
        DrawNodeIcon(node.type, item.center, iconSize, tint);
        if (hovered && clickable && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            Sound::play(SoundEvent::UiClick);
            selectedNodeId = node.id;
        }
    }

    const float legendY = bounds.y + bounds.height - 104.0f;
    DrawLineEx({bounds.x + 20.0f, legendY - 12.0f},
               {bounds.x + bounds.width - 20.0f, legendY - 12.0f}, 1.0f, Theme::Border);
    const NodeType legendTypes[] = {NodeType::Combat, NodeType::Elite, NodeType::Event,
                                    NodeType::Shop, NodeType::Safehouse, NodeType::Boss};
    const float legendColumnWidth = (bounds.width - 40.0f) / 6.0f;
    for (int index = 0; index < 6; ++index) {
        const float x = bounds.x + 26.0f + static_cast<float>(index) * legendColumnWidth;
        const Vector2 center{x + 13.0f, legendY + 27.0f};
        DrawNodeIcon(legendTypes[index], center, 18.0f, NodeColor(legendTypes[index]));
        DrawLabel(NodeName(legendTypes[index]), {x + 29.0f, legendY + 19.0f}, 15.0f,
                  Theme::MutedText);
    }
    DrawLineEx({bounds.x + 24.0f, legendY + 58.0f}, {bounds.x + 55.0f, legendY + 58.0f},
               2.5f, Theme::Green);
    DrawLabel(u8"已走路線", {bounds.x + 61.0f, legendY + 50.0f}, 14.0f, Theme::MutedText);
    DrawLineEx({bounds.x + 177.0f, legendY + 58.0f}, {bounds.x + 208.0f, legendY + 58.0f},
               2.5f, Theme::Amber);
    DrawLabel(u8"可選路線", {bounds.x + 214.0f, legendY + 50.0f}, 14.0f, Theme::MutedText);
    DrawRectangleLinesEx({bounds.x + 332.0f, legendY + 47.0f, 22.0f, 22.0f}, 1.5f, Theme::Cyan);
    DrawLabel(u8"目前位置", {bounds.x + 361.0f, legendY + 50.0f}, 14.0f, Theme::MutedText);

    if (hoveredNodeId >= 0) {
        const MapNode* hovered = FindMapNode(map, hoveredNodeId);
        if (hovered != nullptr) {
            const bool available = mayAdvance &&
                std::find(availableIds.begin(), availableIds.end(), hoveredNodeId) != availableIds.end() &&
                !hovered->visited;
            const std::string text = std::string(NodeName(hovered->type)) + "  |  L" +
                std::to_string(hovered->layer) + "  |  " +
                (available ? u8"可選擇" : (hovered->visited ? u8"已完成" : u8"未探索"));
            const float tooltipWidth = 238.0f;
            const float tooltipHeight = 38.0f;
            const float x = std::clamp(mouse.x + 16.0f, 8.0f, screenWidth - tooltipWidth - 8.0f);
            const float y = std::clamp(mouse.y + 14.0f, 8.0f, screenHeight - tooltipHeight - 8.0f);
            DrawPanel({x, y, tooltipWidth, tooltipHeight}, true);
            DrawLabel(text, {x + 10.0f, y + 9.0f}, 15.0f,
                      available ? Theme::Amber : Theme::Text);
        }
    }

    return selectedNodeId;
}

} // namespace pz
