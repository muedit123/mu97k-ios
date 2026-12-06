#pragma once

// MobileTouchHUD.h — Modern MU Mobile HUD for Android & iOS (C++ OpenGL ES 3 / GL3 / WebGPU).
//
// Layout modeled after modern classic-MU mobile clients:
// - Top-Left: Class Avatar + Level & EXP% + HP / MP / AG bars + FPS/Ping + 4 helper
//   mini-orbs (Attack, Skill Setup, Auto-Farm Play/Pause, HUD toggle) + Collapsible
//   live tactical Mini-Map (Map Name + X,Y + TerrainWall map + Hero/Monster/NPC dots + Zoom).
// - Top-Right: 4 metallic circular icon buttons (MOVE, CHAR (C), BAG (I), Menu) +
//   collapsible Menu drawer (Party, Guild, Event, Full Map, Skills, Keyboard, Classic Bar, ESC).
// - Mid-Right: circular CHAT speech-bubble button.
// - Mid-Left (above Joystick): 3 metallic square Quick-Potion slots (HP, MP, E/+) with counts.
// - Bottom-Left: translucent dark-glass Virtual Joystick.
// - Bottom-Right: large Center Target/Skill Orb + 5-Skill Crescent Wheel (slots 1..5 with
//   zoom-cropped real MU skill icons from texture 298) + Switch/Skill-Picker (↻) + Pick (✋).
// - Hides the legacy 4:3 PC bottom dragon bar on mobile (toggleable in Menu; PC untouched).

#include "app/config/UserSettings.h"
#include "app/core/Font.h"
#include "app/core/Window.h"
#include "game/core/HeroVitals.h"
#include "game/core/MapManager.h"
#include "game/entity/CharacterAttributeView.h"
#include "game/entity/EntityView.h"
#include "net/Ping.h"
#include "platform/IInput.h"
#include "platform/ITimer.h"
#include "platform/IWindow.h"
#include "render/BufferedDraw.h"
#include "render/Gfx.h"
#include "render/Texture/ImageCodec.h"
#include "ui/EventTimer.h"
#include "ui/MoveList.h"
#include "ui/helper/MuHelper.h"
#include "ui/helper/NewUIMuHelper.h"
#include "ui/mobile/MobileClassPortraits.h"
#include "ui/mobile/MobileHudSprites.h"
#include "structs.h"
#ifndef _WIN32
#include "platform/SDL3/SDLPlatform.h"
#endif
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern int SceneFlag;
extern DWORD InputEnable;
extern DWORD m_dwTextColor;
extern DWORD SetBackgroundTextColor;
extern DWORD SelectedHero;
extern void __cdecl UIChatLogWindow_AddText(const char* label, const char* msg, int mode);
extern DWORD CachTexture;
extern int AlphaBlendType;
extern char AlphaTestEnable;
extern char TextureEnable;
extern float FPS;
extern int SelectedCharacter;
extern std::uintptr_t CharactersClient;
extern void* CharacterAttribute;
extern char* Hero;
extern char DAT_07db870c;
extern char GuildOpened;
extern char PartyOpened;
extern char CharacterOpened;
extern char InventoryOpened;
extern char ShopOpened;
extern char WarehouseOpened;
extern char ChaosMixOpened;
extern char TradeOpened;
extern DWORD RepairEnable;
extern char InputText[10][256];
extern unsigned char TerrainWall[0x10000];
extern char* __cdecl GetMapName(int iMap);
extern void __cdecl SendChat(char* Text);
extern "C" void Chat_SendChatLine(const char* text);
extern void __cdecl RenderText(int x, int y, char* text, int p1, int p2, void* p3);
extern void __cdecl GL_BindTextureSlot(int texture_type);
extern void __cdecl GL_DrawTexture(int id, float x, float y, float w, float h,
                                   float u, float v, float uW, float vH,
                                   char scaleSize, char scalePos);
extern void __cdecl Camera_ProjectWorldToScreen(float* world_pos, int* out_x, int* out_y);
extern char __cdecl SelectSkillByHotkey(int number);
extern HRESULT __cdecl PlayBuffer(int Buffer, const OBJECT* Object, BOOL bLooped);
extern int __cdecl Item_FindQuickSlotByCategory(int category);
extern void __cdecl GL_SetBlendSrcOver(char mode);
extern "C" int __cdecl sub_482E40(int slot);
extern "C" double __cdecl RenderNumber2D(float x, float y, int Num, float Width, float Height);
extern "C" void Render_MobileQuickPotions3D(void);
extern void UI_SaveSkillOptionsToServer(void);

namespace MobileTouchHUD {

constexpr int kSkillSlotCount = 5; // 5 crescent skill slots (1..5)

enum class Action : uint8_t {
    None = 0,
    RightClickSkill,
    SkillSlot,          // hotkey 1..5: select + cast, or open picker if empty
    LeftClickAttack,
    VirtualKey,
    ToggleKeyboard,
    ToggleCombatHud,
    ToggleSkillPicker,
    ToggleMenuDrawer,
    ToggleAutoFarm,
    ToggleClassicBar,
    OpenChat,
    ToggleMuHelperUI,
    CycleGraphicsQuality,
    SendReset
};

enum class Visual : uint8_t {
    PlainCircle = 0,
    MainTargetOrb,
    SkillOrb,
    TopMove,
    TopChar,
    TopBag,
    TopMenu,
    ChatBubble,
    HelperSword,
    HelperGear,
    HelperAutoPlay,
    HelperBattery,
    ActionReset,
    ActionPickHand,
    PotionSquare,
    Pill
};

enum class Anchor : uint8_t {
    BottomRight = 0, // x = sw - ox * sh, y = oy * sh
    TopRight,        // x = sw - ox * sh, y = oy * sh
    TopLeft,         // x = ox * sh,      y = oy * sh
    BottomLeft       // x = ox * sh,      y = oy * sh
};

struct Button {
    const char* label;
    Anchor anchor;
    float ox;      // horizontal offset in multiples of screen height (sh)
    float oy;      // Y center as fraction of screen height (0..1)
    float wH;      // Circle: radius as fraction of sh; Square/Pill: width as fraction of sh
    float hH;      // Square/Pill: height as fraction of sh
    Visual visual;
    Action action;
    int param;     // VirtualKey code, potion slot (0..2), or skill hotkey (1..5)
    bool inGameOnly;
    bool outOfGameOnly;
    bool isCombat; // hidden when panels are open or combat HUD is toggled off
    bool pressed;
    uint64_t fingerId;
    int holdFrames;
};

struct DrawerItem {
    const char* label;
    Action action;
    int param;
    int col;       // 0..1
    int row;       // 0..4
    int colSpan;   // 1 or 2
    float r, g, b;
};

struct ChatEntry {
    char text[160];
    uint8_t channel; // 1=System, 2=Chat, 3=Post, 4=Party, 5=Guild, 6=Whisper
    uint8_t mode;    // Original MU 0.97k UIChatLogWindow_AddText mode (0..5)
};

struct State {
    bool initialized = false;
    bool enabled = false;
    bool modernHud = true;       // hides legacy 4:3 bottom dragon bar + legacy chat on mobile
    bool combatHudVisible = true;
    bool keyboardOpen = false;
    bool prevInputEnable = false;

    // Collapsible panels
    bool menuDrawerOpen = false;
    bool skillPickerOpen = false;
    int skillPickerTarget = 1; // 1..5

    // Embedded painted class portrait textures (0=DW, 1=DK, 2=ELF, 3=MG)
    Gfx::Texture portraitTex[4] = { 0, 0, 0, 0 };
    bool portraitTried[4] = { false, false, false, false };

    // Embedded HD Mobile HUD icon sprites (decoded on demand from MobileHudSprites.h)
    Gfx::Texture hudTex[HudSprites::Count]{};
    bool hudTexTried[HudSprites::Count]{};

    // Modern bottom-center tabbed Chat Box (0=All, 1=System, 2=Chat, 3=Post, 4=Party, 5=Guild)
    static constexpr int kMaxChatLines = 80;
    ChatEntry chatLog[kMaxChatLines]{};
    int chatWrite = 0;
    int chatCount = 0;
    int chatTab = 0;
    bool chatExpanded = true;

    // Top-left live tactical Mini-Map state
    bool miniMapExpanded = true;
    int miniMapZoom = 1; // 0=close(44), 1=medium(64), 2=wide(92)
    Gfx::Texture miniMapTex = 0;
    int miniMapWorld = -1;

    // Auto-Farm (auto-target, auto-skill/attack, auto-loot, auto-HP/MP)
    bool autoFarmEnabled = false;
    bool autoAttackHoldingRight = false;
    bool autoAttackHoldingLeft = false;
    DWORD autoLastLootMs = 0;
    DWORD autoLastHpMs = 0;
    DWORD autoLastMpMs = 0;
    int autoLootHoldFrames = 0;
    int autoHpHoldFrames = 0;
    int autoMpHoldFrames = 0;
    int drawerKeyActive = 0;
    int drawerKeyHoldFrames = 0;

    // Virtual Joystick (bottom-left dark translucent pad)
    bool joyActive = false;
    uint64_t joyFingerId = 0;
    float joyOffX = 0.145f;
    float joyCenterY = 0.805f;
    float joyRadiusH = 0.092f;
    float joyDx = 0.0f;
    float joyDy = 0.0f;
    float lastAimDx = 0.0f;
    float lastAimDy = -0.75f;
    bool joyHoldingMove = false;

    // Manual skill casting hold state (>= 5 frames / ~85ms for 25 FPS tick)
    bool skillCastDown = false;
    int skillCastHoldMinFrames = 0;
    uint64_t skillCastFingerId = 0;
    bool atkHolding = false;

    // Direct-touch visual feedback ring at exact finger tap position (220ms fade)
    float tapRippleX = 0.0f;
    float tapRippleY = 0.0f;
    DWORD tapRippleMs = 0;

    // 1-tap quick Right-Click mode for Shop / Trade / Warehouse / Chaos / Inventory
    bool quickItemAction = true;
    bool quickRightActive = false;
    uint64_t quickRightFingerId = 0;

    // Tapped other-player command bar (Trade / Party / Guild / Close)
    int targetPlayerSlot = -1;
    char targetPlayerName[48]{};
    DWORD targetPlayerMs = 0;

    // Reference-faithful Modern MU Mobile HUD buttons (enlarged function buttons for thumb accuracy)
    Button buttons[21] = {
        // ── [0..7] Bottom-Right: Main Target/Skill Orb + 5-Skill Crescent Arc + Reset + Pick ──
        { "",       Anchor::BottomRight, 0.140f, 0.770f, 0.064f, 0.0f, Visual::MainTargetOrb,     Action::RightClickSkill,   0,   true,  false, true,  false, 0, 0 },
        { "1",      Anchor::BottomRight, 0.228f, 0.910f, 0.042f, 0.0f, Visual::SkillOrb,          Action::SkillSlot,         1,   true,  false, true,  false, 0, 0 },
        { "2",      Anchor::BottomRight, 0.304f, 0.816f, 0.042f, 0.0f, Visual::SkillOrb,          Action::SkillSlot,         2,   true,  false, true,  false, 0, 0 },
        { "3",      Anchor::BottomRight, 0.294f, 0.690f, 0.042f, 0.0f, Visual::SkillOrb,          Action::SkillSlot,         3,   true,  false, true,  false, 0, 0 },
        { "4",      Anchor::BottomRight, 0.198f, 0.608f, 0.042f, 0.0f, Visual::SkillOrb,          Action::SkillSlot,         4,   true,  false, true,  false, 0, 0 },
        { "5",      Anchor::BottomRight, 0.074f, 0.612f, 0.042f, 0.0f, Visual::SkillOrb,          Action::SkillSlot,         5,   true,  false, true,  false, 0, 0 },
        { "",       Anchor::BottomRight, 0.144f, 0.912f, 0.039f, 0.0f, Visual::ActionReset,       Action::SendReset,         0,   true,  false, true,  false, 0, 0 },
        { "",       Anchor::BottomRight, 0.056f, 0.912f, 0.039f, 0.0f, Visual::ActionPickHand,    Action::VirtualKey,        32,  true,  false, true,  false, 0, 0 },

        // ── [8..10] Mid-Left: 3 Square Quick-Potion Slots (HP / MP / E) ──
        { "HP",     Anchor::BottomLeft,  0.052f, 0.585f, 0.074f, 0.074f, Visual::PotionSquare,    Action::VirtualKey,        'Q', true,  false, true,  false, 0, 0 },
        { "MP",     Anchor::BottomLeft,  0.138f, 0.585f, 0.074f, 0.074f, Visual::PotionSquare,    Action::VirtualKey,        'W', true,  false, true,  false, 0, 0 },
        { "+",      Anchor::BottomLeft,  0.224f, 0.585f, 0.074f, 0.074f, Visual::PotionSquare,    Action::VirtualKey,        'E', true,  false, true,  false, 0, 0 },

        // ── [11] Mid-Right: Circular CHAT Button ──
        { "CHAT",   Anchor::BottomRight, 0.056f, 0.455f, 0.044f, 0.0f, Visual::ChatBubble,        Action::OpenChat,          13,  true,  false, true,  false, 0, 0 },

        // ── [12..15] Top-Right: 4 Large Circular Metallic Icon Buttons (Menu, BAG, CHAR, MOVE) ──
        { "Menu",     Anchor::TopRight,  0.060f, 0.072f, 0.048f, 0.0f, Visual::TopMenu,           Action::ToggleMenuDrawer,  0,   true,  false, false, false, 0, 0 },
        { "BAG (I)",  Anchor::TopRight,  0.168f, 0.072f, 0.048f, 0.0f, Visual::TopBag,            Action::VirtualKey,        'I', true,  false, false, false, 0, 0 },
        { "CHAR (C)", Anchor::TopRight,  0.276f, 0.072f, 0.048f, 0.0f, Visual::TopChar,           Action::VirtualKey,        'C', true,  false, false, false, 0, 0 },
        { "MOVE",     Anchor::TopRight,  0.384f, 0.072f, 0.048f, 0.0f, Visual::TopMove,           Action::VirtualKey,        'M', true,  false, false, false, 0, 0 },

        // ── [16..19] Top-Left: 3 Larger Circular Helper Icons + Battery % Indicator beside HP bar ──
        { "",       Anchor::TopLeft,     0.452f, 0.046f, 0.029f, 0.0f, Visual::HelperSword,       Action::LeftClickAttack,   0,   true,  false, false, false, 0, 0 },
        { "",       Anchor::TopLeft,     0.518f, 0.046f, 0.029f, 0.0f, Visual::HelperGear,        Action::ToggleMuHelperUI,  0,   true,  false, false, false, 0, 0 },
        { "",       Anchor::TopLeft,     0.584f, 0.046f, 0.029f, 0.0f, Visual::HelperAutoPlay,    Action::ToggleAutoFarm,    0,   true,  false, false, false, 0, 0 },
        { "",       Anchor::TopLeft,     0.650f, 0.046f, 0.029f, 0.0f, Visual::HelperBattery,     Action::None,              0,   true,  false, false, false, 0, 0 },

        // ── [20] Login / CharSelect only: compact Keyboard toggle ──
        { "KB",     Anchor::TopRight,    0.056f, 0.042f, 0.080f, 0.048f, Visual::Pill,            Action::ToggleKeyboard,    0,   false, true,  false, false, 0, 0 },
    };

