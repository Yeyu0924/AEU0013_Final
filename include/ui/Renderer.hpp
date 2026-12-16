#pragma once

#include "core/Types.hpp"

#include <raylib.h>

#include <string>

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

void DrawTacticalBackground();
void DrawPanel(Rectangle bounds, bool highlighted = false);
bool DrawButton(Rectangle bounds, const char* label, bool enabled = true);
void DrawHealthArmorBar(Rectangle bounds, int hp, int maxHp, int armor, int maxArmor);
void DrawNodeIcon(NodeType type, Vector2 center, float size, Color tint = WHITE);

void SetHitboxInputOffset(Vector2 offset);
void SetHitboxInputEnabled(bool enabled);
bool HitboxInputEnabled();
Vector2 HitboxMousePosition();
bool HitboxContains(Rectangle bounds, Vector2 point);
bool HitboxHovered(Rectangle bounds);
bool HitboxClicked(Rectangle bounds, int mouseButton = MOUSE_BUTTON_LEFT);

enum class FloatingTextType {
    Damage,
    Critical,
    Block,
    Heal
};

void triggerScreenShake(float intensity, float duration);
void triggerHitFlash(Rectangle area, float duration = 0.18f);
void triggerMuzzleFlash(Vector2 start, Vector2 target, float duration = 0.11f);
void addFloatingText(const std::string& text, Vector2 position, FloatingTextType type);
Vector2 getShakeOffset();
void updateFX(float dt);
void drawFX();

float Lerp(float start, float end, float amount);
float EaseOutCubic(float amount);
float EaseInOutCubic(float amount);

} // namespace pz
