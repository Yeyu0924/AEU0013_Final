#pragma once

#include "core/Types.hpp"

#include <raylib.h>

namespace pz {

namespace Theme {
extern const Color Background;
extern const Color Panel;
extern const Color PanelRaised;
extern const Color Border;
extern const Color Green;
extern const Color Cyan;
extern const Color Amber;
extern const Color Red;
extern const Color Text;
extern const Color MutedText;
}

bool InitializeRenderer(int fontSize = 24);
void ShutdownRenderer();
const Font& RendererFont();

void DrawPanel(Rectangle bounds, bool highlighted = false);
bool DrawButton(Rectangle bounds, const char* label, bool enabled = true);
void DrawHealthArmorBar(Rectangle bounds, int hp, int maxHp, int armor, int maxArmor);
void DrawNodeIcon(NodeType type, Vector2 center, float size, Color tint = WHITE);

bool HitboxContains(Rectangle bounds, Vector2 point);
bool HitboxHovered(Rectangle bounds);
bool HitboxClicked(Rectangle bounds, int mouseButton = MOUSE_BUTTON_LEFT);

} // namespace pz