    // Compact 2-column Menu Drawer under Top-Right "Menu" orb
    DrawerItem drawerItems[11] = {
        { "PARTY (P)",    Action::VirtualKey,           'P', 0, 0, 1, 0.14f, 0.17f, 0.25f },
        { "GUILD (G)",    Action::VirtualKey,           'G', 1, 0, 1, 0.14f, 0.17f, 0.25f },
        { "EVENT (H)",    Action::VirtualKey,           'H', 0, 1, 1, 0.14f, 0.17f, 0.25f },
        { "FULL MAP",     Action::VirtualKey,            9,  1, 1, 1, 0.13f, 0.24f, 0.28f },
        { "HELPER (O)",   Action::ToggleMuHelperUI,      0,  0, 2, 1, 0.18f, 0.36f, 0.22f },
        { "SKILLS (1-5)", Action::ToggleSkillPicker,     0,  1, 2, 1, 0.38f, 0.25f, 0.10f },
        { "GFX: VUA",     Action::CycleGraphicsQuality,  0,  0, 3, 1, 0.16f, 0.28f, 0.38f },
        { "KEYBOARD",     Action::ToggleKeyboard,        0,  1, 3, 1, 0.28f, 0.22f, 0.13f },
        { "CLASSIC BAR",  Action::ToggleClassicBar,      0,  0, 4, 1, 0.22f, 0.20f, 0.15f },
        { "HUD ON/OFF",   Action::ToggleCombatHud,       0,  1, 4, 1, 0.22f, 0.20f, 0.15f },
        { "ESC - HE THONG / CAI DAT", Action::VirtualKey, 27, 0, 5, 2, 0.36f, 0.14f, 0.14f },
    };
};

inline State& Get() {
    static State s;
    return s;
}

inline bool IsEnabled() {
    auto& s = Get();
    if (!s.initialized) {
        s.initialized = true;
#ifdef MU_MOBILE
        s.enabled = true;
        s.modernHud = true;
#else
        const char* env = std::getenv("MU_MOBILE_HUD");
        s.enabled = env && env[0] == '1';
        s.modernHud = s.enabled;
#endif
    }
    return s.enabled;
}

// Used by HUD_Pass1 / HUD_Pass5 / Player_InputTick / Chat_InputTick / Render_Frame / Runtime_Medium
// to hide the legacy 4:3 bottom dragon bar and legacy chat UI when Modern Mobile HUD is active.
inline bool HideClassicBottomBar() {
    return IsEnabled() && Get().modernHud && SceneFlag == 5;
}

// Feed live game messages from UIChatLogWindow_AddText into the modern tabbed chat box.
inline void PushChatLine(const char* sender, const char* msg, int mode) {
    if (!msg || !msg[0]) return;
    auto& s = Get();
    ChatEntry& e = s.chatLog[s.chatWrite];
    std::memset(&e, 0, sizeof(e));

    uint8_t ch = 2; // Chat
    const bool hasSender = (sender && sender[0] != '\0');
    if (mode == 4) ch = 4;                             // Party
    else if (mode == 5) ch = 5;                        // Guild
    else if (mode == 0 && hasSender) ch = 6;           // Whisper (MU mode 0)
    else if (mode == 1 || mode == 2 || !hasSender) ch = 1; // System (MU mode 1 info / mode 2 error)
    else ch = 2;                                       // Normal Chat (MU mode 3)

    if (std::strstr(msg, "[POST]") || std::strstr(msg, "[Post]") || std::strstr(msg, "/post")) {
        ch = 3; // Post
    }

    e.channel = ch;
    e.mode = uint8_t((mode >= 0 && mode <= 5) ? mode : 1);
    if (hasSender && std::strcmp(sender, "ERROR") != 0 && ch != 1) {
        std::snprintf(e.text, sizeof(e.text), "%s: %s", sender, msg);
    } else {
        std::snprintf(e.text, sizeof(e.text), "%s", msg);
    }
    s.chatWrite = (s.chatWrite + 1) % State::kMaxChatLines;
    if (s.chatCount < State::kMaxChatLines) ++s.chatCount;
}

inline bool AnyPanelOpen() {
    return InventoryOpened || CharacterOpened || ShopOpened || WarehouseOpened ||
           TradeOpened || ChaosMixOpened || PartyOpened || GuildOpened ||
           gEventTimer.IsOpen() || g_MuHelperUI.IsOpen();
}

inline bool LeftPanelOpen() {
    return gMoveList.IsOpen();
}

inline bool IsItemPanelOpen() {
    return SceneFlag == 5 && (ShopOpened || TradeOpened || WarehouseOpened || ChaosMixOpened || InventoryOpened);
}

inline void QuickModePillRect(float sw, float sh, float& x, float& y, float& w, float& h) {
    w = sh * 0.44f;
    h = sh * 0.072f;
    x = sw * 0.27f;
    y = sh * 0.022f;
}

inline void SelectPlayerTarget(int slot) {
    auto& s = Get();
    if (slot < 0 || slot >= 400 || !CharactersClient) {
        s.targetPlayerSlot = -1;
        s.targetPlayerName[0] = '\0';
        return;
    }
    const char* ent = reinterpret_cast<const char*>(CharactersClient) + slot * CHARACTER_STRIDE;
    if (!ent || ent[0] == '\0' || ent == Hero) return;
    const EntityView view(reinterpret_cast<const BYTE*>(ent));
    const char* name = view.Name();
    if (!name || !name[0]) return;
    s.targetPlayerSlot = slot;
    std::snprintf(s.targetPlayerName, sizeof(s.targetPlayerName), "%.40s", name);
    s.targetPlayerMs = Platform::GetTimer().Ticks();
    PlayBuffer(0x19, 0, 0);
}

inline bool HasActivePlayerTarget() {
    auto& s = Get();
    if (SceneFlag != 5 || s.targetPlayerSlot < 0 || !s.targetPlayerName[0] || !CharactersClient) return false;
    const DWORD now = Platform::GetTimer().Ticks();
    if (now - s.targetPlayerMs > 12000) {
        s.targetPlayerSlot = -1;
        s.targetPlayerName[0] = '\0';
        return false;
    }
    const char* ent = reinterpret_cast<const char*>(CharactersClient) + s.targetPlayerSlot * CHARACTER_STRIDE;
    if (!ent || ent[0] == '\0') {
        s.targetPlayerSlot = -1;
        s.targetPlayerName[0] = '\0';
        return false;
    }
    return true;
}

inline void PlayerActionBarRect(float sw, float sh, float& x, float& y, float& w, float& h) {
    w = sh * 0.68f;
    h = sh * 0.125f;
    x = (sw - w) * 0.5f;
    y = sh * 0.135f;
}

inline bool ShouldUseQuickRightClick(float px, float py, float sw, float sh) {
    const auto& s = Get();
    if (!IsEnabled() || !IsItemPanelOpen() || !s.quickItemAction) return false;
    if ((int)pPickedItemKey > 0 || RepairEnable != 0) return false;
    const float uiWidthPx = float(gWindow.GetWidth() ? gWindow.GetWidth() : 640);
    const float uiOffX = float(gWindow.GetUiOffsetX());
    const float uiX = (px - uiOffX) * 640.0f / uiWidthPx;
    const float uiY = py * 480.0f / (sh > 1.0f ? sh : 480.0f);
    // Item grids in Inventory/Shop/Trade/Warehouse/Chaos sit inside right panels (x >= 255)
    // and vertically within [42..368]; bottom action buttons (OK/Zen/Repair/Close) at y > 368
    // automatically remain normal Left-Click!
    const int rightPanelEdge = gWindow.PanelOrigin(Ui::InventoryPair);
    return (uiX >= float(rightPanelEdge) - 6.0f) && (uiY >= 42.0f && uiY <= 368.0f);
}

// Mobile Graphics Quality presets: 0=LOW (30fps + antilag), 1=MED (60fps, no bloom), 2=HIGH (60fps + bloom + shadows)
inline int GetGraphicsQualityLevel() {
    if (gUserSettings.GetFpsLimit() > 0 && gUserSettings.GetFpsLimit() <= 35 && gUserSettings.GetBloom() == 0)
        return 0; // THAP
    if (gUserSettings.GetBloom() > 0 || gUserSettings.GetShadows() > 0)
        return 2; // CAO
    return 1; // VUA
}

inline const char* GetGraphicsQualityLabel() {
    const int lvl = GetGraphicsQualityLevel();
    return (lvl == 0) ? "GFX: THAP" : (lvl == 2 ? "GFX: CAO" : "GFX: VUA");
}

inline void ApplyGraphicsQualityLevel(int lvl) {
    if (lvl == 0) {
        gUserSettings.SetPresentation(true, false, 30);
        gUserSettings.SetBloom(0);
        gUserSettings.SetShadows(0);
        gUserSettings.SetDynamicLights(0);
        gUserSettings.SetAntilag(ANTILAG_SHADOWS, true);
        gUserSettings.SetAntilag(ANTILAG_DYNAMIC_EFFECTS, true);
        gUserSettings.SetAntilag(ANTILAG_WEATHER, true);
        UIChatLogWindow_AddText("", "Do hoa Mobile: THAP (30 FPS, tiet kiem pin / may yeu).", 1);
    } else if (lvl == 1) {
        gUserSettings.SetPresentation(true, false, 60);
        gUserSettings.SetBloom(0);
        gUserSettings.SetShadows(0);
        gUserSettings.SetDynamicLights(1);
        gUserSettings.SetAntilag(ANTILAG_SHADOWS, false);
        gUserSettings.SetAntilag(ANTILAG_DYNAMIC_EFFECTS, false);
        gUserSettings.SetAntilag(ANTILAG_WEATHER, false);
        UIChatLogWindow_AddText("", "Do hoa Mobile: VUA (60 FPS, tat Bloom, mat may).", 1);
    } else {
        gUserSettings.SetPresentation(true, false, 60);
        gUserSettings.SetBloom(1);
        gUserSettings.SetShadows(1);
        gUserSettings.SetDynamicLights(1);
        gUserSettings.SetAntilag(ANTILAG_SHADOWS, false);
        gUserSettings.SetAntilag(ANTILAG_DYNAMIC_EFFECTS, false);
        gUserSettings.SetAntilag(ANTILAG_WEATHER, false);
        UIChatLogWindow_AddText("", "Do hoa Mobile: CAO (60 FPS, bat Bloom + bong do).", 1);
    }
}

inline void GetBatteryInfo(int& outPct, bool& outCharging) {
    static DWORD lastPollMs = 0;
    static int cachedPct = 100;
    static bool cachedCharging = false;
    const DWORD now = Platform::GetTimer().Ticks();
    if (lastPollMs == 0 || (now - lastPollMs) >= 3000) {
        lastPollMs = now ? now : 1;
        int pct = -1;
        bool charging = false;
#ifndef _WIN32
        const SDL_PowerState ps = SDL_GetPowerInfo(nullptr, &pct);
        charging = (ps == SDL_POWERSTATE_CHARGING || ps == SDL_POWERSTATE_CHARGED);
#else
        SYSTEM_POWER_STATUS sps{};
        if (GetSystemPowerStatus(&sps)) {
            if (sps.BatteryLifePercent <= 100) pct = int(sps.BatteryLifePercent);
            charging = (sps.ACLineStatus == 1);
        }
#endif
        cachedPct = (pct >= 0 && pct <= 100) ? pct : 100;
        cachedCharging = charging;
    }
    outPct = cachedPct;
    outCharging = cachedCharging;
}

inline bool ShowLeftHud() {
    return SceneFlag == 5 && Get().combatHudVisible;
}

inline bool ShowCombatControls() {
    return SceneFlag == 5 && Get().combatHudVisible && !AnyPanelOpen();
}

inline void EmitInput(const Platform::InputEvent& ev) {
#ifndef _WIN32
    Platform::DeliverSDLInput(ev);
#else
    (void)ev;
#endif
}

inline void ScreenSize(float& sw, float& sh) {
    sw = float(gWindow.GetRealWidth() ? gWindow.GetRealWidth() : 640);
    sh = float(gWindow.GetRealHeight() ? gWindow.GetRealHeight() : 480);
}

inline void ButtonCenterPx(const Button& b, float sw, float sh, float& cx, float& cy) {
    if (b.anchor == Anchor::BottomLeft || b.anchor == Anchor::TopLeft) cx = b.ox * sh;
    else cx = sw - b.ox * sh;
    cy = b.oy * sh;
}

inline bool ShouldRenderMobileQuickPotions() {
    return IsEnabled() && SceneFlag == 5 && ShowLeftHud() && !LeftPanelOpen();
}

inline bool GetQuickPotionSlotUiRect(int slotIdx, float& uiX, float& uiY, float& uiW, float& uiH) {
    if (slotIdx < 0 || slotIdx > 2) return false;
    const auto& s = Get();
    const Button& b = s.buttons[8 + slotIdx];
    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);
    float bx = 0.0f, by = 0.0f;
    ButtonCenterPx(b, sw, sh, bx, by);
    const float bw = b.wH * sh;
    const float bh = b.hH * sh;
    const float x0 = bx - bw * 0.5f;
    const float y0 = by - bh * 0.5f;
    const float uiWidthPx = float(gWindow.GetWidth() ? gWindow.GetWidth() : 640);
    const float uiOffX = float(gWindow.GetUiOffsetX());
    uiX = (x0 - uiOffX) * 640.0f / uiWidthPx;
    uiY = y0 * 480.0f / sh;
    uiW = bw * 640.0f / uiWidthPx;
    uiH = bh * 480.0f / sh;
    return true;
}

inline void JoystickCenterPx(const State& s, float sh, float& jx, float& jy) {
    jx = s.joyOffX * sh;
    jy = s.joyCenterY * sh;
}

inline bool PointInRect(float px, float py, float x, float y, float w, float h) {
    return px >= x && px <= x + w && py >= y && py <= y + h;
}

// ── Top-Left Character Card & Mini-Map Rects ──────────────────────────────────
struct TopLeftLayout {
    float avatarX, avatarY, avatarW, avatarH;
    float barX, barW, barH;
    float lvlY, hpY, mpY, agY, fpsY;
    float mapX, mapY, mapW, mapHeaderH, mapBodyH;
    float zoomMinusX, zoomPlusX, zoomY, zoomSz;
};

inline TopLeftLayout ComputeTopLeftLayout(float sh) {
    TopLeftLayout t{};
    t.avatarX = sh * 0.012f;
    t.avatarY = sh * 0.014f;
    t.avatarW = sh * 0.092f;
    t.avatarH = sh * 0.102f;

    t.barX = t.avatarX + t.avatarW + sh * 0.008f;
    t.barW = sh * 0.304f;
    t.barH = sh * 0.022f;
    t.lvlY = t.avatarY + sh * 0.009f;
    t.hpY  = t.avatarY + sh * 0.023f;
    t.mpY  = t.hpY + t.barH + sh * 0.005f;
    t.agY  = t.mpY + t.barH + sh * 0.005f;
    t.fpsY = t.avatarY + t.avatarH + sh * 0.015f;

    t.mapX = t.avatarX;
    t.mapY = t.fpsY + sh * 0.014f;
    t.mapW = sh * 0.228f;
    t.mapHeaderH = sh * 0.028f;
    t.mapBodyH = sh * 0.198f;

    t.zoomSz = sh * 0.024f;
    t.zoomPlusX  = t.mapX + t.mapW - sh * 0.008f - t.zoomSz;
    t.zoomMinusX = t.zoomPlusX - sh * 0.006f - t.zoomSz;
    t.zoomY      = t.mapY + t.mapHeaderH + t.mapBodyH - sh * 0.008f - t.zoomSz;
    return t;
}

// ── Bottom-Center Modern Tabbed Chat Box Geometry ─────────────────────────────
struct ChatBoxRect {
    float x, y, w, h;
    float tabH, tabW;
    float toggleX, toggleW;
    float bodyY, bodyH;
    float inputY, inputH;
    float sendX, sendW;
    float cancelX, cancelW;
};

inline ChatBoxRect ComputeChatBoxRect(float sw, float sh, bool expanded) {
    ChatBoxRect c{};
    c.w = sh * 0.54f;
    if (c.w > sw * 0.44f) c.w = sw * 0.44f;
    c.tabH = sh * 0.030f;
    c.bodyH = expanded ? (sh * 0.165f) : 0.0f;
    c.h = c.tabH + c.bodyH;
    c.x = (sw - c.w) * 0.5f;
    c.y = sh - c.h - sh * 0.010f;
    c.toggleW = sh * 0.032f;
    c.toggleX = c.x + c.w - c.toggleW;
    c.tabW = (c.w - c.toggleW) / 6.0f;
    c.bodyY = c.y + c.tabH;

    c.inputH = sh * 0.036f;
    c.inputY = c.y - c.inputH - sh * 0.006f;
    c.cancelW = sh * 0.042f;
    c.cancelX = c.x + c.w - c.cancelW;
    c.sendW = sh * 0.072f;
    c.sendX = c.cancelX - sh * 0.006f - c.sendW;
    return c;
}

// ── MU 0.97k Native Skill Table Helpers ───────────────────────────────────────
inline int SafeHeroRow() {
    return (SelectedHero <= 3) ? int(SelectedHero) : 0;
}

inline uint8_t GetSkillIdAtSlot(int slotIdx) {
    if (!CharacterAttribute || slotIdx < 0 || slotIdx >= 20) return 0;
    const auto* ca = reinterpret_cast<const uint8_t*>(CharacterAttribute);
    const uint8_t id = ca[0x57 + slotIdx];
    return (id > 0 && id < 64) ? id : 0;
}

inline uint8_t GetHotkeyForSlot(int slotIdx) {
    if (!CharacterAttribute || slotIdx < 0 || slotIdx >= 20) return 0xFF;
    const auto* ca = reinterpret_cast<const uint8_t*>(CharacterAttribute);
    const uint8_t hk = ca[0xD7 + (SafeHeroRow() << 6) + slotIdx];
    return (hk == 0) ? 0xFF : hk;
}

inline int FindSlotForHotkey(int hotkeyNum) {
    if (!CharacterAttribute || hotkeyNum < 1 || hotkeyNum > 9) return -1;
    const auto* ca = reinterpret_cast<const uint8_t*>(CharacterAttribute);
    const int base = 0xD7 + (SafeHeroRow() << 6);
    for (int i = 0; i < 20; ++i) {
        const uint8_t id = ca[0x57 + i];
        if (id > 0 && id < 64 && ca[base + i] == uint8_t(hotkeyNum)) {
            return i;
        }
    }
    return -1;
}

inline int GetCurrentHeroSkillSlot() {
    if (!Hero || !CharacterAttribute) return -1;
    const int slot = int(AsCharacter(Hero)->CurrentSkill);
    return (GetSkillIdAtSlot(slot) != 0) ? slot : -1;
}

inline int CollectLearnedSkillSlots(int outSlots[20]) {
    int count = 0;
    if (!CharacterAttribute) return 0;
    for (int i = 0; i < 20; ++i) {
        if (GetSkillIdAtSlot(i) != 0) {
            outSlots[count++] = i;
        }
    }
    return count;
}

inline void AssignSkillSlotToHotkey(int skillSlotIdx, int hotkeyNum) {
    if (!CharacterAttribute || hotkeyNum < 1 || hotkeyNum > kSkillSlotCount) return;
    auto* ca = reinterpret_cast<uint8_t*>(CharacterAttribute);
    const int base = 0xD7 + (SafeHeroRow() << 6);
    for (int j = 0; j < 20; ++j) {
        if (ca[base + j] == uint8_t(hotkeyNum)) {
            ca[base + j] = 0xFF;
        }
    }
    if (skillSlotIdx >= 0 && skillSlotIdx < 20 && GetSkillIdAtSlot(skillSlotIdx) != 0) {
        ca[base + skillSlotIdx] = uint8_t(hotkeyNum);
        if (Hero) {
            AsCharacter(Hero)->CurrentSkill = uint8_t(skillSlotIdx);
        }
    }
    PlayBuffer(0x19, 0, 0);
    UI_SaveSkillOptionsToServer();
}

inline void ComputeAimPixels(int& tx, int& ty) {
    const auto& s = Get();
    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);
    const int cx = int(sw * 0.5f);
    const int cy = int(sh * 0.46f);
    const float step = sh * 0.24f;
    tx = cx + int(s.lastAimDx * step);
    ty = cy + int(s.lastAimDy * step);
    const int minX = int(sw * 0.14f);
    const int maxX = int(sw * 0.86f);
    const int minY = int(sh * 0.12f);
    const int maxY = int(sh * (HideClassicBottomBar() ? 0.86f : 0.78f));
    if (tx < minX) tx = minX;
    if (tx > maxX) tx = maxX;
    if (ty < minY) ty = minY;
    if (ty > maxY) ty = maxY;
}

// ── Auto-Farm Helpers ─────────────────────────────────────────────────────────
inline void ReleaseAutoAttackNow() {
    auto& s = Get();
    if (s.autoAttackHoldingRight) {
        s.autoAttackHoldingRight = false;
        Platform::GetInput().SetVirtualKey(2, false);
        EmitInput({ Platform::InputEventType::RightUp, 0, 0 });
    }
    if (s.autoAttackHoldingLeft) {
        s.autoAttackHoldingLeft = false;
        Platform::GetInput().SetVirtualKey(1, false);
        EmitInput({ Platform::InputEventType::LeftUp, 0, 0 });
    }
}

inline void StopAutoFarmCompletely() {
    auto& s = Get();
    s.autoFarmEnabled = false;
    ReleaseAutoAttackNow();
    if (s.autoLootHoldFrames > 0) { s.autoLootHoldFrames = 0; Platform::GetInput().SetVirtualKey(32, false); }
    if (s.autoHpHoldFrames > 0)   { s.autoHpHoldFrames = 0;   Platform::GetInput().SetVirtualKey('Q', false); }
    if (s.autoMpHoldFrames > 0)   { s.autoMpHoldFrames = 0;   Platform::GetInput().SetVirtualKey('W', false); }
}

inline bool FindNearestMonsterScreenPos(int& outCharIdx, int& outPx, int& outPy) {
    outCharIdx = -1;
    if (!Hero || !CharactersClient) return false;
    const EntityView heroView(Hero);
    if (!heroView.IsActive()) return false;

    const BYTE* base = reinterpret_cast<const BYTE*>(CharactersClient);
    float bestDistSq = 950.0f * 950.0f;
    int bestIdx = -1;
    float bestPos[3]{};

    for (int i = 0; i < EntityView::Capacity; ++i) {
        const BYTE* entity = base + i * EntityView::Stride;
        if (entity == reinterpret_cast<const BYTE*>(Hero)) continue;
        const EntityView view(entity);
        if (!view.IsActive() || view.Kind() != EntityView::MonsterKind ||
            view.MonsterIndex() == EntityView::SoccerBall) {
            continue;
        }
        if (AsCharacter(entity)->Dead != 0) continue;
        const float dx = view.X() - heroView.X();
        const float dy = view.Y() - heroView.Y();
        const float d2 = dx * dx + dy * dy;
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            bestIdx = i;
            bestPos[0] = view.X();
            bestPos[1] = view.Y();
            bestPos[2] = view.Z() + view.Height() * 0.55f;
        }
    }
    if (bestIdx < 0) return false;

    int uiX = 320, uiY = 220;
    Camera_ProjectWorldToScreen(bestPos, &uiX, &uiY);
    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);
    int px = gWindow.PixelFromUiX(uiX);
    int py = int(std::lround(float(uiY) * sh / 480.0f));
    const int minX = int(sw * 0.12f), maxX = int(sw * 0.88f);
    const int minY = int(sh * 0.12f), maxY = int(sh * (HideClassicBottomBar() ? 0.86f : 0.78f));
    if (px < minX) px = minX;
    if (px > maxX) px = maxX;
    if (py < minY) py = minY;
    if (py > maxY) py = maxY;

    outCharIdx = bestIdx;
    outPx = px;
    outPy = py;
    return true;
}

inline void BeginSkillCast(uint64_t fingerId) {
    auto& s = Get();
    ReleaseAutoAttackNow();
    if (DAT_07db870c != 0) DAT_07db870c = 0;
    int tx = 0, ty = 0;
    ComputeAimPixels(tx, ty);
    s.skillCastDown = true;
    s.skillCastFingerId = fingerId;
    s.skillCastHoldMinFrames = 5;
    EmitInput({ Platform::InputEventType::MouseMove, tx, ty });
    Platform::GetInput().SetVirtualKey(2, true);
    EmitInput({ Platform::InputEventType::RightDown, tx, ty });
}

inline void ReleaseSkillCastNow() {
    auto& s = Get();
    if (!s.skillCastDown) return;
    s.skillCastDown = false;
    s.skillCastHoldMinFrames = 0;
    s.skillCastFingerId = 0;
    int tx = 0, ty = 0;
    ComputeAimPixels(tx, ty);
    Platform::GetInput().SetVirtualKey(2, false);
    EmitInput({ Platform::InputEventType::RightUp, tx, ty });
}

inline void EndSkillCast(uint64_t fingerId) {
    auto& s = Get();
    if (!s.skillCastDown || s.skillCastFingerId != fingerId) return;
    s.skillCastFingerId = 0;
    if (s.skillCastHoldMinFrames <= 0) {
        ReleaseSkillCastNow();
    }
}

// ── Collapsible Menu Drawer Geometry ──────────────────────────────────────────
struct DrawerRect {
    float x, y, w, h;
    float pad, gap, cellW, cellH;
};

inline DrawerRect ComputeDrawerRect(float sw, float sh) {
    DrawerRect d{};
    d.pad = sh * 0.012f;
    d.gap = sh * 0.009f;
    d.cellW = sh * 0.132f;
    d.cellH = sh * 0.044f;
    d.w = d.pad * 2.0f + d.cellW * 2.0f + d.gap;
    d.h = d.pad * 2.0f + d.cellH * 6.0f + d.gap * 5.0f;
    d.x = sw - d.w - sh * 0.012f;
    d.y = sh * 0.112f;
    return d;
}

inline void ComputeDrawerItemRect(const DrawerRect& d, const DrawerItem& item,
                                  float& x0, float& y0, float& w, float& h) {
    x0 = d.x + d.pad + float(item.col) * (d.cellW + d.gap);
    y0 = d.y + d.pad + float(item.row) * (d.cellH + d.gap);
    w = d.cellW * float(item.colSpan) + d.gap * float(item.colSpan - 1);
    h = d.cellH;
}

inline void TriggerDrawerItem(const DrawerItem& item) {
    auto& s = Get();
    PlayBuffer(0x19, 0, 0);
    if (item.action == Action::VirtualKey) {
        if (s.drawerKeyActive > 0 && s.drawerKeyHoldFrames > 0) {
            Platform::GetInput().SetVirtualKey(s.drawerKeyActive, false);
        }
        s.drawerKeyActive = item.param;
        s.drawerKeyHoldFrames = 3;
        Platform::GetInput().SetVirtualKey(item.param, true);
        if (item.param == 27) {
            Platform::InputEvent ev{ Platform::InputEventType::Text };
            ev.character = 27;
            EmitInput(ev);
        }
        s.menuDrawerOpen = false;
    } else if (item.action == Action::ToggleSkillPicker) {
        s.menuDrawerOpen = false;
        s.skillPickerOpen = !s.skillPickerOpen;
        if (s.skillPickerOpen) {
            s.skillPickerTarget = 1;
            for (int k = 1; k <= kSkillSlotCount; ++k) {
                if (FindSlotForHotkey(k) < 0) { s.skillPickerTarget = k; break; }
            }
        }
    } else if (item.action == Action::ToggleKeyboard) {
        s.keyboardOpen = !s.keyboardOpen;
        Platform::GetWindow().SetTextInputActive(s.keyboardOpen);
        s.menuDrawerOpen = false;
    } else if (item.action == Action::ToggleCombatHud) {
        s.combatHudVisible = !s.combatHudVisible;
        if (!s.combatHudVisible) s.skillPickerOpen = false;
        s.menuDrawerOpen = false;
    } else if (item.action == Action::ToggleClassicBar) {
        s.modernHud = !s.modernHud;
        s.menuDrawerOpen = false;
    } else if (item.action == Action::ToggleMuHelperUI) {
        s.skillPickerOpen = false;
        s.menuDrawerOpen = false;
        g_MuHelperUI.Toggle();
    } else if (item.action == Action::CycleGraphicsQuality) {
        const int next = (GetGraphicsQualityLevel() + 1) % 3;
        ApplyGraphicsQualityLevel(next);
    }
}

inline bool HandleMenuDrawerTouch(int phase, float px, float py, float sw, float sh) {
    auto& s = Get();
    if (!s.menuDrawerOpen) return false;
    if (phase != 0) return true;

    const DrawerRect dr = ComputeDrawerRect(sw, sh);
    if (!PointInRect(px, py, dr.x, dr.y, dr.w, dr.h)) {
        s.menuDrawerOpen = false;
        PlayBuffer(0x19, 0, 0);
        return true;
    }
    for (const auto& item : s.drawerItems) {
        float x0, y0, w, h;
        ComputeDrawerItemRect(dr, item, x0, y0, w, h);
        if (PointInRect(px, py, x0, y0, w, h)) {
            TriggerDrawerItem(item);
            return true;
        }
    }
    return true;
}

// ── 5-Slot Skill Picker Geometry ──────────────────────────────────────────────
struct PickerRect {
    float x, y, w, h;
    float headerH;
    float tabX[kSkillSlotCount], tabY, tabW, tabH;
    float clrX, clrY, clrW, clrH;
    float closeX, closeY, closeW, closeH;
    float gridX, gridY, cellW, cellH, gap;
    int cols;
};

inline PickerRect ComputePickerRect(float sw, float sh) {
    PickerRect p{};
    p.w = sh * 0.78f;
    if (p.w > sw * 0.88f) p.w = sw * 0.88f;
    p.h = sh * 0.43f;
    p.x = (sw - p.w) * 0.5f;
    p.y = sh * 0.18f;
    p.headerH = sh * 0.038f;

    const float pad = sh * 0.016f;
    p.tabH = sh * 0.048f;
    p.tabW = sh * 0.094f;
    p.tabY = p.y + p.headerH + sh * 0.012f;
    for (int i = 0; i < kSkillSlotCount; ++i) {
        p.tabX[i] = p.x + pad + float(i) * (p.tabW + sh * 0.009f);
    }

    p.closeW = sh * 0.054f;
    p.closeH = p.headerH - sh * 0.008f;
    p.closeX = p.x + p.w - sh * 0.008f - p.closeW;
    p.closeY = p.y + sh * 0.004f;

    p.clrW = sh * 0.088f;
    p.clrH = p.tabH;
    p.clrX = p.x + p.w - pad - p.clrW;
    p.clrY = p.tabY;

    p.cols = 7;
    p.gap = sh * 0.013f;
    const float availW = p.w - pad * 2.0f;
    p.cellW = (availW - p.gap * float(p.cols - 1)) / float(p.cols);
    p.cellH = p.cellW * 1.05f;
    p.gridX = p.x + pad;
    p.gridY = p.tabY + p.tabH + sh * 0.018f;
    return p;
}

inline bool HandleSkillPickerTouch(int phase, float px, float py) {
    auto& s = Get();
    if (!s.skillPickerOpen) return false;
    if (phase != 0) return true;

    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);
    const PickerRect pr = ComputePickerRect(sw, sh);

    if (!PointInRect(px, py, pr.x, pr.y, pr.w, pr.h)) {
        for (int i = 0; i < kSkillSlotCount; ++i) {
            const Button& b = s.buttons[1 + i];
            float bx = 0, by = 0;
            ButtonCenterPx(b, sw, sh, bx, by);
            const float r = b.wH * sh * 1.15f;
            if ((px - bx) * (px - bx) + (py - by) * (py - by) <= r * r) {
                s.skillPickerTarget = i + 1;
                PlayBuffer(0x19, 0, 0);
                return true;
            }
        }
        s.skillPickerOpen = false;
        PlayBuffer(0x19, 0, 0);
        return true;
    }

    if (PointInRect(px, py, pr.closeX, pr.closeY, pr.closeW, pr.closeH)) {
        s.skillPickerOpen = false;
        PlayBuffer(0x19, 0, 0);
        return true;
    }

    if (PointInRect(px, py, pr.clrX, pr.clrY, pr.clrW, pr.clrH)) {
        AssignSkillSlotToHotkey(-1, s.skillPickerTarget);
        return true;
    }

    for (int i = 0; i < kSkillSlotCount; ++i) {
        if (PointInRect(px, py, pr.tabX[i], pr.tabY, pr.tabW, pr.tabH)) {
            s.skillPickerTarget = i + 1;
            PlayBuffer(0x19, 0, 0);
            return true;
        }
    }

    int learned[20]{};
    const int count = CollectLearnedSkillSlots(learned);
    for (int idx = 0; idx < count; ++idx) {
        const int col = idx % pr.cols;
        const int row = idx / pr.cols;
        const float cx0 = pr.gridX + float(col) * (pr.cellW + pr.gap);
        const float cy0 = pr.gridY + float(row) * (pr.cellH + pr.gap);
        if (PointInRect(px, py, cx0, cy0, pr.cellW, pr.cellH)) {
            AssignSkillSlotToHotkey(learned[idx], s.skillPickerTarget);
            for (int next = 1; next <= kSkillSlotCount; ++next) {
                const int cand = ((s.skillPickerTarget - 1 + next) % kSkillSlotCount) + 1;
                if (FindSlotForHotkey(cand) < 0) {
                    s.skillPickerTarget = cand;
                    break;
                }
            }
            return true;
        }
    }
    return true;
}

inline bool HitButton(const Button& b, float px, float py, float sw, float sh) {
    float bx = 0.0f, by = 0.0f;
    ButtonCenterPx(b, sw, sh, bx, by);
    const float dx = px - bx;
    const float dy = py - by;
    if (b.visual == Visual::PotionSquare || b.visual == Visual::Pill) {
        const float halfW = b.wH * sh * 0.56f;
        const float halfH = b.hH * sh * 0.62f;
        return std::fabs(dx) <= halfW && std::fabs(dy) <= halfH;
    }
    const float r = b.wH * sh * 1.16f;
    return (dx * dx + dy * dy) <= (r * r);
}

inline void TriggerButton(Button& b, bool down, uint64_t fingerId) {
    auto& s = Get();
    if (b.action == Action::VirtualKey) {
        if (down) {
            Platform::GetInput().SetVirtualKey(b.param, true);
            b.holdFrames = 3;
        } else if (b.holdFrames <= 0) {
            Platform::GetInput().SetVirtualKey(b.param, false);
        }
    } else if (b.action == Action::RightClickSkill) {
        if (down) BeginSkillCast(fingerId);
        else EndSkillCast(fingerId);
    } else if (b.action == Action::SkillSlot) {
        const int hk = b.param;
        if (down) {
            const int slotIdx = FindSlotForHotkey(hk);
            if (slotIdx < 0) {
                s.menuDrawerOpen = false;
                s.skillPickerOpen = true;
                s.skillPickerTarget = hk;
                PlayBuffer(0x19, 0, 0);
            } else {
                SelectSkillByHotkey(hk);
                if (Hero) AsCharacter(Hero)->CurrentSkill = uint8_t(slotIdx);
                BeginSkillCast(fingerId);
            }
        } else {
            EndSkillCast(fingerId);
        }
    } else if (b.action == Action::LeftClickAttack) {
        ReleaseAutoAttackNow();
        int tx = 0, ty = 0;
        ComputeAimPixels(tx, ty);
        s.atkHolding = down;
        if (down) EmitInput({ Platform::InputEventType::MouseMove, tx, ty });
        Platform::GetInput().SetVirtualKey(1, down);
        EmitInput({ down ? Platform::InputEventType::LeftDown : Platform::InputEventType::LeftUp, tx, ty });
    } else if (b.action == Action::ToggleKeyboard && down) {
        s.keyboardOpen = !s.keyboardOpen;
        Platform::GetWindow().SetTextInputActive(s.keyboardOpen);
    } else if (b.action == Action::ToggleCombatHud && down) {
        s.combatHudVisible = !s.combatHudVisible;
        if (!s.combatHudVisible) { s.skillPickerOpen = false; s.menuDrawerOpen = false; }
    } else if (b.action == Action::ToggleSkillPicker && down) {
        s.menuDrawerOpen = false;
        s.skillPickerOpen = !s.skillPickerOpen;
        if (s.skillPickerOpen) {
            s.skillPickerTarget = 1;
            for (int k = 1; k <= kSkillSlotCount; ++k) {
                if (FindSlotForHotkey(k) < 0) { s.skillPickerTarget = k; break; }
            }
        }
        PlayBuffer(0x19, 0, 0);
    } else if (b.action == Action::ToggleMenuDrawer && down) {
        s.skillPickerOpen = false;
        s.menuDrawerOpen = !s.menuDrawerOpen;
        PlayBuffer(0x19, 0, 0);
    } else if (b.action == Action::ToggleAutoFarm && down) {
        s.menuDrawerOpen = false;
        s.skillPickerOpen = false;
        g_MuHelperUI.StartStop();
        PlayBuffer(0x19, 0, 0);
    } else if (b.action == Action::ToggleMuHelperUI && down) {
        s.menuDrawerOpen = false;
        s.skillPickerOpen = false;
        g_MuHelperUI.Toggle();
        PlayBuffer(0x19, 0, 0);
    } else if (b.action == Action::SendReset && down) {
        s.menuDrawerOpen = false;
        s.skillPickerOpen = false;
        char cmd[16] = "/reset";
        SendChat(cmd);
        PlayBuffer(0x19, 0, 0);
    } else if (b.action == Action::OpenChat && down) {
        s.skillPickerOpen = false;
        s.menuDrawerOpen = false;
        Platform::GetInput().SetVirtualKey(13, true);
        Platform::InputEvent ev{ Platform::InputEventType::Text };
        ev.character = 13;
        EmitInput(ev);
        b.holdFrames = 3;
        s.keyboardOpen = true;
        Platform::GetWindow().SetTextInputActive(true);
    }
}

inline void UpdateJoystickVector(float px, float py, float sh) {
    auto& s = Get();
    float jx = 0.0f, jy = 0.0f;
    JoystickCenterPx(s, sh, jx, jy);
    const float r = s.joyRadiusH * sh;
    if (r <= 1.0f) return;
    float dx = (px - jx) / r;
    float dy = (py - jy) / r;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len > 1.0f) { dx /= len; dy /= len; }
    s.joyDx = dx;
    s.joyDy = dy;
    if (len > 0.20f) {
        s.lastAimDx = dx / (len > 1.0f ? 1.0f : len);
        s.lastAimDy = dy / (len > 1.0f ? 1.0f : len);
    }
}

inline bool HandleTouch(int phase, uint64_t fingerId, float nx, float ny) {
    if (!IsEnabled()) return false;
    auto& s = Get();
    const bool inGame = (SceneFlag == 5);
    const bool panelOpen = AnyPanelOpen();
    const bool leftPanelOpen = LeftPanelOpen();
    const bool leftVisible = ShowLeftHud();
    const bool rightVisible = ShowCombatControls();

    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);
    const float px = nx * sw;
    const float py = ny * sh;

    if (inGame && s.skillPickerOpen) {
        return HandleSkillPickerTouch(phase, px, py);
    }
    if (inGame && s.menuDrawerOpen) {
        return HandleMenuDrawerTouch(phase, px, py, sw, sh);
    }

    if (phase == 0) {
        // Floating Player Command Bar (Trade / Party / Guild / Close) when another player was tapped
        if (inGame && HasActivePlayerTarget()) {
            float px0 = 0, py0 = 0, pw = 0, ph = 0;
            PlayerActionBarRect(sw, sh, px0, py0, pw, ph);
            if (PointInRect(px, py, px0, py0, pw, ph)) {
                const float btnY = py0 + ph * 0.46f;
                const float btnH = ph * 0.46f;
                const float pad = pw * 0.025f;
                const float gap = pw * 0.018f;
                const float closeW = pw * 0.11f;
                const float cmdW = (pw - pad * 2.0f - closeW - gap * 3.0f) / 3.0f;
                const float xTrade = px0 + pad;
                const float xParty = xTrade + cmdW + gap;
                const float xGuild = xParty + cmdW + gap;
                const float xClose = xGuild + cmdW + gap;
                char cmd[80]{};
                if (PointInRect(px, py, xTrade, btnY, cmdW, btnH)) {
                    std::snprintf(cmd, sizeof(cmd), "/trade %s", s.targetPlayerName);
                    Chat_SendChatLine(cmd);
                    s.targetPlayerSlot = -1;
                    PlayBuffer(0x19, 0, 0);
                } else if (PointInRect(px, py, xParty, btnY, cmdW, btnH)) {
                    std::snprintf(cmd, sizeof(cmd), "/party %s", s.targetPlayerName);
                    Chat_SendChatLine(cmd);
                    s.targetPlayerSlot = -1;
                    PlayBuffer(0x19, 0, 0);
                } else if (PointInRect(px, py, xGuild, btnY, cmdW, btnH)) {
                    std::snprintf(cmd, sizeof(cmd), "/guild %s", s.targetPlayerName);
                    Chat_SendChatLine(cmd);
                    s.targetPlayerSlot = -1;
                    PlayBuffer(0x19, 0, 0);
                } else if (PointInRect(px, py, xClose, btnY, closeW, btnH)) {
                    s.targetPlayerSlot = -1;
                    PlayBuffer(0x19, 0, 0);
                }
                return true;
            }
        }
        // Floating 1-tap Buy/Sell/Trade/Move quick-mode toggle pill when item panels are open
        if (inGame && IsItemPanelOpen()) {
            float qx = 0, qy = 0, qw = 0, qh = 0;
            QuickModePillRect(sw, sh, qx, qy, qw, qh);
            if (PointInRect(px, py, qx, qy, qw, qh)) {
                s.quickItemAction = !s.quickItemAction;
                PlayBuffer(0x19, 0, 0);
                return true;
            }
            if (ShouldUseQuickRightClick(px, py, sw, sh)) {
                s.quickRightActive = true;
                s.quickRightFingerId = fingerId;
                s.tapRippleX = px;
                s.tapRippleY = py;
                s.tapRippleMs = Platform::GetTimer().Ticks();
                EmitInput({ Platform::InputEventType::MouseMove, int(px), int(py) });
                Platform::GetInput().SetVirtualKey(2, true);
                EmitInput({ Platform::InputEventType::RightDown, int(px), int(py) });
                return true;
            }
        }
        // While carrying a picked-up inventory/equipment item, let all screen touches pass
        // straight through to the game so the player can drag or drop anywhere (ground/slots).
        if (inGame && (int)pPickedItemKey > 0) {
            return false;
        }
        // Top-Left Avatar tap -> toggle Character (C); Mini-Map header/zoom taps
        if (inGame && s.modernHud) {
            const TopLeftLayout tl = ComputeTopLeftLayout(sh);
            if (!leftPanelOpen && PointInRect(px, py, tl.avatarX, tl.avatarY, tl.avatarW, tl.avatarH)) {
                s.drawerKeyActive = 'C';
                s.drawerKeyHoldFrames = 3;
                Platform::GetInput().SetVirtualKey('C', true);
                PlayBuffer(0x19, 0, 0);
                return true;
            }
            if (leftVisible) {
                if (!leftPanelOpen && PointInRect(px, py, tl.mapX, tl.mapY, tl.mapW, tl.mapHeaderH)) {
                    s.miniMapExpanded = !s.miniMapExpanded;
                    PlayBuffer(0x19, 0, 0);
                    return true;
                }
                if (!leftPanelOpen && s.miniMapExpanded && PointInRect(px, py, tl.mapX, tl.mapY + tl.mapHeaderH, tl.mapW, tl.mapBodyH)) {
                    if (PointInRect(px, py, tl.zoomMinusX - 4.0f, tl.zoomY - 4.0f, tl.zoomSz + 8.0f, tl.zoomSz + 8.0f)) {
                        if (s.miniMapZoom < 2) ++s.miniMapZoom;
                        PlayBuffer(0x19, 0, 0);
                        return true;
                    }
                    if (PointInRect(px, py, tl.zoomPlusX - 4.0f, tl.zoomY - 4.0f, tl.zoomSz + 8.0f, tl.zoomSz + 8.0f)) {
                        if (s.miniMapZoom > 0) --s.miniMapZoom;
                        PlayBuffer(0x19, 0, 0);
                        return true;
                    }
                    return true;
                }

                // Bottom-Center Modern Tabbed Chat Box touch handling
                const ChatBoxRect cb = ComputeChatBoxRect(sw, sh, s.chatExpanded);
                if (InputEnable != 0 && PointInRect(px, py, cb.x, cb.inputY, cb.w, cb.inputH)) {
                    if (PointInRect(px, py, cb.sendX, cb.inputY, cb.sendW, cb.inputH)) {
                        Platform::InputEvent ev{ Platform::InputEventType::Text };
                        ev.character = 13;
                        EmitInput(ev);
                        PlayBuffer(0x19, 0, 0);
                    } else if (PointInRect(px, py, cb.cancelX, cb.inputY, cb.cancelW, cb.inputH)) {
                        InputEnable = 0;
                        s.keyboardOpen = false;
                        Platform::GetWindow().SetTextInputActive(false);
                        PlayBuffer(0x19, 0, 0);
                    } else {
                        s.keyboardOpen = true;
                        Platform::GetWindow().SetTextInputActive(true);
                    }
                    return true;
                }
                if (PointInRect(px, py, cb.x, cb.y, cb.w, cb.h)) {
                    if (py <= cb.y + cb.tabH) {
                        if (px >= cb.toggleX) {
                            s.chatExpanded = !s.chatExpanded;
                        } else {
                            int tab = int((px - cb.x) / cb.tabW);
                            if (tab < 0) tab = 0;
                            if (tab > 5) tab = 5;
                            s.chatTab = tab;
                            s.chatExpanded = true;
                        }
                        PlayBuffer(0x19, 0, 0);
                        return true;
                    }
                    // Tap message body -> open chat input + virtual keyboard
                    if (InputEnable == 0) {
                        Platform::InputEvent ev{ Platform::InputEventType::Text };
                        ev.character = 13;
                        EmitInput(ev);
                    }
                    s.keyboardOpen = true;
                    Platform::GetWindow().SetTextInputActive(true);
                    PlayBuffer(0x19, 0, 0);
                    return true;
                }
            }
        }

        for (auto& b : s.buttons) {
            if (b.action == Action::None) continue;
            if (b.inGameOnly && !inGame) continue;
            if (b.outOfGameOnly && inGame) continue;
            const bool isRightAnchor = (b.anchor == Anchor::BottomRight || b.anchor == Anchor::TopRight);
            if (b.inGameOnly && isRightAnchor && panelOpen) continue;
            if (b.inGameOnly && !isRightAnchor && leftPanelOpen) continue;
            if (b.isCombat && !(isRightAnchor ? rightVisible : leftVisible)) continue;
            if (!b.pressed && HitButton(b, px, py, sw, sh)) {
                b.pressed = true;
                b.fingerId = fingerId;
                TriggerButton(b, true, fingerId);
                return true;
            }
        }
        if (leftVisible && !s.joyActive) {
            float jx = 0.0f, jy = 0.0f;
            JoystickCenterPx(s, sh, jx, jy);
            const float jr = s.joyRadiusH * sh * 1.32f;
            if ((px - jx) * (px - jx) + (py - jy) * (py - jy) <= jr * jr) {
                ReleaseAutoAttackNow();
                s.joyActive = true;
                s.joyFingerId = fingerId;
                UpdateJoystickVector(px, py, sh);
                return true;
            }
        }
        if (rightVisible && py < sh * (HideClassicBottomBar() ? 0.92f : 0.85f)) {
            const float dx = px - sw * 0.5f;
            const float dy = py - sh * 0.46f;
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len > 12.0f) {
                s.lastAimDx = dx / len;
                s.lastAimDy = dy / len;
            }
        }
        s.tapRippleX = px;
        s.tapRippleY = py;
        s.tapRippleMs = Platform::GetTimer().Ticks();
        return false;
    }

    if (phase == 1) {
        if (s.quickRightActive && fingerId == s.quickRightFingerId) {
            return true;
        }
        if (s.joyActive && fingerId == s.joyFingerId) {
            UpdateJoystickVector(px, py, sh);
            return true;
        }
        for (auto& b : s.buttons) {
            if (b.pressed && b.fingerId == fingerId) return true;
        }
        return false;
    }

    if (s.quickRightActive && fingerId == s.quickRightFingerId) {
        s.quickRightActive = false;
        Platform::GetInput().SetVirtualKey(2, false);
        EmitInput({ Platform::InputEventType::RightUp, int(px), int(py) });
        return true;
    }
    if (s.joyActive && fingerId == s.joyFingerId) {
        s.joyActive = false;
        s.joyDx = 0.0f;
        s.joyDy = 0.0f;
        if (s.joyHoldingMove) {
            s.joyHoldingMove = false;
            Platform::GetInput().SetVirtualKey(1, false);
            EmitInput({ Platform::InputEventType::LeftUp, int(sw * 0.5f), int(sh * 0.5f) });
        }
        return true;
    }
    for (auto& b : s.buttons) {
        if (b.pressed && b.fingerId == fingerId) {
            b.pressed = false;
            TriggerButton(b, false, fingerId);
            return true;
        }
    }
    return false;
}

inline void Init() {
    if (!IsEnabled()) return;
#ifndef _WIN32
    Platform::BindSDLTouchFilter(HandleTouch);
#endif
}

inline void TickAutoFarm() {
    auto& s = Get();
    if (s.autoLootHoldFrames > 0) {
        if (--s.autoLootHoldFrames == 0) Platform::GetInput().SetVirtualKey(32, false);
    }
    if (s.autoHpHoldFrames > 0) {
        if (--s.autoHpHoldFrames == 0) Platform::GetInput().SetVirtualKey('Q', false);
    }
    if (s.autoMpHoldFrames > 0) {
        if (--s.autoMpHoldFrames == 0) Platform::GetInput().SetVirtualKey('W', false);
    }

    if (!s.autoFarmEnabled) return;
    if (SceneFlag != 5 || !Hero) {
        StopAutoFarmCompletely();
        return;
    }

    const CHARACTER* heroChar = AsCharacter(Hero);
    const DWORD now = Platform::GetTimer().Ticks();

    if (heroChar->Dead == 0) {
        const DWORD maxHP = gHeroVitals.GetMax(VITAL_LIFE);
        const DWORD curHP = gHeroVitals.GetCurrent(VITAL_LIFE);
        if (maxHP > 0 && curHP * 100 < maxHP * 55 && sub_482E40(0) > 0 &&
            (now - s.autoLastHpMs) >= 650) {
            s.autoLastHpMs = now;
            s.autoHpHoldFrames = 2;
            Platform::GetInput().SetVirtualKey('Q', true);
        }

        const DWORD maxMP = gHeroVitals.GetMax(VITAL_MANA);
        const DWORD curMP = gHeroVitals.GetCurrent(VITAL_MANA);
        if (maxMP > 0 && curMP * 100 < maxMP * 35 && sub_482E40(1) > 0 &&
            (now - s.autoLastMpMs) >= 650) {
            s.autoLastMpMs = now;
            s.autoMpHoldFrames = 2;
            Platform::GetInput().SetVirtualKey('W', true);
        }
    }

    if (heroChar->Dead != 0 || heroChar->SafeZone != 0 ||
        AnyPanelOpen() || s.skillPickerOpen || s.menuDrawerOpen ||
        s.joyActive || s.skillCastDown || s.atkHolding || InputEnable != 0) {
        ReleaseAutoAttackNow();
        return;
    }

    if ((now - s.autoLastLootMs) >= 850) {
        s.autoLastLootMs = now;
        s.autoLootHoldFrames = 2;
        Platform::GetInput().SetVirtualKey(32, true);
    }

    int targetIdx = -1, tx = 0, ty = 0;
    if (FindNearestMonsterScreenPos(targetIdx, tx, ty)) {
        if (DAT_07db870c != 0) DAT_07db870c = 0;
        SelectedCharacter = targetIdx;
        EmitInput({ Platform::InputEventType::MouseMove, tx, ty });

        const bool hasSkill = (GetCurrentHeroSkillSlot() >= 0);
        if (hasSkill) {
            if (s.autoAttackHoldingLeft) {
                s.autoAttackHoldingLeft = false;
                Platform::GetInput().SetVirtualKey(1, false);
                EmitInput({ Platform::InputEventType::LeftUp, tx, ty });
            }
            if (!s.autoAttackHoldingRight) {
                s.autoAttackHoldingRight = true;
                Platform::GetInput().SetVirtualKey(2, true);
                EmitInput({ Platform::InputEventType::RightDown, tx, ty });
            }
        } else {
            if (s.autoAttackHoldingRight) {
                s.autoAttackHoldingRight = false;
                Platform::GetInput().SetVirtualKey(2, false);
                EmitInput({ Platform::InputEventType::RightUp, tx, ty });
            }
            if (!s.autoAttackHoldingLeft) {
                s.autoAttackHoldingLeft = true;
                Platform::GetInput().SetVirtualKey(1, true);
                EmitInput({ Platform::InputEventType::LeftDown, tx, ty });
            }
        }
    } else {
        ReleaseAutoAttackNow();
    }
}

inline void Tick() {
    if (!IsEnabled()) return;
    auto& s = Get();

    bool wantInput = false;
    if (SceneFlag == 2) {
        // Login scene sets InputEnable=1 during ServerSelect (LoginSubState 0/1);
        // only auto-open the soft keyboard once the Account/Password box is active (2..3).
        wantInput = (InputEnable != 0) && (LoginSubState >= 2 && LoginSubState <= 3);
    } else if (SceneFlag == 4) {
        // CharSelect also initializes InputEnable=1; only open keyboard for Create/Delete char input.
        wantInput = (InputEnable != 0) && ((int)DAT_005616b0 != -1 || ErrorMessage == MESSAGE_DELETE_CHARACTER);
    } else if (SceneFlag == 5) {
        wantInput = (InputEnable != 0) || g_MuHelperUI.IsEditing() || (GuildCreatorOpened != 0);
    }
    if (wantInput != s.prevInputEnable) {
        s.prevInputEnable = wantInput;
        s.keyboardOpen = wantInput;
        Platform::GetWindow().SetTextInputActive(wantInput);
    }

    if (s.skillPickerOpen && (SceneFlag != 5 || AnyPanelOpen())) s.skillPickerOpen = false;
    if (s.menuDrawerOpen && SceneFlag != 5) s.menuDrawerOpen = false;

    if (s.drawerKeyHoldFrames > 0) {
        if (--s.drawerKeyHoldFrames == 0 && s.drawerKeyActive > 0) {
            Platform::GetInput().SetVirtualKey(s.drawerKeyActive, false);
            s.drawerKeyActive = 0;
        }
    }

    for (auto& b : s.buttons) {
        if (b.holdFrames > 0) {
            --b.holdFrames;
            if (b.holdFrames == 0 && !b.pressed && b.action == Action::VirtualKey && b.param > 0) {
                Platform::GetInput().SetVirtualKey(b.param, false);
            }
        }
    }

    if (s.skillCastDown) {
        if (s.skillCastHoldMinFrames > 0) --s.skillCastHoldMinFrames;
        if (s.skillCastFingerId == 0 && s.skillCastHoldMinFrames <= 0) {
            ReleaseSkillCastNow();
        }
    }

    TickAutoFarm();

    if (!ShowCombatControls() && s.skillCastDown) {
        ReleaseSkillCastNow();
    }

    if (!ShowLeftHud()) {
        if (s.joyHoldingMove) {
            s.joyHoldingMove = false;
            s.joyActive = false;
            Platform::GetInput().SetVirtualKey(1, false);
            EmitInput({ Platform::InputEventType::LeftUp, 0, 0 });
        }
        return;
    }

    if (s.skillCastDown) {
        int tx = 0, ty = 0;
        ComputeAimPixels(tx, ty);
        EmitInput({ Platform::InputEventType::MouseMove, tx, ty });
    }

    if (!s.joyActive) return;

    const float mag = std::sqrt(s.joyDx * s.joyDx + s.joyDy * s.joyDy);
    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);
    const int cx = int(sw * 0.5f);
    const int cy = int(sh * 0.46f);
    if (mag > 0.18f) {
        const float step = sh * 0.25f;
        int tx = cx + int(s.joyDx * step);
        int ty = cy + int(s.joyDy * step);
        const int maxY = int(sh * (HideClassicBottomBar() ? 0.86f : 0.78f));
        if (ty > maxY) ty = maxY;
        EmitInput({ Platform::InputEventType::MouseMove, tx, ty });
        if (!s.joyHoldingMove) {
            s.joyHoldingMove = true;
            Platform::GetInput().SetVirtualKey(1, true);
            EmitInput({ Platform::InputEventType::LeftDown, tx, ty });
        }
    } else if (s.joyHoldingMove) {
        s.joyHoldingMove = false;
        Platform::GetInput().SetVirtualKey(1, false);
        EmitInput({ Platform::InputEventType::LeftUp, cx, cy });
    }
}

namespace DrawDetail {

inline float ScreenXToGL(float screenX) {
    return screenX - float(gWindow.GetUiOffsetX());
}

inline void FillCircle(float cxPx, float cyPxTop, float radiusPx, float r, float g, float b, float a) {
    constexpr int kSegs = 32;
    const float cxGL = ScreenXToGL(cxPx);
    const float cyGL = float(gWindow.GetRealHeight()) - cyPxTop;
    Gfx::Disable(Gfx::Cap::Texture2D);
    Gfx::Color4f(r, g, b, a);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    BufferedDraw::Vertex2f(cxGL, cyGL);
    for (int i = 0; i <= kSegs; ++i) {
        const float ang = float(i) * (6.28318530718f / float(kSegs));
        BufferedDraw::Vertex2f(cxGL + std::cos(ang) * radiusPx, cyGL + std::sin(ang) * radiusPx);
    }
    BufferedDraw::End();
}

inline void StrokeCircle(float cxPx, float cyPxTop, float radiusPx, float thickness, float r, float g, float b, float a) {
    constexpr int kSegs = 36;
    const float cxGL = ScreenXToGL(cxPx);
    const float cyGL = float(gWindow.GetRealHeight()) - cyPxTop;
    const float rIn = radiusPx - thickness;
    Gfx::Disable(Gfx::Cap::Texture2D);
    Gfx::Color4f(r, g, b, a);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleStrip);
    for (int i = 0; i <= kSegs; ++i) {
        const float ang = float(i) * (6.28318530718f / float(kSegs));
        const float cs = std::cos(ang);
        const float sn = std::sin(ang);
        BufferedDraw::Vertex2f(cxGL + cs * radiusPx, cyGL + sn * radiusPx);
        BufferedDraw::Vertex2f(cxGL + cs * rIn,      cyGL + sn * rIn);
    }
    BufferedDraw::End();
}

inline void FillRect(float x0, float yTop, float w, float h, float r, float g, float b, float a) {
    const float xGL = ScreenXToGL(x0);
    const float yGLTop = float(gWindow.GetRealHeight()) - yTop;
    const float yGLBot = yGLTop - h;
    Gfx::Disable(Gfx::Cap::Texture2D);
    Gfx::Color4f(r, g, b, a);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    BufferedDraw::Vertex2f(xGL,     yGLTop);
    BufferedDraw::Vertex2f(xGL,     yGLBot);
    BufferedDraw::Vertex2f(xGL + w, yGLBot);
    BufferedDraw::Vertex2f(xGL + w, yGLTop);
    BufferedDraw::End();
}

inline void StrokeRect(float x0, float yTop, float w, float h, float t, float r, float g, float b, float a) {
    FillRect(x0,         yTop,         w, t, r, g, b, a);
    FillRect(x0,         yTop + h - t, w, t, r, g, b, a);
    FillRect(x0,         yTop,         t, h, r, g, b, a);
    FillRect(x0 + w - t, yTop,         t, h, r, g, b, a);
}

inline void DrawLineQuad(float x0, float y0, float x1, float y1, float thick,
                         float r, float g, float b, float a) {
    const float gx0 = ScreenXToGL(x0);
    const float gy0 = float(gWindow.GetRealHeight()) - y0;
    const float gx1 = ScreenXToGL(x1);
    const float gy1 = float(gWindow.GetRealHeight()) - y1;
    const float dx = gx1 - gx0, dy = gy1 - gy0;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.001f) return;
    const float nx = (-dy / len) * (thick * 0.5f);
    const float ny = ( dx / len) * (thick * 0.5f);
    Gfx::Disable(Gfx::Cap::Texture2D);
    Gfx::Color4f(r, g, b, a);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    BufferedDraw::Vertex2f(gx0 + nx, gy0 + ny);
    BufferedDraw::Vertex2f(gx0 - nx, gy0 - ny);
    BufferedDraw::Vertex2f(gx1 - nx, gy1 - ny);
    BufferedDraw::Vertex2f(gx1 + nx, gy1 + ny);
    BufferedDraw::End();
}

inline void Label(float cxPx, float cyPxTop, const char* text, DWORD color = 0xffffffff) {
    if (!text || !*text) return;
    const DWORD sh = gWindow.GetRealHeight() ? gWindow.GetRealHeight() : 480;
    const DWORD uiW = gWindow.GetWidth() ? gWindow.GetWidth() : 640;
    const int uiX = gWindow.UiXFromPixel(int(std::lround(cxPx)));
    const int uiY = int(std::lround(cyPxTop * 480.0f / float(sh))) - 3;
    char buf[48]{};
    int n = 0;
    while (text[n] && n < 47) { buf[n] = text[n]; ++n; }
    buf[n] = 0;
    int halfW = (n == 1) ? 2 : int(std::lround(float(n) * 2.5f));
    if (gFont.GetTextDC()) {
        SIZE sz{ 0, 0 };
        gFont.MeasureText(gFont.GetTextDC(), buf, n, &sz);
        if (sz.cx > 0) halfW = int(std::lround(float(sz.cx) * 320.0f / float(uiW)));
    }
    const DWORD prevBg = SetBackgroundTextColor;
    const DWORD prevColor = m_dwTextColor;
    SetBackgroundTextColor = 0;
    Gfx::Enable(Gfx::Cap::Texture2D);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    m_dwTextColor = 0xe0000000;
    RenderText(uiX - halfW + 1, uiY + 1, buf, 0, 0, nullptr);
    m_dwTextColor = color;
    RenderText(uiX - halfW, uiY, buf, 0, 0, nullptr);
    SetBackgroundTextColor = prevBg;
    m_dwTextColor = prevColor;
}

inline void LabelLeft(float xPx, float cyPxTop, const char* text, DWORD color = 0xffffffff) {
    if (!text || !*text) return;
    const DWORD sh = gWindow.GetRealHeight() ? gWindow.GetRealHeight() : 480;
    const int uiX = gWindow.UiXFromPixel(int(std::lround(xPx)));
    const int uiY = int(std::lround(cyPxTop * 480.0f / float(sh))) - 3;
    char buf[128]{};
    int n = 0;
    while (text[n] && n < 127) { buf[n] = text[n]; ++n; }
    buf[n] = 0;
    const DWORD prevBg = SetBackgroundTextColor;
    const DWORD prevColor = m_dwTextColor;
    SetBackgroundTextColor = 0;
    Gfx::Enable(Gfx::Cap::Texture2D);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    m_dwTextColor = 0xe0000000;
    RenderText(uiX + 1, uiY + 1, buf, 0, 0, nullptr);
    m_dwTextColor = color;
    RenderText(uiX, uiY, buf, 0, 0, nullptr);
    SetBackgroundTextColor = prevBg;
    m_dwTextColor = prevColor;
}

inline void DrawSkillIconCircle(float cxPx, float cyPxTop, float radiusPx, uint8_t skillId, float alpha, bool pressed) {
    if (skillId == 0 || skillId >= 64) return;
    constexpr int kSegs = 36;
    const float cxGL = ScreenXToGL(cxPx);
    const float cyGL = float(gWindow.GetRealHeight()) - cyPxTop;
    const int idx = int(skillId) - 1;
    const float u0 = float((idx % 8) * 32) / 256.0f;
    const float v0 = float((idx / 8) * 36) / 256.0f;
    const float uMid = u0 + 16.0f / 256.0f;
    const float vMid = v0 + 17.5f / 256.0f;
    const float uRad = 12.2f / 256.0f;
    const float vRad = 13.0f / 256.0f;

    float cr = 1.0f, cg = 1.0f, cb = 1.0f;
    if (skillId == 47 && Hero) {
        const short helperType = AsCharacter(Hero)->Helper.Type;
        if (helperType != 818 && helperType != 819) { cg = 0.5f; cb = 0.5f; }
    }
    if (pressed) { cr = 1.0f; cg = cg * 0.94f + 0.06f; cb = cb * 0.82f; }

    Gfx::Enable(Gfx::Cap::Texture2D);
    GL_BindTextureSlot(298);
    Gfx::Color4f(cr, cg, cb, alpha);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    BufferedDraw::TexCoord2f(uMid, vMid);
    BufferedDraw::Vertex2f(cxGL, cyGL);
    for (int i = 0; i <= kSegs; ++i) {
        const float ang = float(i) * (6.28318530718f / float(kSegs));
        const float cs = std::cos(ang);
        const float sn = std::sin(ang);
        BufferedDraw::TexCoord2f(uMid + cs * uRad, vMid - sn * vRad);
        BufferedDraw::Vertex2f(cxGL + cs * radiusPx, cyGL + sn * radiusPx);
    }
    BufferedDraw::End();
}

inline void DrawSkillIconRect(float x0, float yTop, float w, float h, uint8_t skillId, float alpha) {
    if (skillId == 0 || skillId >= 64) return;
    const int idx = int(skillId) - 1;
    const float u0 = float((idx % 8) * 32 + 2) / 256.0f;
    const float v0 = float((idx / 8) * 36 + 2) / 256.0f;
    const float uW = 28.0f / 256.0f;
    const float vH = 31.0f / 256.0f;
    Gfx::Enable(Gfx::Cap::Texture2D);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, alpha);
    GL_DrawTexture(298, ScreenXToGL(x0), yTop, w, h, u0, v0, uW, vH, 0, 0);
}

// Dark smoked-glass metallic orb (matches the sleek reference MU Mobile style)
inline void DrawGlassOrb(float cx, float cy, float r, bool glow, bool pressed,
                         float tintR = 0.09f, float tintG = 0.09f, float tintB = 0.11f,
                         bool amberGlow = false) {
    FillCircle(cx, cy + 2.0f, r + 3.0f, 0.0f, 0.0f, 0.0f, 0.42f);
    if (glow) {
        StrokeCircle(cx, cy, r + 3.5f, 3.5f,
                     amberGlow ? 1.0f : 0.96f, amberGlow ? 0.62f : 0.84f, amberGlow ? 0.16f : 0.34f, 0.36f);
    }
    FillCircle(cx, cy, r, tintR, tintG, tintB, pressed ? 0.88f : 0.72f);
    FillCircle(cx - r * 0.18f, cy - r * 0.24f, r * 0.42f, 1.0f, 0.98f, 0.95f, pressed ? 0.14f : 0.09f);
    StrokeCircle(cx, cy, r, glow || pressed ? 2.5f : 1.8f,
                 glow ? (amberGlow ? 1.0f : 0.98f) : 0.66f,
                 glow ? (amberGlow ? 0.72f : 0.86f) : 0.60f,
                 glow ? (amberGlow ? 0.24f : 0.38f) : 0.46f,
                 glow || pressed ? 0.96f : 0.80f);
    StrokeCircle(cx, cy, r - 2.3f, 0.9f, 1.0f, 0.96f, 0.84f, 0.20f);
}

inline void RenderCornerBadge(float cx, float cy, float badgeR, const char* text, bool highlight) {
    FillCircle(cx, cy + 1.0f, badgeR + 1.2f, 0.0f, 0.0f, 0.0f, 0.50f);
    FillCircle(cx, cy, badgeR, 0.06f, 0.07f, 0.10f, 0.92f);
    StrokeCircle(cx, cy, badgeR, 1.2f,
                 highlight ? 1.0f : 0.82f, highlight ? 0.86f : 0.68f, highlight ? 0.28f : 0.36f, 0.95f);
    Label(cx, cy, text, highlight ? 0xfffff080 : 0xffffffff);
}

// ── Vector Icon Glyphs (Crisp, Zero External Asset Dependencies) ──────────────
inline void DrawCrosshairGlyph(float cx, float cy, float r) {
    const float c = 0.78f;
    StrokeCircle(cx, cy, r * 0.46f, 2.0f, c, c, c, 0.65f);
    FillCircle(cx, cy, r * 0.11f, c, c, c, 0.75f);
    DrawLineQuad(cx - r * 0.70f, cy, cx - r * 0.26f, cy, 2.0f, c, c, c, 0.65f);
    DrawLineQuad(cx + r * 0.26f, cy, cx + r * 0.70f, cy, 2.0f, c, c, c, 0.65f);
    DrawLineQuad(cx, cy - r * 0.70f, cx, cy - r * 0.26f, 2.0f, c, c, c, 0.65f);
    DrawLineQuad(cx, cy + r * 0.26f, cx, cy + r * 0.70f, 2.0f, c, c, c, 0.65f);
}

inline void DrawTopIconGlyph(float cx, float cy, float r, Visual v, bool lit) {
    const float cr = lit ? 1.0f : 0.92f;
    const float cg = lit ? 0.92f : 0.84f;
    const float cb = lit ? 0.55f : 0.62f;
    if (v == Visual::TopMove) {
        // Scroll / map glyph
        const float w = r * 0.92f, h = r * 0.72f;
        FillRect(cx - w * 0.5f, cy - h * 0.5f, w, h, 0.24f, 0.34f, 0.22f, 0.92f);
        StrokeRect(cx - w * 0.5f, cy - h * 0.5f, w, h, 1.8f, cr, cg, cb, 0.95f);
        DrawLineQuad(cx - w * 0.25f, cy + h * 0.15f, cx + w * 0.25f, cy - h * 0.20f, 1.8f, 1.0f, 0.86f, 0.40f, 0.95f);
        FillCircle(cx + w * 0.22f, cy - h * 0.18f, r * 0.13f, 1.0f, 0.42f, 0.30f, 0.95f);
    } else if (v == Visual::TopChar) {
        // Hero silhouette bust
        FillCircle(cx, cy - r * 0.22f, r * 0.26f, cr, cg, cb, 0.92f);
        FillCircle(cx, cy + r * 0.36f, r * 0.42f, cr, cg, cb, 0.82f);
    } else if (v == Visual::TopBag) {
        // Leather backpack
        const float w = r * 0.84f, h = r * 0.78f;
        FillRect(cx - w * 0.5f, cy - h * 0.38f, w, h * 0.88f, 0.56f, 0.34f, 0.16f, 0.95f);
        StrokeRect(cx - w * 0.5f, cy - h * 0.38f, w, h * 0.88f, 1.6f, cr, cg, cb, 0.95f);
        FillRect(cx - w * 0.24f, cy - h * 0.58f, w * 0.48f, h * 0.22f, 0.44f, 0.26f, 0.12f, 0.95f);
        StrokeRect(cx - w * 0.24f, cy - h * 0.58f, w * 0.48f, h * 0.22f, 1.4f, cr, cg, cb, 0.92f);
        FillRect(cx - w * 0.12f, cy - h * 0.05f, w * 0.24f, h * 0.22f, 1.0f, 0.86f, 0.40f, 0.95f);
    } else if (v == Visual::TopMenu) {
        // 3x3 calendar/menu grid
        const float g = r * 0.34f;
        const float sq = r * 0.22f;
        for (int row = -1; row <= 1; ++row) {
            for (int col = -1; col <= 1; ++col) {
                FillRect(cx + col * g - sq * 0.5f, cy + row * g - sq * 0.5f, sq, sq, cr, cg, cb, 0.92f);
            }
        }
    } else if (v == Visual::ChatBubble) {
        // Speech bubble + 3 dots
        FillCircle(cx, cy - r * 0.04f, r * 0.48f, 0.92f, 0.94f, 0.96f, 0.92f);
        FillCircle(cx - r * 0.22f, cy - r * 0.04f, r * 0.08f, 0.14f, 0.16f, 0.20f, 0.95f);
        FillCircle(cx,             cy - r * 0.04f, r * 0.08f, 0.14f, 0.16f, 0.20f, 0.95f);
        FillCircle(cx + r * 0.22f, cy - r * 0.04f, r * 0.08f, 0.14f, 0.16f, 0.20f, 0.95f);
    } else if (v == Visual::HelperSword) {
        DrawLineQuad(cx - r * 0.42f, cy + r * 0.42f, cx + r * 0.42f, cy - r * 0.42f, 2.2f, cr, cg, cb, 0.95f);
        DrawLineQuad(cx - r * 0.42f, cy - r * 0.42f, cx + r * 0.42f, cy + r * 0.42f, 2.2f, cr, cg, cb, 0.95f);
    } else if (v == Visual::HelperGear) {
        StrokeCircle(cx, cy, r * 0.42f, 2.6f, cr, cg, cb, 0.95f);
        FillCircle(cx, cy, r * 0.16f, cr, cg, cb, 0.95f);
    } else if (v == Visual::HelperAutoPlay) {
        if (lit) {
            // Pause bars when AUTO is active
            FillRect(cx - r * 0.28f, cy - r * 0.34f, r * 0.18f, r * 0.68f, 1.0f, 0.96f, 0.80f, 0.98f);
            FillRect(cx + r * 0.10f, cy - r * 0.34f, r * 0.18f, r * 0.68f, 1.0f, 0.96f, 0.80f, 0.98f);
        } else {
            // Play triangle
            const float gx = ScreenXToGL(cx), gy = float(gWindow.GetRealHeight()) - cy;
            Gfx::Disable(Gfx::Cap::Texture2D);
            Gfx::Color4f(1.0f, 0.72f, 0.26f, 0.96f);
            BufferedDraw::Begin(BufferedDraw::Primitive::Triangles);
            BufferedDraw::Vertex2f(gx - r * 0.26f, gy + r * 0.38f);
            BufferedDraw::Vertex2f(gx - r * 0.26f, gy - r * 0.38f);
            BufferedDraw::Vertex2f(gx + r * 0.42f, gy);
            BufferedDraw::End();
        }
    } else if (v == Visual::HelperBattery) {
        // Live battery indicator (outline + positive terminal cap + level-proportional fill)
        int pct = 100;
        bool charging = false;
        GetBatteryInfo(pct, charging);
        const float frac = float(pct) * 0.01f;
        const float w = r * 0.86f, h = r * 0.50f;
        const float bx0 = cx - w * 0.54f, by0 = cy - h * 0.5f;
        const float fr = (pct <= 20) ? 0.96f : (pct <= 40 ? 0.98f : 0.44f);
        const float fg = (pct <= 20) ? 0.28f : (pct <= 40 ? 0.78f : 0.90f);
        const float fb = (pct <= 20) ? 0.24f : (pct <= 40 ? 0.22f : 0.40f);
        StrokeRect(bx0, by0, w, h, 1.5f, fr, fg, fb, 0.96f);
        // Right positive terminal nub
        FillRect(bx0 + w + 0.5f, cy - h * 0.22f, r * 0.13f, h * 0.44f, fr, fg, fb, 0.96f);
        const float innerW = (w - 4.0f) * (frac < 0.08f ? 0.08f : frac);
        FillRect(bx0 + 2.0f, by0 + 2.0f, innerW, h - 4.0f, fr, fg, fb, charging ? 1.0f : 0.90f);
    } else if (v == Visual::ActionReset) {
        // Circular reset arrows (↻)
        const float ar = r * 0.44f;
        StrokeCircle(cx, cy, ar, 2.5f, 1.0f, 0.86f, 0.44f, 0.96f);
        // Two crisp directional arrowheads on opposite sides
        const float gx = ScreenXToGL(cx), gy = float(gWindow.GetRealHeight()) - cy;
        Gfx::Disable(Gfx::Cap::Texture2D);
        Gfx::Color4f(1.0f, 0.92f, 0.58f, 0.98f);
        BufferedDraw::Begin(BufferedDraw::Primitive::Triangles);
        // Top-right clockwise tip
        BufferedDraw::Vertex2f(gx + ar * 1.15f, gy + ar * 0.34f);
        BufferedDraw::Vertex2f(gx + ar * 0.56f, gy + ar * 0.28f);
        BufferedDraw::Vertex2f(gx + ar * 0.96f, gy - ar * 0.20f);
        // Bottom-left clockwise tip
        BufferedDraw::Vertex2f(gx - ar * 1.15f, gy - ar * 0.34f);
        BufferedDraw::Vertex2f(gx - ar * 0.56f, gy - ar * 0.28f);
        BufferedDraw::Vertex2f(gx - ar * 0.96f, gy + ar * 0.20f);
        BufferedDraw::End();
    } else if (v == Visual::ActionPickHand) {
        // Pickup hand silhouette (palm + 4 fingers + thumb)
        FillCircle(cx + r * 0.04f, cy + r * 0.16f, r * 0.28f, 0.96f, 0.80f, 0.48f, 0.95f);
        FillRect(cx - r * 0.24f, cy - r * 0.04f, r * 0.54f, r * 0.32f, 0.96f, 0.80f, 0.48f, 0.95f);
        // 4 fingers
        const float fx[4] = { -0.22f, -0.07f, 0.08f, 0.23f };
        const float fh[4] = {  0.34f,  0.42f, 0.40f, 0.30f };
        for (int f = 0; f < 4; ++f) {
            FillRect(cx + fx[f] * r - r * 0.055f, cy - fh[f] * r, r * 0.11f, fh[f] * r + r * 0.04f, 0.98f, 0.84f, 0.54f, 0.96f);
        }
        // Angled thumb on the left
        DrawLineQuad(cx - r * 0.22f, cy + r * 0.16f, cx - r * 0.42f, cy - r * 0.06f, r * 0.14f, 0.96f, 0.80f, 0.48f, 0.95f);
    }
}

inline Gfx::Texture EnsureHudSprite(int id) {
    if (id < 0 || id >= HudSprites::Count) return 0;
    auto& s = Get();
    if (s.hudTex[id]) return s.hudTex[id];
    if (s.hudTexTried[id]) return 0;
    s.hudTexTried[id] = true;

    std::size_t len = 0;
    const unsigned char* data = HudSprites::Data(id, len);
    ImageCodec::Image img;
    if (!data || len == 0 || !ImageCodec::DecodePngBuffer(data, len, 4, 1024, img) || !img.pixels) {
        return 0;
    }
    Gfx::Texture tex = Gfx::CreateTexture();
    if (!tex) return 0;
    Gfx::BindTexture(tex);
    Gfx::TexImage2D(4, img.width, img.height, Gfx::Format::RGBA, img.pixels);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValue::Clamp);
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValue::Clamp);
    CachTexture = 0xFFFFFFFF;
    s.hudTex[id] = tex;
    return tex;
}

inline bool DrawSprite(int id, float x, float y, float w, float h,
                       float v0 = 0.0f, float v1 = 1.0f, float alpha = 1.0f) {
    Gfx::Texture tex = EnsureHudSprite(id);
    if (!tex) return false;
    const float xGL = ScreenXToGL(x);
    const float yGLTop = float(gWindow.GetRealHeight()) - y;
    Gfx::Enable(Gfx::Cap::Texture2D);
    TextureEnable = 1;
    Gfx::BindTexture(tex);
    CachTexture = 0xFFFFFFFF;
    Gfx::Color4f(1.0f, 1.0f, 1.0f, alpha);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    BufferedDraw::TexCoord2f(0.0f, v0); BufferedDraw::Vertex2f(xGL,     yGLTop);
    BufferedDraw::TexCoord2f(0.0f, v1); BufferedDraw::Vertex2f(xGL,     yGLTop - h);
    BufferedDraw::TexCoord2f(1.0f, v1); BufferedDraw::Vertex2f(xGL + w, yGLTop - h);
    BufferedDraw::TexCoord2f(1.0f, v0); BufferedDraw::Vertex2f(xGL + w, yGLTop);
    BufferedDraw::End();
    return true;
}

// Draws a pre-made circular 60x60 HD metallic skill orb from HudSprites::SkillAtlas (10x6 grid, IDs 1..60)
inline bool DrawSkillOrbSprite(float cxPx, float cyPxTop, float radiusPx, uint8_t skillId, float alpha, bool pressed) {
    if (skillId == 0 || skillId > 60) return false;
    Gfx::Texture tex = EnsureHudSprite(HudSprites::SkillAtlas);
    if (!tex) return false;
    const int idx = int(skillId) - 1;
    const int col = idx % 10;
    const int row = idx / 10;
    const float u0 = float(col) / 10.0f;
    const float u1 = float(col + 1) / 10.0f;
    const float v0 = float(row) / 6.0f;
    const float v1 = float(row + 1) / 6.0f;

    float cr = 1.0f, cg = 1.0f, cb = 1.0f;
    if (skillId == 47 && Hero) {
        const short helperType = AsCharacter(Hero)->Helper.Type;
        if (helperType != 1102 && helperType != 1103) { cr = 0.45f; cg = 0.45f; cb = 0.45f; }
    } else if (pressed) {
        cr = 1.0f; cg = 0.94f; cb = 0.80f;
    }

    const float r = pressed ? (radiusPx * 0.96f) : radiusPx;
    const float xGL = ScreenXToGL(cxPx - r);
    const float yGLTop = float(gWindow.GetRealHeight()) - (cyPxTop - r);
    const float sz = r * 2.0f;
    Gfx::Enable(Gfx::Cap::Texture2D);
    TextureEnable = 1;
    Gfx::BindTexture(tex);
    CachTexture = 0xFFFFFFFF;
    Gfx::Color4f(cr, cg, cb, alpha);
    BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
    BufferedDraw::TexCoord2f(u0, v0); BufferedDraw::Vertex2f(xGL,      yGLTop);
    BufferedDraw::TexCoord2f(u0, v1); BufferedDraw::Vertex2f(xGL,      yGLTop - sz);
    BufferedDraw::TexCoord2f(u1, v1); BufferedDraw::Vertex2f(xGL + sz, yGLTop - sz);
    BufferedDraw::TexCoord2f(u1, v0); BufferedDraw::Vertex2f(xGL + sz, yGLTop);
    BufferedDraw::End();
    return true;
}

inline Gfx::Texture EnsureClassPortraitTexture(int clsIdx) {
    auto& s = Get();
    const int c = (clsIdx >= 0 && clsIdx < 4) ? clsIdx : 1;
    if (s.portraitTex[c]) return s.portraitTex[c];
    if (s.portraitTried[c]) return 0;
    s.portraitTried[c] = true;

    size_t len = 0;
    const unsigned char* data = Portraits::Data(c, len);
    ImageCodec::Image img;
    if (!data || len == 0 || !ImageCodec::DecodePngBuffer(data, len, 4, 256, img) || !img.pixels) {
        return 0;
    }
    Gfx::Texture tex = Gfx::CreateTexture();
    if (!tex) return 0;
    Gfx::BindTexture(tex);
    Gfx::TexImage2D(4, img.width, img.height, Gfx::Format::RGBA, img.pixels);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValue::Clamp);
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValue::Clamp);
    CachTexture = 0xFFFFFFFF;
    s.portraitTex[c] = tex;
    return tex;
}

// ── Top-Left Character Status Card (Painted Class Portrait + Level/EXP + HP/MP/AG + FPS/Ping) ─
inline void RenderTopLeftStatusCard(float sh) {
    if (!CharacterAttribute) return;
    const TopLeftLayout tl = ComputeTopLeftLayout(sh);
    const BYTE* ca = reinterpret_cast<const BYTE*>(CharacterAttribute);
    const CharacterAttributeView view(CharacterAttribute);

    // 1) Real Painted Class Portrait (0=DW, 1=DK, 2=ELF, 3=MG)
    const int cls = Hero ? int(AsCharacter(Hero)->Class & 7) : int(ca[0x0B] & 7);
    const char* clsTag = (cls == 0) ? "DW" : (cls == 1 ? "DK" : (cls == 2 ? "ELF" : "MG"));

    FillRect(tl.avatarX - 2.0f, tl.avatarY - 1.0f, tl.avatarW + 4.0f, tl.avatarH + 4.0f, 0.0f, 0.0f, 0.0f, 0.48f);
    FillRect(tl.avatarX, tl.avatarY, tl.avatarW, tl.avatarH, 0.10f, 0.09f, 0.08f, 0.94f);
    if (Gfx::Texture pTex = EnsureClassPortraitTexture(cls)) {
        const float px0 = tl.avatarX + 2.0f;
        const float py0 = tl.avatarY + 2.0f;
        const float pw = tl.avatarW - 4.0f;
        const float ph = tl.avatarH - 4.0f;
        const float xGL = ScreenXToGL(px0);
        const float yGLTop = float(gWindow.GetRealHeight()) - py0;
        Gfx::Enable(Gfx::Cap::Texture2D);
        Gfx::BindTexture(pTex);
        CachTexture = 0xFFFFFFFF;
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
        BufferedDraw::TexCoord2f(0.0f, 0.0f); BufferedDraw::Vertex2f(xGL,      yGLTop);
        BufferedDraw::TexCoord2f(0.0f, 1.0f); BufferedDraw::Vertex2f(xGL,      yGLTop - ph);
        BufferedDraw::TexCoord2f(1.0f, 1.0f); BufferedDraw::Vertex2f(xGL + pw, yGLTop - ph);
        BufferedDraw::TexCoord2f(1.0f, 0.0f); BufferedDraw::Vertex2f(xGL + pw, yGLTop);
        BufferedDraw::End();
    } else {
        Label(tl.avatarX + tl.avatarW * 0.5f, tl.avatarY + tl.avatarH * 0.5f, clsTag, 0xffffe6a0);
    }
    StrokeRect(tl.avatarX, tl.avatarY, tl.avatarW, tl.avatarH, 2.0f, 0.86f, 0.72f, 0.42f, 0.95f);

    // 2) Level & EXP %
    DWORD curExp = 0, nextExp = 0;
    std::memcpy(&curExp, ca + 0x10, sizeof(DWORD));
    std::memcpy(&nextExp, ca + 0x34, sizeof(DWORD));
    float expPct = (nextExp > 0) ? (100.0f * float(curExp) / float(nextExp)) : 0.0f;
    if (expPct < 0.0f) expPct = 0.0f;
    if (expPct > 100.0f) expPct = 100.0f;

    char lvlBuf[64]{};
    std::snprintf(lvlBuf, sizeof(lvlBuf), "Level: %u   EXP: %.2f%%", (unsigned)view.Level(), expPct);
    LabelLeft(tl.barX, tl.lvlY, lvlBuf, 0xff84e4ff);

    // 3) HP Bar (Crimson)
    const DWORD curHP = gHeroVitals.GetCurrent(VITAL_LIFE);
    const DWORD maxHP = gHeroVitals.GetMax(VITAL_LIFE);
    const float hpFrac = (maxHP > 0) ? (curHP >= maxHP ? 1.0f : float(curHP) / float(maxHP)) : 0.0f;
    FillRect(tl.barX, tl.hpY, tl.barW, tl.barH, 0.10f, 0.04f, 0.05f, 0.88f);
    if (hpFrac > 0.0f) {
        FillRect(tl.barX + 1.5f, tl.hpY + 1.5f, (tl.barW - 3.0f) * hpFrac, tl.barH - 3.0f, 0.78f, 0.12f, 0.15f, 0.96f);
        FillRect(tl.barX + 1.5f, tl.hpY + 1.5f, (tl.barW - 3.0f) * hpFrac, (tl.barH - 3.0f) * 0.42f, 1.0f, 0.45f, 0.45f, 0.25f);
    }
    StrokeRect(tl.barX, tl.hpY, tl.barW, tl.barH, 1.2f, 0.72f, 0.62f, 0.44f, 0.82f);
    char hpTxt[40]{};
    std::snprintf(hpTxt, sizeof(hpTxt), "%lu/%lu", (unsigned long)curHP, (unsigned long)maxHP);
    Label(tl.barX + tl.barW * 0.5f, tl.hpY + tl.barH * 0.50f, hpTxt, 0xffffffff);

    // 4) MP Bar (Sapphire)
    const DWORD curMP = gHeroVitals.GetCurrent(VITAL_MANA);
    const DWORD maxMP = gHeroVitals.GetMax(VITAL_MANA);
    const float mpFrac = (maxMP > 0) ? (curMP >= maxMP ? 1.0f : float(curMP) / float(maxMP)) : 0.0f;
    FillRect(tl.barX, tl.mpY, tl.barW, tl.barH, 0.05f, 0.07f, 0.14f, 0.88f);
    if (mpFrac > 0.0f) {
        FillRect(tl.barX + 1.5f, tl.mpY + 1.5f, (tl.barW - 3.0f) * mpFrac, tl.barH - 3.0f, 0.14f, 0.36f, 0.86f, 0.96f);
        FillRect(tl.barX + 1.5f, tl.mpY + 1.5f, (tl.barW - 3.0f) * mpFrac, (tl.barH - 3.0f) * 0.42f, 0.55f, 0.78f, 1.0f, 0.25f);
    }
    StrokeRect(tl.barX, tl.mpY, tl.barW, tl.barH, 1.2f, 0.72f, 0.62f, 0.44f, 0.82f);
    char mpTxt[40]{};
    std::snprintf(mpTxt, sizeof(mpTxt), "%lu/%lu", (unsigned long)curMP, (unsigned long)maxMP);
    Label(tl.barX + tl.barW * 0.5f, tl.mpY + tl.barH * 0.50f, mpTxt, 0xffffffff);

    // 5) AG Bar (Violet)
    const DWORD curAG = gHeroVitals.GetCurrent(VITAL_AG);
    const DWORD maxAG = gHeroVitals.GetMax(VITAL_AG);
    const float agFrac = (maxAG > 0) ? (curAG >= maxAG ? 1.0f : float(curAG) / float(maxAG)) : 0.0f;
    const float agH = tl.barH;
    FillRect(tl.barX, tl.agY, tl.barW, agH, 0.09f, 0.05f, 0.14f, 0.88f);
    if (agFrac > 0.0f) {
        FillRect(tl.barX + 1.5f, tl.agY + 1.5f, (tl.barW - 3.0f) * agFrac, agH - 3.0f, 0.58f, 0.26f, 0.80f, 0.95f);
    }
    StrokeRect(tl.barX, tl.agY, tl.barW, agH, 1.2f, 0.72f, 0.62f, 0.44f, 0.82f);
    char agTxt[40]{};
    std::snprintf(agTxt, sizeof(agTxt), "AG %lu/%lu", (unsigned long)curAG, (unsigned long)maxAG);
    Label(tl.barX + tl.barW * 0.5f, tl.agY + agH * 0.50f, agTxt, 0xffffffff);

    // 6) Telemetry line: FPS | Ping | Battery
    DWORD pingMs = 0;
    const bool hasPing = gPing.GetMilliseconds(pingMs);
    int batPct = 100;
    bool batCharging = false;
    GetBatteryInfo(batPct, batCharging);
    char statBuf[96]{};
    if (hasPing) std::snprintf(statBuf, sizeof(statBuf), "FPS: %d  |  Ping: %lu ms  |  Pin: %d%%%s", int(FPS + 0.5f), (unsigned long)pingMs, batPct, batCharging ? "+" : "");
    else         std::snprintf(statBuf, sizeof(statBuf), "FPS: %d  |  Ping: --  |  Pin: %d%%%s", int(FPS + 0.5f), batPct, batCharging ? "+" : "");
    const DWORD pingCol = (!hasPing || pingMs < 100) ? 0xffb0f0a8 : (pingMs < 200 ? 0xff84e4ff : 0xff8888ff);
    LabelLeft(tl.avatarX + 2.0f, tl.fpsY, statBuf, pingCol);
}

// ── Top-Left Collapsible Tactical Mini-Map (Live TerrainWall + Entity Radar) ──
inline void EnsureMiniMapTexture() {
    auto& s = Get();
    const int world = gMapManager.GetCurrentMap();
    if (s.miniMapTex && s.miniMapWorld == world) return;

    static BYTE pixels[256 * 256 * 4];
    std::memset(pixels, 0, sizeof(pixels));
    auto wall = [](int x, int y) { return TerrainWall[(255 - y) * 256 + x]; };
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            BYTE* p = &pixels[(y * 256 + x) * 4];
            const BYTE w = wall(x, y);
            if (w & 0xFC) {
                p[0] = 8; p[1] = 10; p[2] = 14; p[3] = 232;
            } else {
                const bool edge = (x > 0 && (wall(x - 1, y) & 0xFC)) ||
                                  (x < 255 && (wall(x + 1, y) & 0xFC)) ||
                                  (y > 0 && (wall(x, y - 1) & 0xFC)) ||
                                  (y < 255 && (wall(x, y + 1) & 0xFC));
                if (edge) {
                    p[0] = 188; p[1] = 198; p[2] = 204; p[3] = 240;
                } else {
                    p[0] = 66; p[1] = 74; p[2] = 80; p[3] = 232;
                }
            }
        }
    }
    if (!s.miniMapTex) s.miniMapTex = Gfx::CreateTexture();
    Gfx::BindTexture(s.miniMapTex);
    Gfx::TexImage2D(4, 256, 256, Gfx::Format::RGBA, pixels);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValue::Nearest);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValue::Nearest);
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValue::Clamp);
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValue::Clamp);
    CachTexture = 0xFFFFFFFF;
    s.miniMapWorld = world;
}

inline void RenderTopLeftMiniMap(float sh) {
    auto& s = Get();
    if (!Hero) return;
    const TopLeftLayout tl = ComputeTopLeftLayout(sh);
    const CHARACTER* hc = AsCharacter(Hero);
    const int hx = int(hc->PositionX);
    const int hy = int(hc->PositionY);
    const char* mapName = GetMapName(gMapManager.GetCurrentMap());
    if (!mapName || !*mapName) mapName = "MU World";

    // Header bar ("Lorencia (141,127)" + collapse indicator)
    FillRect(tl.mapX, tl.mapY, tl.mapW, tl.mapHeaderH, 0.08f, 0.09f, 0.12f, 0.88f);
    StrokeRect(tl.mapX, tl.mapY, tl.mapW, tl.mapHeaderH, 1.2f, 0.65f, 0.62f, 0.54f, 0.85f);
    char hdr[64]{};
    std::snprintf(hdr, sizeof(hdr), "%.16s (%d,%d)", mapName, hx, hy);
    LabelLeft(tl.mapX + 6.0f, tl.mapY + tl.mapHeaderH * 0.52f, hdr, 0xfff0f0f0);
    Label(tl.mapX + tl.mapW - 11.0f, tl.mapY + tl.mapHeaderH * 0.52f, s.miniMapExpanded ? "-" : "+", 0xffffe484);

    if (!s.miniMapExpanded) return;

    EnsureMiniMapTexture();
    const float bodyY = tl.mapY + tl.mapHeaderH;
    FillRect(tl.mapX, bodyY, tl.mapW, tl.mapBodyH, 0.03f, 0.04f, 0.06f, 0.90f);

    // Draw zoomed TerrainWall map centered on Hero
    const float range = (s.miniMapZoom == 0) ? 40.0f : (s.miniMapZoom == 1 ? 64.0f : 96.0f);
    const float heroTileX = AsCharacter(Hero)->Object.Position[0] / 100.0f;
    const float heroTileY = AsCharacter(Hero)->Object.Position[1] / 100.0f;
    float u0 = (heroTileX - range) / 256.0f;
    float v0 = ((255.0f - heroTileY) - range) / 256.0f;
    const float span = (range * 2.0f) / 256.0f;
    if (u0 < 0.0f) u0 = 0.0f;
    if (v0 < 0.0f) v0 = 0.0f;
    if (u0 + span > 1.0f) u0 = 1.0f - span;
    if (v0 + span > 1.0f) v0 = 1.0f - span;

    if (s.miniMapTex) {
        const float xGL = ScreenXToGL(tl.mapX + 1.5f);
        const float yGLTop = float(gWindow.GetRealHeight()) - (bodyY + 1.5f);
        const float mw = tl.mapW - 3.0f;
        const float mh = tl.mapBodyH - 3.0f;
        Gfx::Enable(Gfx::Cap::Texture2D);
        Gfx::BindTexture(s.miniMapTex);
        CachTexture = 0xFFFFFFFF;
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 0.92f);
        BufferedDraw::Begin(BufferedDraw::Primitive::TriangleFan);
        BufferedDraw::TexCoord2f(u0,        v0);        BufferedDraw::Vertex2f(xGL,      yGLTop);
        BufferedDraw::TexCoord2f(u0,        v0 + span); BufferedDraw::Vertex2f(xGL,      yGLTop - mh);
        BufferedDraw::TexCoord2f(u0 + span, v0 + span); BufferedDraw::Vertex2f(xGL + mw, yGLTop - mh);
        BufferedDraw::TexCoord2f(u0 + span, v0);        BufferedDraw::Vertex2f(xGL + mw, yGLTop);
        BufferedDraw::End();
    }

    // Plot nearby monsters (red) and NPCs/players (gold/cyan)
    if (CharactersClient) {
        const BYTE* base = reinterpret_cast<const BYTE*>(CharactersClient);
        for (int i = 0; i < EntityView::Capacity; ++i) {
            const BYTE* ent = base + i * EntityView::Stride;
            if (ent == reinterpret_cast<const BYTE*>(Hero)) continue;
            const EntityView ev(ent);
            if (!ev.IsActive() || AsCharacter(ent)->Dead != 0) continue;
            const float ex = ev.X() / 100.0f;
            const float ey = 255.0f - (ev.Y() / 100.0f);
            const float fu = (ex / 256.0f - u0) / span;
            const float fv = (ey / 256.0f - v0) / span;
            if (fu < 0.03f || fu > 0.97f || fv < 0.03f || fv > 0.97f) continue;
            const float dx = tl.mapX + 2.0f + fu * (tl.mapW - 4.0f);
            const float dy = bodyY + 2.0f + fv * (tl.mapBodyH - 4.0f);
            if (ev.Kind() == EntityView::MonsterKind) {
                FillCircle(dx, dy, 2.2f, 0.95f, 0.24f, 0.24f, 0.92f);
            } else if (ev.Kind() == EntityView::PlayerKind) {
                FillCircle(dx, dy, 2.4f, 0.35f, 0.85f, 1.0f, 0.92f);
            } else {
                FillCircle(dx, dy, 2.4f, 1.0f, 0.86f, 0.30f, 0.92f);
            }
        }
    }

    // Plot Hero green dot
    {
        const float fu = (heroTileX / 256.0f - u0) / span;
        const float fv = ((255.0f - heroTileY) / 256.0f - v0) / span;
        const float dx = tl.mapX + 2.0f + fu * (tl.mapW - 4.0f);
        const float dy = bodyY + 2.0f + fv * (tl.mapBodyH - 4.0f);
        FillCircle(dx, dy, 3.6f, 0.25f, 1.0f, 0.42f, 0.98f);
        StrokeCircle(dx, dy, 4.2f, 1.0f, 1.0f, 1.0f, 1.0f, 0.90f);
    }

    // Zoom [-] and [+] buttons inside bottom-right of minimap
    FillRect(tl.zoomMinusX, tl.zoomY, tl.zoomSz, tl.zoomSz, 0.10f, 0.11f, 0.14f, 0.90f);
    StrokeRect(tl.zoomMinusX, tl.zoomY, tl.zoomSz, tl.zoomSz, 1.0f, 0.72f, 0.70f, 0.64f, 0.88f);
    Label(tl.zoomMinusX + tl.zoomSz * 0.5f, tl.zoomY + tl.zoomSz * 0.5f, "-", 0xffffffff);

    FillRect(tl.zoomPlusX, tl.zoomY, tl.zoomSz, tl.zoomSz, 0.10f, 0.11f, 0.14f, 0.90f);
    StrokeRect(tl.zoomPlusX, tl.zoomY, tl.zoomSz, tl.zoomSz, 1.0f, 0.72f, 0.70f, 0.64f, 0.88f);
    Label(tl.zoomPlusX + tl.zoomSz * 0.5f, tl.zoomY + tl.zoomSz * 0.5f, "+", 0xffffffff);

    StrokeRect(tl.mapX, bodyY, tl.mapW, tl.mapBodyH, 1.2f, 0.65f, 0.62f, 0.54f, 0.85f);
}

// ── Bottom-Center Modern Tabbed Chat Box (Matches Reference Screenshot) ───────
inline void RenderModernChatBox(float sw, float sh) {
    const auto& s = Get();
    const ChatBoxRect cb = ComputeChatBoxRect(sw, sh, s.chatExpanded);
    static const char* const kTabNames[6] = { "All", "System", "Chat", "Post", "Party", "Guild" };

    // 1) Active chat typing bar (soft translucent gray fill + muted gray border)
    if (InputEnable != 0) {
        FillRect(cb.x, cb.inputY, cb.w, cb.inputH, 0.10f, 0.11f, 0.12f, 0.70f);
        StrokeRect(cb.x, cb.inputY, cb.w, cb.inputH, 1.1f, 0.58f, 0.60f, 0.63f, 0.44f);

        const float textX = cb.x + 8.0f;
        const float textY = cb.inputY + cb.inputH * 0.50f;
        char typed[96]{};
        std::snprintf(typed, sizeof(typed), "%.72s", InputText[0]);
        const int typedLen = int(std::strlen(typed));
        if (typedLen > 0) {
            LabelLeft(textX, textY, typed, 0xffffffff);
        }

        // Smooth blinking vertical text cursor right after the last typed character
        if (((Platform::GetTimer().Ticks() / 500) % 2) == 0) {
            float textW = 0.0f;
            if (typedLen > 0 && gFont.GetTextDC()) {
                SIZE sz{ 0, 0 };
                gFont.MeasureText(gFont.GetTextDC(), typed, typedLen, &sz);
                textW = float(sz.cx);
            }
            float caretX = textX + textW + 1.5f;
            const float maxCaretX = cb.sendX - 6.0f;
            if (caretX > maxCaretX) caretX = maxCaretX;
            const float padY = cb.inputH * 0.20f;
            FillRect(caretX, cb.inputY + padY, 1.8f, cb.inputH - padY * 2.0f, 1.0f, 1.0f, 1.0f, 0.96f);
        }

        FillRect(cb.sendX, cb.inputY + 2.0f, cb.sendW, cb.inputH - 4.0f, 0.24f, 0.26f, 0.29f, 0.80f);
        StrokeRect(cb.sendX, cb.inputY + 2.0f, cb.sendW, cb.inputH - 4.0f, 1.0f, 0.60f, 0.62f, 0.65f, 0.48f);
        Label(cb.sendX + cb.sendW * 0.5f, cb.inputY + cb.inputH * 0.50f, "SEND", 0xffffffff);

        FillRect(cb.cancelX, cb.inputY + 2.0f, cb.cancelW, cb.inputH - 4.0f, 0.26f, 0.20f, 0.21f, 0.78f);
        StrokeRect(cb.cancelX, cb.inputY + 2.0f, cb.cancelW, cb.inputH - 4.0f, 1.0f, 0.60f, 0.62f, 0.65f, 0.44f);
        Label(cb.cancelX + cb.cancelW * 0.5f, cb.inputY + cb.inputH * 0.50f, "X", 0xffffffff);
    }

    // 2) Tab Header Strip (soft translucent gray)
    FillRect(cb.x, cb.y, cb.w, cb.tabH, 0.11f, 0.12f, 0.13f, 0.64f);
    for (int i = 0; i < 6; ++i) {
        const float tx = cb.x + float(i) * cb.tabW;
        const bool active = (s.chatTab == i);
        if (active) {
            FillRect(tx, cb.y, cb.tabW, cb.tabH, 0.30f, 0.32f, 0.35f, 0.78f);
            FillRect(tx, cb.y, cb.tabW, 1.6f, 0.74f, 0.76f, 0.79f, 0.64f);
        } else if (i > 0) {
            FillRect(tx, cb.y + 4.0f, 1.0f, cb.tabH - 8.0f, 0.55f, 0.57f, 0.60f, 0.30f);
        }
        Label(tx + cb.tabW * 0.5f, cb.y + cb.tabH * 0.50f, kTabNames[i], active ? 0xffffffff : 0xffc4c8cc);
    }
    // Collapse/expand toggle on right of tab bar
    FillRect(cb.toggleX, cb.y, cb.toggleW, cb.tabH, 0.15f, 0.16f, 0.18f, 0.70f);
    Label(cb.toggleX + cb.toggleW * 0.5f, cb.y + cb.tabH * 0.50f, s.chatExpanded ? "-" : "+", 0xffdce0e4);
    StrokeRect(cb.x, cb.y, cb.w, cb.tabH, 1.0f, 0.58f, 0.60f, 0.63f, 0.40f);

    if (!s.chatExpanded) return;

    // 3) Translucent Soft Gray Message Body
    FillRect(cb.x, cb.bodyY, cb.w, cb.bodyH, 0.09f, 0.10f, 0.11f, 0.54f);
    StrokeRect(cb.x, cb.bodyY, cb.w, cb.bodyH, 1.0f, 0.58f, 0.60f, 0.63f, 0.38f);

    // Subtle scroll rail on right edge
    FillRect(cb.x + cb.w - 5.0f, cb.bodyY + 4.0f, 2.5f, cb.bodyH - 8.0f, 0.60f, 0.62f, 0.65f, 0.32f);

    // Collect up to 5 latest matching lines
    constexpr int kVisibleLines = 5;
    int shownIdx[kVisibleLines]{};
    int shownCount = 0;
    for (int back = 0; back < s.chatCount && shownCount < kVisibleLines; ++back) {
        const int idx = (s.chatWrite - 1 - back + State::kMaxChatLines) % State::kMaxChatLines;
        const ChatEntry& e = s.chatLog[idx];
        if (!e.text[0]) continue;
        bool match = (s.chatTab == 0) ||
                     (s.chatTab == 1 && e.channel == 1) ||
                     (s.chatTab == 2 && (e.channel == 2 || e.channel == 6)) ||
                     (s.chatTab == 3 && e.channel == 3) ||
                     (s.chatTab == 4 && e.channel == 4) ||
                     (s.chatTab == 5 && e.channel == 5);
        if (match) shownIdx[shownCount++] = idx;
    }

    const float lineStep = (cb.bodyH - sh * 0.016f) / float(kVisibleLines);
    const float topPad = cb.bodyY + sh * 0.012f;
    // Render oldest-of-the-5 at top, newest at bottom using exact MU 0.97k ABGR colors
    for (int r = 0; r < shownCount; ++r) {
        const ChatEntry& e = s.chatLog[shownIdx[shownCount - 1 - r]];
        DWORD col = 0xffc8dce6u; // Default MU Normal Chat (mode 3)
        if (e.channel == 3) {
            col = 0xff32e2ffu;       // Post: warm gold (ABGR)
        } else {
            switch (e.mode) {
                case 0: col = 0xff32c8ffu; break; // Whisper: MU golden-yellow (0x9632C8FF)
                case 1: col = 0xffff9664u; break; // System default: exact MU blue (Chat.cpp case 1)
                case 2: col = 0xff001effu; break; // System error/alert: exact MU red (Chat.cpp case 2)
                case 3: col = 0xffc8dce6u; break; // Normal Chat: exact MU off-white (Chat.cpp case 3)
                case 4: col = 0xffffc800u; break; // Party: MU cyan-blue (0x96FFC800)
                case 5: col = 0xff96ff00u; break; // Guild: MU mint green (0xC896FF00)
                default: col = 0xffff9664u; break;
            }
        }

        char trimmed[68]{};
        std::snprintf(trimmed, sizeof(trimmed), "%.64s", e.text);
        LabelLeft(cb.x + 8.0f, topPad + (float(r) + 0.5f) * lineStep, trimmed, col);
    }
}

inline void RenderMenuDrawer(float sw, float sh) {
    const auto& s = Get();
    if (!s.menuDrawerOpen) return;
    const DrawerRect dr = ComputeDrawerRect(sw, sh);

    FillRect(dr.x - 4.0f, dr.y - 2.0f, dr.w + 8.0f, dr.h + 8.0f, 0.0f, 0.0f, 0.0f, 0.32f);
    FillRect(dr.x, dr.y, dr.w, dr.h, 0.10f, 0.11f, 0.12f, 0.72f);
    StrokeRect(dr.x, dr.y, dr.w, dr.h, 1.2f, 0.58f, 0.60f, 0.63f, 0.44f);

    for (const auto& item : s.drawerItems) {
        float x0, y0, w, h;
        ComputeDrawerItemRect(dr, item, x0, y0, w, h);
        bool lit = false;
        if (item.action == Action::VirtualKey) {
            if (item.param == 'P' && PartyOpened) lit = true;
            else if (item.param == 'G' && GuildOpened) lit = true;
        } else if (item.action == Action::ToggleCombatHud && !s.combatHudVisible) {
            lit = true;
        } else if (item.action == Action::ToggleKeyboard && s.keyboardOpen) {
            lit = true;
        } else if (item.action == Action::ToggleClassicBar && !s.modernHud) {
            lit = true;
        } else if (item.action == Action::ToggleMuHelperUI && g_MuHelperUI.IsOpen()) {
            lit = true;
        } else if (item.action == Action::CycleGraphicsQuality && GetGraphicsQualityLevel() == 0) {
            lit = true;
        }
        const bool isEsc = (item.action == Action::VirtualKey && item.param == 27);
        const float bgR = isEsc ? 0.28f : (lit ? 0.30f : 0.16f);
        const float bgG = isEsc ? 0.16f : (lit ? 0.32f : 0.17f);
        const float bgB = isEsc ? 0.16f : (lit ? 0.35f : 0.19f);
        FillRect(x0, y0, w, h, bgR, bgG, bgB, lit ? 0.86f : 0.72f);
        FillRect(x0 + 1.5f, y0 + 1.5f, w - 3.0f, h * 0.35f, 1.0f, 1.0f, 1.0f, 0.05f);
        StrokeRect(x0, y0, w, h, lit ? 1.4f : 1.0f,
                   lit ? 0.80f : 0.58f, lit ? 0.82f : 0.60f, lit ? 0.85f : 0.63f,
                   lit ? 0.72f : 0.40f);
        const char* caption = (item.action == Action::CycleGraphicsQuality) ? GetGraphicsQualityLabel() : item.label;
        Label(x0 + w * 0.5f, y0 + h * 0.50f, caption, lit ? 0xffffffff : 0xffe4e6ea);
    }
}

inline void RenderSkillPicker(float sw, float sh) {
    const auto& s = Get();
    if (!s.skillPickerOpen) return;
    const PickerRect pr = ComputePickerRect(sw, sh);

    FillRect(pr.x - 5.0f, pr.y - 3.0f, pr.w + 10.0f, pr.h + 10.0f, 0.0f, 0.0f, 0.0f, 0.48f);
    FillRect(pr.x, pr.y, pr.w, pr.h, 0.05f, 0.06f, 0.10f, 0.94f);
    FillRect(pr.x, pr.y, pr.w, pr.headerH, 0.12f, 0.10f, 0.07f, 0.95f);
    FillRect(pr.x, pr.y + pr.headerH - 1.5f, pr.w, 1.5f, 0.90f, 0.74f, 0.34f, 0.75f);
    StrokeRect(pr.x, pr.y, pr.w, pr.h, 2.0f, 0.90f, 0.76f, 0.38f, 0.95f);

    char title[40]{};
    std::snprintf(title, sizeof(title), "SKILL WHEEL  -  SLOT %d / 5", s.skillPickerTarget);
    Label(pr.x + pr.w * 0.47f, pr.y + pr.headerH * 0.50f, title, 0xffffe8a0);

    FillRect(pr.closeX, pr.closeY, pr.closeW, pr.closeH, 0.44f, 0.14f, 0.14f, 0.92f);
    StrokeRect(pr.closeX, pr.closeY, pr.closeW, pr.closeH, 1.4f, 0.95f, 0.72f, 0.38f, 0.90f);
    Label(pr.closeX + pr.closeW * 0.5f, pr.closeY + pr.closeH * 0.5f, "X", 0xffffffff);

    for (int i = 0; i < kSkillSlotCount; ++i) {
        const int hk = i + 1;
        const bool active = (s.skillPickerTarget == hk);
        const float tx = pr.tabX[i];
        const float ty = pr.tabY;
        FillRect(tx, ty, pr.tabW, pr.tabH,
                 active ? 0.38f : 0.11f, active ? 0.27f : 0.13f, active ? 0.09f : 0.19f,
                 active ? 0.96f : 0.85f);
        StrokeRect(tx, ty, pr.tabW, pr.tabH, active ? 2.2f : 1.2f,
                   active ? 1.0f : 0.72f, active ? 0.86f : 0.60f, active ? 0.34f : 0.34f, 0.95f);

        const int boundSlot = FindSlotForHotkey(hk);
        const uint8_t boundId = (boundSlot >= 0) ? GetSkillIdAtSlot(boundSlot) : 0;
        if (boundId != 0) {
            const float iconH = pr.tabH - 6.0f;
            if (!DrawSkillOrbSprite(tx + 4.0f + iconH * 0.5f, ty + pr.tabH * 0.5f, iconH * 0.5f, boundId, 1.0f, false)) {
                const float iconW = iconH * (28.0f / 31.0f);
                DrawSkillIconRect(tx + 4.0f, ty + 3.0f, iconW, iconH, boundId, 1.0f);
            }
            char num[4] = { 'S', char('0' + hk), 0, 0 };
            Label(tx + pr.tabW * 0.72f, ty + pr.tabH * 0.50f, num, active ? 0xfffff080 : 0xffffffff);
        } else {
            char num[6] = { 'S', 'L', 'O', 'T', char('0' + hk), 0 };
            Label(tx + pr.tabW * 0.5f, ty + pr.tabH * 0.50f, num, active ? 0xfffff080 : 0xffcfd5e0);
        }
    }

    FillRect(pr.clrX, pr.clrY, pr.clrW, pr.clrH, 0.42f, 0.13f, 0.13f, 0.90f);
    StrokeRect(pr.clrX, pr.clrY, pr.clrW, pr.clrH, 1.4f, 0.94f, 0.54f, 0.44f, 0.88f);
    Label(pr.clrX + pr.clrW * 0.5f, pr.clrY + pr.clrH * 0.52f, "CLR");

    int learned[20]{};
    const int count = CollectLearnedSkillSlots(learned);
    if (count == 0) {
        Label(pr.x + pr.w * 0.5f, pr.y + pr.h * 0.65f, "NO LEARNED SKILLS", 0xffcccccc);
        return;
    }

    const int currentBoundSlot = FindSlotForHotkey(s.skillPickerTarget);
    for (int idx = 0; idx < count; ++idx) {
        const int slot = learned[idx];
        const uint8_t skillId = GetSkillIdAtSlot(slot);
        const uint8_t boundHk = GetHotkeyForSlot(slot);
        const bool isTarget = (slot == currentBoundSlot);

        const int col = idx % pr.cols;
        const int row = idx / pr.cols;
        const float cx0 = pr.gridX + float(col) * (pr.cellW + pr.gap);
        const float cy0 = pr.gridY + float(row) * (pr.cellH + pr.gap);

        if (isTarget) {
            FillRect(cx0 - 2.0f, cy0 - 2.0f, pr.cellW + 4.0f, pr.cellH + 4.0f, 1.0f, 0.84f, 0.28f, 0.28f);
        }
        FillRect(cx0, cy0, pr.cellW, pr.cellH, 0.08f, 0.10f, 0.15f, 0.95f);
        const float cellR = (pr.cellW < pr.cellH ? pr.cellW : pr.cellH) * 0.44f;
        if (!DrawSkillOrbSprite(cx0 + pr.cellW * 0.5f, cy0 + pr.cellH * 0.5f, cellR, skillId, 1.0f, false)) {
            DrawSkillIconRect(cx0 + 3.0f, cy0 + 3.0f, pr.cellW - 6.0f, pr.cellH - 6.0f, skillId, 1.0f);
        }
        StrokeRect(cx0, cy0, pr.cellW, pr.cellH, isTarget ? 2.6f : 1.3f,
                   isTarget ? 1.0f : 0.78f, isTarget ? 0.88f : 0.65f, isTarget ? 0.30f : 0.36f,
                   isTarget ? 1.0f : 0.72f);

        if (boundHk >= 1 && boundHk <= 9) {
            const float badgeR = pr.cellW * 0.17f;
            char hkTxt[2] = { char('0' + boundHk), 0 };
            RenderCornerBadge(cx0 + pr.cellW - badgeR - 2.0f, cy0 + pr.cellH - badgeR - 2.0f, badgeR, hkTxt, isTarget);
        }
    }
}

} // namespace DrawDetail

// Called inside GL_Begin2D() .. GL_End2D()
inline void Render() {
    if (!IsEnabled()) return;
    auto& s = Get();
    const bool inGame = (SceneFlag == 5);
    const bool panelOpen = AnyPanelOpen();
    const bool leftPanelOpen = LeftPanelOpen();
    const bool leftVisible = ShowLeftHud();
    const bool rightVisible = ShowCombatControls();
    float sw = 640.0f, sh = 480.0f;
    ScreenSize(sw, sh);

    Gfx::Enable(Gfx::Cap::Blend);
    Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
    Gfx::Disable(Gfx::Cap::DepthTest);

    // 1) Top-Left Character Status Card + Collapsible Tactical Mini-Map + Bottom-Center Tabbed Chat Box
    if (inGame && s.modernHud) {
        if (!leftPanelOpen) DrawDetail::RenderTopLeftStatusCard(sh);
        if (leftVisible) {
            if (!leftPanelOpen) DrawDetail::RenderTopLeftMiniMap(sh);
            DrawDetail::RenderModernChatBox(sw, sh);
        }
    }

    // 2) Bottom-Left Virtual Joystick (HD ExodusMU ring + glass thumb knob)
    if (leftVisible) {
        float jx = 0.0f, jy = 0.0f;
        JoystickCenterPx(s, sh, jx, jy);
        const float jr = s.joyRadiusH * sh;

        if (!DrawDetail::DrawSprite(HudSprites::JoyBack, jx - jr, jy - jr, jr * 2.0f, jr * 2.0f,
                                    0.0f, 1.0f, s.joyActive ? 0.96f : 0.78f)) {
            DrawDetail::FillCircle(jx, jy, jr, 0.04f, 0.05f, 0.07f, s.joyActive ? 0.42f : 0.24f);
            DrawDetail::StrokeCircle(jx, jy, jr, 1.6f, 0.78f, 0.76f, 0.70f, s.joyActive ? 0.65f : 0.34f);
        }

        const float kx = jx + s.joyDx * jr * 0.54f;
        const float ky = jy + s.joyDy * jr * 0.54f;
        const float kr = jr * 0.44f;
        if (!DrawDetail::DrawSprite(HudSprites::JoyThumb, kx - kr, ky - kr, kr * 2.0f, kr * 2.0f,
                                    0.0f, 1.0f, s.joyActive ? 1.0f : 0.88f)) {
            DrawDetail::DrawGlassOrb(kx, ky, kr, s.joyActive, s.joyActive, 0.14f, 0.15f, 0.18f);
        }
    }

    const int activeHeroSkillSlot = inGame ? GetCurrentHeroSkillSlot() : -1;

    // 3) All HUD Buttons
    for (const auto& b : s.buttons) {
        if (b.inGameOnly && !inGame) continue;
        if (b.outOfGameOnly && inGame) continue;
        const bool isRightAnchor = (b.anchor == Anchor::BottomRight || b.anchor == Anchor::TopRight);
        if (b.inGameOnly && isRightAnchor && panelOpen) continue;
        if (b.inGameOnly && !isRightAnchor && leftPanelOpen) continue;
        if (b.isCombat && !(isRightAnchor ? rightVisible : leftVisible)) continue;
        // Helper icons + battery indicator beside HP bar only show in Modern HUD mode
        if ((b.visual == Visual::HelperSword || b.visual == Visual::HelperGear ||
             b.visual == Visual::HelperAutoPlay || b.visual == Visual::HelperBattery) && !s.modernHud) {
            continue;
        }

        float bx = 0.0f, by = 0.0f;
        ButtonCenterPx(b, sw, sh, bx, by);

        bool panelActive = false;
        if (b.action == Action::VirtualKey) {
            if (b.param == 'C' && CharacterOpened) panelActive = true;
            else if (b.param == 'I' && InventoryOpened) panelActive = true;
            else if (b.param == 'M' && gMoveList.IsOpen()) panelActive = true;
        }
        const bool isAuto = (b.action == Action::ToggleAutoFarm);
        const bool helperActive = MUHelper::g_MuHelper.IsActive();
        bool lit = b.pressed || panelActive ||
                   (b.action == Action::ToggleMenuDrawer && s.menuDrawerOpen) ||
                   (b.action == Action::ToggleSkillPicker && s.skillPickerOpen) ||
                   (b.action == Action::ToggleMuHelperUI && g_MuHelperUI.IsOpen()) ||
                   (b.action == Action::ToggleCombatHud && !s.combatHudVisible) ||
                   (isAuto && helperActive);

        if (b.visual == Visual::PotionSquare) {
            const float bw = b.wH * sh, bh = b.hH * sh;
            const float x0 = bx - bw * 0.5f, y0 = by - bh * 0.5f;
            DrawDetail::FillRect(x0 - 2.0f, y0 - 1.0f, bw + 4.0f, bh + 4.0f, 0.0f, 0.0f, 0.0f, 0.38f);
            DrawDetail::FillRect(x0 + 2.0f, y0 + 2.0f, bw - 4.0f, bh - 4.0f, 0.06f, 0.07f, 0.09f, b.pressed ? 0.90f : 0.76f);
            if (!DrawDetail::DrawSprite(HudSprites::PotionFrame, x0 - 1.0f, y0 - 1.0f, bw + 2.0f, bh + 2.0f,
                                        0.0f, 1.0f, b.pressed ? 1.0f : 0.92f)) {
                DrawDetail::StrokeRect(x0, y0, bw, bh, b.pressed ? 2.2f : 1.5f,
                                       b.pressed ? 1.0f : 0.72f, b.pressed ? 0.86f : 0.68f, b.pressed ? 0.36f : 0.58f, 0.90f);
            }
        } else if (b.visual == Visual::Pill) {
            const float bw = b.wH * sh, bh = b.hH * sh;
            const float x0 = bx - bw * 0.5f, y0 = by - bh * 0.5f;
            DrawDetail::FillRect(x0, y0, bw, bh, 0.14f, 0.12f, 0.10f, 0.84f);
            DrawDetail::StrokeRect(x0, y0, bw, bh, 1.4f, 0.88f, 0.74f, 0.38f, 0.90f);
            DrawDetail::Label(bx, by, b.label, 0xfffff0c0);
        } else if (b.visual == Visual::MainTargetOrb) {
            const float br = b.wH * sh;
            const uint8_t activeId = (activeHeroSkillSlot >= 0) ? GetSkillIdAtSlot(activeHeroSkillSlot) : 0;
            if (activeId != 0 && DrawDetail::DrawSkillOrbSprite(bx, by, br, activeId, b.pressed ? 1.0f : 0.95f, b.pressed)) {
                if (b.pressed) {
                    DrawDetail::StrokeCircle(bx, by, br + 1.5f, 2.8f, 1.0f, 0.84f, 0.34f, 0.78f);
                }
            } else {
                const bool drewBase = DrawDetail::DrawSprite(HudSprites::MainTarget, bx - br, by - br, br * 2.0f, br * 2.0f,
                                                             0.0f, 1.0f, b.pressed ? 1.0f : 0.92f);
                if (!drewBase) {
                    DrawDetail::DrawGlassOrb(bx, by, br, b.pressed, b.pressed, 0.08f, 0.09f, 0.12f);
                }
                if (activeId != 0) {
                    DrawDetail::DrawSkillIconCircle(bx, by, br * 0.82f, activeId, b.pressed ? 1.0f : 0.90f, b.pressed);
                    DrawDetail::StrokeCircle(bx, by, br * 0.94f, b.pressed ? 3.0f : 2.0f, 0.92f, 0.78f, 0.42f, 0.92f);
                } else if (!drewBase) {
                    DrawDetail::DrawCrosshairGlyph(bx, by, br);
                }
            }
        } else if (b.visual == Visual::SkillOrb) {
            const float br = b.wH * sh;
            const int boundSlot = FindSlotForHotkey(b.param);
            const uint8_t skillId = (boundSlot >= 0) ? GetSkillIdAtSlot(boundSlot) : 0;
            const bool isSelected = (boundSlot >= 0 && boundSlot == activeHeroSkillSlot);
            if (s.skillPickerOpen && s.skillPickerTarget == b.param) lit = true;

            if (skillId != 0) {
                const bool goldGlow = lit || isSelected;
                if (goldGlow) {
                    DrawDetail::StrokeCircle(bx, by, br + 2.5f, 3.0f, 1.0f, 0.84f, 0.28f, 0.50f);
                }
                if (!DrawDetail::DrawSkillOrbSprite(bx, by, br, skillId, lit ? 1.0f : 0.95f, b.pressed)) {
                    if (!DrawDetail::DrawSprite(HudSprites::SkillOrb, bx - br, by - br, br * 2.0f, br * 2.0f, 0.0f, 1.0f, 0.94f)) {
                        DrawDetail::FillCircle(bx, by, br, 0.06f, 0.07f, 0.10f, 0.90f);
                    }
                    DrawDetail::DrawSkillIconCircle(bx, by, br * 0.82f, skillId, lit ? 1.0f : 0.94f, b.pressed);
                    DrawDetail::StrokeCircle(bx, by, br * 0.94f, goldGlow ? 2.6f : 1.8f,
                        goldGlow ? 1.0f : 0.78f, goldGlow ? 0.86f : 0.70f, goldGlow ? 0.32f : 0.48f, 0.94f);
                }
                DrawDetail::RenderCornerBadge(bx + br * 0.68f, by + br * 0.68f, br * 0.30f, b.label, isSelected);
            } else {
                if (!DrawDetail::DrawSprite(HudSprites::SkillOrb, bx - br, by - br, br * 2.0f, br * 2.0f,
                                            0.0f, 1.0f, lit ? 1.0f : 0.86f)) {
                    DrawDetail::DrawGlassOrb(bx, by, br, lit, b.pressed, 0.08f, 0.08f, 0.10f);
                }
                if (lit) DrawDetail::StrokeCircle(bx, by, br, 2.2f, 1.0f, 0.86f, 0.36f, 0.88f);
            }
        } else {
            // HD sprite mapping for Top-Right (MOVE/CHAR/BAG/Menu), Mid-Right (CHAT),
            // Top-Left (Swords/Gear/Play-Pause/Battery), and Bottom-Right (Reset/Pick)
            const float br = b.wH * sh;
            bool drewSprite = false;

            // 1) Top-Right 4 metallic buttons + Mid-Right CHAT (2-state 78x156 strips with built-in banner)
            int topSpr = -1;
            if (b.visual == Visual::TopMove)         topSpr = HudSprites::TopMove;
            else if (b.visual == Visual::TopChar)    topSpr = HudSprites::TopChar;
            else if (b.visual == Visual::TopBag)     topSpr = HudSprites::TopBag;
            else if (b.visual == Visual::TopMenu)    topSpr = HudSprites::TopMenu;
            else if (b.visual == Visual::ChatBubble) topSpr = HudSprites::ChatBubble;

            if (topSpr >= 0) {
                const float sz = br * 2.22f;
                const float v0 = (b.pressed || lit) ? 0.5f : 0.0f;
                const float v1 = (b.pressed || lit) ? 1.0f : 0.5f;
                drewSprite = DrawDetail::DrawSprite(topSpr, bx - sz * 0.5f, by - sz * 0.5f, sz, sz, v0, v1, 1.0f);
            } else if (b.visual == Visual::HelperSword || b.visual == Visual::HelperGear ||
                       b.visual == Visual::HelperAutoPlay || b.visual == Visual::HelperBattery) {
                // 2) Top-Left 4 mini orbs (3-state 34x102 strips)
                int hSpr = HudSprites::HelperSword;
                if (b.visual == Visual::HelperGear)         hSpr = HudSprites::HelperGear;
                else if (b.visual == Visual::HelperAutoPlay) hSpr = helperActive ? HudSprites::HelperPause : HudSprites::HelperPlay;
                else if (b.visual == Visual::HelperBattery)  hSpr = HudSprites::HelperBattery;
                const int st = b.pressed ? 2 : (lit ? 1 : 0);
                const float v0 = float(st) / 3.0f;
                const float v1 = float(st + 1) / 3.0f;
                const float sz = br * 2.15f;
                drewSprite = DrawDetail::DrawSprite(hSpr, bx - sz * 0.5f, by - sz * 0.5f, sz, sz, v0, v1, 1.0f);
            } else if (b.visual == Visual::ActionReset || b.visual == Visual::ActionPickHand) {
                // 3) Bottom-Right Reset & Pick Hand (single-frame 60x60 HD orbs)
                const int aSpr = (b.visual == Visual::ActionReset) ? HudSprites::ActionReset : HudSprites::ActionPick;
                const float sz = br * (b.pressed ? 1.92f : 2.10f);
                drewSprite = DrawDetail::DrawSprite(aSpr, bx - sz * 0.5f, by - sz * 0.5f, sz, sz,
                                                    0.0f, 1.0f, b.pressed ? 0.85f : 0.98f);
            }

            if (!drewSprite) {
                float tr = 0.09f, tg = 0.09f, tb = 0.12f;
                if (b.visual == Visual::HelperAutoPlay) {
                    tr = helperActive ? 0.68f : 0.26f;
                    tg = helperActive ? 0.38f : 0.16f;
                    tb = helperActive ? 0.08f : 0.08f;
                } else if (b.visual == Visual::ActionReset || b.visual == Visual::ActionPickHand) {
                    tr = 0.16f; tg = 0.12f; tb = 0.09f;
                }
                DrawDetail::DrawGlassOrb(bx, by, br, lit, b.pressed, tr, tg, tb, isAuto && helperActive);
                DrawDetail::DrawTopIconGlyph(bx, by, br, b.visual, lit);
            }

            if (b.visual == Visual::HelperBattery) {
                int batPct = 100;
                bool batCharging = false;
                GetBatteryInfo(batPct, batCharging);
                char batTxt[12]{};
                std::snprintf(batTxt, sizeof(batTxt), "%d%%%s", batPct, batCharging ? "+" : "");
                const float capY = by + br + sh * 0.012f;
                const DWORD batCol = (batPct <= 20) ? 0xff5868ff : (batPct <= 40 ? 0xff58d8ff : 0xff88f098);
                DrawDetail::Label(bx, capY, batTxt, batCol);
            } else if (!drewSprite && b.label && b.label[0]) {
                const float capY = by + br + sh * 0.011f;
                const float capW = br * 2.15f;
                const float capH = sh * 0.019f;
                DrawDetail::FillRect(bx - capW * 0.5f, capY - capH * 0.5f, capW, capH, 0.04f, 0.04f, 0.06f, 0.72f);
                DrawDetail::Label(bx, capY, b.label, lit ? 0xfffff090 : 0xffe8e4d8);
            }
        }
    }

    // 3.5) Real 3D Quick-Potion Models + Inventory-Style Bitmap Quantities (empty when none in bag)
    if (ShouldRenderMobileQuickPotions()) {
        Render_MobileQuickPotions3D();

        Gfx::Enable(Gfx::Cap::Texture2D);
        TextureEnable   = 1;
        AlphaBlendType  = 0;
        AlphaTestEnable = 0;
        CachTexture     = 0xFFFFFFFF;
        GL_SetBlendSrcOver(1);
        Gfx::Disable(Gfx::Cap::DepthTest);
        for (int potIdx = 0; potIdx < 3; ++potIdx) {
            if (Item_FindQuickSlotByCategory(potIdx) == -1) continue;
            const int potCount = sub_482E40(potIdx);
            if (potCount <= 0) continue;
            float uiX = 0.0f, uiY = 0.0f, uiW = 20.0f, uiH = 20.0f;
            if (!GetQuickPotionSlotUiRect(potIdx, uiX, uiY, uiW, uiH)) continue;

            char digits[16]{};
            const int len = std::snprintf(digits, sizeof(digits), "%d", potCount);
            const float numW = 9.0f;
            const float numH = 10.0f;
            const float rightEdge = uiX + uiW - 1.5f;
            const float numX = rightEdge - numW * (0.2f * float(len > 0 ? len : 1) + 0.3f);
            const float numY = uiY + uiH - numH - 1.5f;

            Gfx::Color3f(1.0f, 0.9f, 0.7f);
            RenderNumber2D(numX, numY, potCount, numW, numH);
        }
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        Gfx::Enable(Gfx::Cap::Blend);
        Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
        Gfx::Disable(Gfx::Cap::DepthTest);
        CachTexture = 0xFFFFFFFF;
    }

    // 4) Overlays (Player Command Bar, Menu Drawer, 5-Slot Skill Picker & Shop/Trade Quick-Tap Pill)
    if (inGame && HasActivePlayerTarget()) {
        float px0 = 0, py0 = 0, pw = 0, ph = 0;
        PlayerActionBarRect(sw, sh, px0, py0, pw, ph);
        Gfx::Disable(Gfx::Cap::Texture2D);
        Gfx::Enable(Gfx::Cap::Blend);
        Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
        DrawDetail::FillRect(px0, py0, pw, ph, 0.12f, 0.13f, 0.15f, 0.94f);
        DrawDetail::StrokeRect(px0, py0, pw, ph, 2.0f, 0.58f, 0.60f, 0.64f, 0.95f);
        DrawDetail::Label(px0 + pw * 0.5f, py0 + ph * 0.22f, s.targetPlayerName, 0xfff8e498);

        const float btnY = py0 + ph * 0.46f;
        const float btnH = ph * 0.46f;
        const float pad = pw * 0.025f;
        const float gap = pw * 0.018f;
        const float closeW = pw * 0.11f;
        const float cmdW = (pw - pad * 2.0f - closeW - gap * 3.0f) / 3.0f;
        const float xTrade = px0 + pad;
        const float xParty = xTrade + cmdW + gap;
        const float xGuild = xParty + cmdW + gap;
        const float xClose = xGuild + cmdW + gap;

        DrawDetail::FillRect(xTrade, btnY, cmdW, btnH, 0.22f, 0.24f, 0.27f, 0.96f);
        DrawDetail::StrokeRect(xTrade, btnY, cmdW, btnH, 1.5f, 0.56f, 0.58f, 0.62f, 0.9f);
        DrawDetail::Label(xTrade + cmdW * 0.5f, btnY + btnH * 0.5f, "GIAO DICH", 0xffffffff);

        DrawDetail::FillRect(xParty, btnY, cmdW, btnH, 0.22f, 0.24f, 0.27f, 0.96f);
        DrawDetail::StrokeRect(xParty, btnY, cmdW, btnH, 1.5f, 0.56f, 0.58f, 0.62f, 0.9f);
        DrawDetail::Label(xParty + cmdW * 0.5f, btnY + btnH * 0.5f, "PARTY", 0xffffffff);

        DrawDetail::FillRect(xGuild, btnY, cmdW, btnH, 0.22f, 0.24f, 0.27f, 0.96f);
        DrawDetail::StrokeRect(xGuild, btnY, cmdW, btnH, 1.5f, 0.56f, 0.58f, 0.62f, 0.9f);
        DrawDetail::Label(xGuild + cmdW * 0.5f, btnY + btnH * 0.5f, "GUILD", 0xffffffff);

        DrawDetail::FillRect(xClose, btnY, closeW, btnH, 0.28f, 0.20f, 0.20f, 0.96f);
        DrawDetail::StrokeRect(xClose, btnY, closeW, btnH, 1.5f, 0.58f, 0.45f, 0.45f, 0.9f);
        DrawDetail::Label(xClose + closeW * 0.5f, btnY + btnH * 0.5f, "X", 0xffffffff);
    }
    if (inGame && IsItemPanelOpen()) {
        float qx = 0, qy = 0, qw = 0, qh = 0;
        QuickModePillRect(sw, sh, qx, qy, qw, qh);
        Gfx::Disable(Gfx::Cap::Texture2D);
        Gfx::Enable(Gfx::Cap::Blend);
        Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
        if (s.quickItemAction) {
            DrawDetail::FillRect(qx, qy, qw, qh, 0.10f, 0.36f, 0.26f, 0.94f);
            DrawDetail::StrokeRect(qx, qy, qw, qh, 2.0f, 0.42f, 0.90f, 0.68f, 0.95f);
            DrawDetail::Label(qx + qw * 0.5f, qy + qh * 0.50f, "MUA/BAN/CHUYEN: 1 CHAM", 0xffe8fff4);
        } else {
            DrawDetail::FillRect(qx, qy, qw, qh, 0.18f, 0.19f, 0.21f, 0.92f);
            DrawDetail::StrokeRect(qx, qy, qw, qh, 2.0f, 0.58f, 0.60f, 0.64f, 0.90f);
            DrawDetail::Label(qx + qw * 0.5f, qy + qh * 0.50f, "KEO THA / SAP XEP (TRAI)", 0xffe0e4ec);
        }
    }
    if (inGame && s.menuDrawerOpen) {
        DrawDetail::RenderMenuDrawer(sw, sh);
    }
    if (inGame && s.skillPickerOpen) {
        DrawDetail::RenderSkillPicker(sw, sh);
    }

    // 5) Direct-touch fingertip ripple feedback (confirms exact 1:1 touch location)
    if (s.tapRippleMs != 0) {
        const DWORD elapsed = Platform::GetTimer().Ticks() - s.tapRippleMs;
        if (elapsed < 220) {
            const float t = float(elapsed) / 220.0f;
            const float r = sh * (0.012f + 0.022f * t);
            const float alpha = 0.65f * (1.0f - t);
            Gfx::Disable(Gfx::Cap::Texture2D);
            Gfx::Enable(Gfx::Cap::Blend);
            Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
            DrawDetail::StrokeCircle(s.tapRippleX, s.tapRippleY, r, 2.5f, 1.0f, 0.92f, 0.58f, alpha);
        } else {
            s.tapRippleMs = 0;
        }
    }

    Gfx::Enable(Gfx::Cap::Texture2D);
    TextureEnable = 1;
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
}

} // namespace MobileTouchHUD
