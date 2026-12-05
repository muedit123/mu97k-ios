#include "stdafx.h"
#include "ui/helper/NewUIMuHelper.h"
#include "ui/helper/MuHelper.h"
#include "ui/helper/MuHelperUIState.h"
#include "ui/MoveList.h"
#include "ui/MiniMap.h"
#include "ui/EventTimer.h"
#include "ui/UIState.h"
#include "ui/mobile/MobileTouchHUD.h"
#include "app/core/Font.h"
#include "app/core/Window.h"
#include "game/entity/EntityTypes.h"
#include "render/Gfx.h"
#include "render/ResourceTables.h"
#include "platform/IInput.h"
#include "platform/ITimer.h"
#include "platform/Text.h"
#include "globals.h"
#include "structs.h"
#include "functions.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace
{
    inline int PanelLeft() { return gWindow.PanelOrigin(Ui::EventTimer); }
    constexpr int Top = 0;
    inline int PopupX() { return PanelLeft() - 190; }
    constexpr int PopupY = Top;

    constexpr int SkinBase = 10980;
    constexpr int HelperButtonsTexture = 10945;
    constexpr int BorderBase = 10950;
    constexpr int RangeTexture = 10948;
    constexpr int RankBase = 10960;

    // Classic PC bottom HUD bar placement (4:3 640x480 space; hidden in Modern Mobile HUD).
    constexpr int HelperBarX = 445;
    constexpr int HelperBarY = 450;
    constexpr int HelperBarButtonWidth = 20;
    constexpr int HelperBarButtonHeight = 14;
    constexpr int HelperBarButtonGap = 1;
    constexpr int HelperBarSettingY = HelperBarY + HelperBarButtonHeight + HelperBarButtonGap;
    constexpr float HelperAtlasWidth = 128.0f;
    constexpr float HelperAtlasHeight = 64.0f;
    constexpr float HelperIconUWidth = 32.0f / HelperAtlasWidth;
    constexpr float HelperIconVHeight = 23.0f / HelperAtlasHeight;
    constexpr float HelperPlayU = 1.0f / HelperAtlasWidth;
    constexpr float HelperPlayV = 2.0f / HelperAtlasHeight;
    constexpr float HelperPauseU = 34.0f / HelperAtlasWidth;
    constexpr float HelperPauseV = 2.0f / HelperAtlasHeight;
    constexpr float HelperSettingU = 1.0f / HelperAtlasWidth;
    constexpr float HelperSettingV = 26.0f / HelperAtlasHeight;

    bool g_borderLoaded = false;

    inline DWORD PackABGR(int r, int g, int b, int a)
    {
        return (static_cast<DWORD>(a & 0xFF) << 24) |
               (static_cast<DWORD>(b & 0xFF) << 16) |
               (static_cast<DWORD>(g & 0xFF) << 8)  |
               static_cast<DWORD>(r & 0xFF);
    }

    inline DWORD NowMs() { return static_cast<DWORD>(Platform::GetTimer().Ticks()); }

    inline bool IsWorkZone(int x, int y, int w, int h)
    {
        return static_cast<int>(MouseX) >= x && static_cast<int>(MouseX) < x + w &&
               static_cast<int>(MouseY) >= y && static_cast<int>(MouseY) < y + h;
    }

    inline int RealWidth(int w)
    {
        return static_cast<int>(static_cast<float>(w) * static_cast<float>(gWindow.GetWidth()) / 640.0f);
    }

    inline bool CaseInsensitiveEq(const std::string& a, const std::string& b)
    {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i)
        {
            if (std::tolower(static_cast<unsigned char>(a[i])) !=
                std::tolower(static_cast<unsigned char>(b[i])))
                return false;
        }
        return true;
    }

    void Skin(int index, float x, float y, float w, float h,
              float u = 0.0f, float v = 0.0f, float du = 1.0f, float dv = 1.0f)
    {
        EnableAlphaTest(true);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_DrawTexture(SkinBase + index, x, y, w, h, u, v, du, dv, 1, 1);
    }

    void HelperBarIcon(float u, float v, int x, int y)
    {
        EnableAlphaTest(true);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_DrawTexture(HelperButtonsTexture, static_cast<float>(x), static_cast<float>(y),
            static_cast<float>(HelperBarButtonWidth), static_cast<float>(HelperBarButtonHeight),
            u, v, HelperIconUWidth, HelperIconVHeight, 1, 1);
    }

    float RangeButtonV(int x, int y)
    {
        return (MouseLButton != 0 && IsWorkZone(x, y, 14, 14)) ? (15.0f / 32.0f) : 0.0f;
    }

    void Box(int x, int y, int w, int h, float r = 0.10f, float g = 0.09f, float b = 0.07f, float a = 0.95f)
    {
        EnableAlphaTest(true);
        Gfx::Color4f(r, g, b, a);
        GL_DrawRect(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h));
        GL_ResetState();
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    }

    bool StepButton(int x, int y, int skin, bool skinLoaded, bool input)
    {
        if (input) return IsWorkZone(x, y, 14, 14) && MouseLButton && MouseLButtonPush;
        if (skinLoaded)
        {
            Skin(skin, static_cast<float>(x), static_cast<float>(y), 14.0f, 14.0f, 0.0f, RangeButtonV(x, y), 1.0f, 15.0f / 32.0f);
        }
        else
        {
            Box(x, y, 14, 14, 0.24f, 0.20f, 0.14f, 0.95f);
            const char* sym = (skin == 6) ? "+" : "-";
            RenderText(x + 4, y + 2, const_cast<char*>(sym), 0, RT3_SORT_LEFT, nullptr);
        }
        return false;
    }

    void PanelTitle(int x, int y, const char* text)
    {
        const DWORD oldText = m_dwTextColor, oldBack = SetBackgroundTextColor;
        HGDIOBJ oldFont = gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        m_dwTextColor = PackABGR(220, 220, 220, 255);
        SetBackgroundTextColor = PackABGR(20, 20, 20, 255);
        RenderText(x + 35, y + 12, const_cast<char*>(text), RealWidth(120), RT3_SORT_CENTER, nullptr);
        gFont.SelectFont(gFont.GetTextDC(), oldFont);
        m_dwTextColor = oldText;
        SetBackgroundTextColor = oldBack;
    }

    bool PanelClose(int panelX, int panelY, bool input)
    {
        const int x = panelX + 25, y = panelY + 395;
        const bool hover = IsWorkZone(x, y, 24, 24);
        if (input) return hover && MouseLButton && MouseLButtonPush;
        EnableAlphaTest(true);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_DrawTexture(280, static_cast<float>(x), static_cast<float>(y), 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
        if (hover)
        {
            if (MouseLButton)
                GL_DrawTexture(281, static_cast<float>(x), static_cast<float>(y), 24.0f, 24.0f, 0.0f, 0.0f, 0.75f, 0.75f, 1, 1);
            const DWORD oldText = m_dwTextColor, oldBack = SetBackgroundTextColor;
            HGDIOBJ oldFont = gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
            m_dwTextColor = PackABGR(255, 255, 255, 255);
            SetBackgroundTextColor = PackABGR(0, 0, 0, 255);
            RenderTipText(x, y - 13, GlobalText[247]);
            gFont.SelectFont(gFont.GetTextDC(), oldFont);
            m_dwTextColor = oldText;
            SetBackgroundTextColor = oldBack;
        }
        return false;
    }

    void RangeNumber(int left, int value, bool skinLoaded)
    {
        char digits[4];
        std::snprintf(digits, sizeof(digits), "%d", (std::max)(0, (std::min)(15, value)));
        if (skinLoaded)
        {
            const size_t count = std::strlen(digits);
            const float start = static_cast<float>(left) + 34.0f - static_cast<float>(count) * 15.0f / 2.0f;
            for (size_t i = 0; i < count; ++i)
                Skin(RankBase - SkinBase + (digits[i] - '0'), start + static_cast<float>(i) * 15.0f, 95.0f, 15.0f, 19.0f, 0.0f, 0.0f, 15.0f / 16.0f, 19.0f / 32.0f);
        }
        else
        {
            RenderText(left + 26, 98, digits, 0, RT3_SORT_LEFT, nullptr);
        }
    }

    void Outline(int x, int y, int w, int h)
    {
        if (w <= 0 || h <= 0) return;
        if (g_borderLoaded)
        {
            const float edge = 2.0f;
            Skin(BorderBase - SkinBase, static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), edge, 0.0f, 0.0f, 1.0f, 5.0f / 8.0f);
            Skin(BorderBase - SkinBase, static_cast<float>(x), static_cast<float>(y + h) - edge, static_cast<float>(w), edge, 0.0f, 0.0f, 1.0f, 5.0f / 8.0f);
            Skin(BorderBase + 1 - SkinBase, static_cast<float>(x), static_cast<float>(y), edge, static_cast<float>(h), 0.0f, 0.0f, 5.0f / 8.0f, 40.0f / 64.0f);
            Skin(BorderBase + 1 - SkinBase, static_cast<float>(x + w) - edge, static_cast<float>(y), edge, static_cast<float>(h), 0.0f, 0.0f, 5.0f / 8.0f, 40.0f / 64.0f);
        }
        else
        {
            Box(x, y, w, 1, 0.55f, 0.45f, 0.28f, 0.85f);
            Box(x, y + h - 1, w, 1, 0.55f, 0.45f, 0.28f, 0.85f);
            Box(x, y, 1, h, 0.55f, 0.45f, 0.28f, 0.85f);
            Box(x + w - 1, y, 1, h, 0.55f, 0.45f, 0.28f, 0.85f);
        }
    }

    std::vector<std::string> ExtraNames(const std::string& text)
    {
        std::vector<std::string> names;
        size_t begin = 0;
        while (begin < text.size())
        {
            size_t end = text.find(';', begin);
            if (end == std::string::npos) end = text.size();
            const std::string part = text.substr(begin, end - begin);
            const size_t first = part.find_first_not_of(" \t\r\n");
            const size_t last = part.find_last_not_of(" \t\r\n");
            if (first != std::string::npos) names.push_back(part.substr(first, last - first + 1));
            begin = end + 1;
        }
        return names;
    }

    std::string JoinNames(const std::vector<std::string>& names)
    {
        std::string result;
        for (size_t i = 0; i < names.size(); ++i)
        {
            if (i) result += ';';
            result += names[i];
        }
        return result;
    }

    bool Blocked()
    {
        return SceneFlag != 5 || MUHelper::HasBlockingWindow();
    }

    void EmptySkillIcon(int x, int y)
    {
        EnableAlphaTest(true);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_DrawTexture(298, static_cast<float>(x), static_cast<float>(y), 28.0f, 32.0f,
            128.0f / 256.0f, 108.0f / 256.0f, 32.0f / 256.0f, 35.0f / 256.0f, 1, 1);
    }

    void SkillIcon(int skill, int x, int y)
    {
        const int slot = MUHelper::g_MuHelper.FindSkillSlot(skill);
        if (slot < 0 || skill < 1 || skill > 56) { EmptySkillIcon(x, y); return; }
        const float u = static_cast<float>(((skill - 1) % 8) * 32) / 256.0f;
        const float v = static_cast<float>(((skill - 1) / 8) * 36) / 256.0f;
        EnableAlphaTest(true);
        Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        GL_DrawTexture(298, static_cast<float>(x), static_cast<float>(y), 28.0f, 32.0f,
            u, v, 32.0f / 256.0f, 35.0f / 256.0f, 1, 1);
        const int hotkey = MUHelper::g_MuHelper.GetSkillHotkey(skill);
        if (hotkey >= 0)
        {
            EnableAlphaTest(true);
            Gfx::Color4f(1.0f, 0.9f, 0.8f, 1.0f);
            RenderNumber2D(static_cast<float>(x) + 4.0f, static_cast<float>(y) + 22.0f, hotkey, 9.0f, 10.0f);
            GL_ResetState();
            Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
        }
    }
} // namespace

CNewUIMuHelper g_MuHelperUI;

CNewUIMuHelper::CNewUIMuHelper()
    : m_extraSelected(-1), m_extraPage(0), m_delayFocus(0), m_delayOriginal(0),
      m_skillTooltipX(0), m_skillTooltipY(0), m_open(false), m_tab(0), m_extraFocus(0),
      m_picker(-1), m_pickerPage(0), m_pickerBuff(false), m_settings(-1),
      m_imagesAttempted(false), m_skinLoaded(false), m_helperButtonsLoaded(false),
      m_rangeSkinLoaded(false), m_rangePreviewTick(0)
{
}

void CNewUIMuHelper::LoadImages()
{
    m_imagesAttempted = true;
    ResourceTables::EnsureTextures(11000);

    constexpr int kLinear = 0x2601;
    constexpr int kClamp = 0x2900;

    m_helperButtonsLoaded = OpenTGA("Interface/HelperClub/helper_buttons.tga", HelperButtonsTexture, kLinear, kClamp, 0, 0) != 0;
    const bool outerRing = OpenTGA("Interface/HelperClub/Auto_areas01_R.tga", RangeTexture, kLinear, kClamp, 0, 0) != 0;
    const bool innerRing = OpenTGA("Interface/HelperClub/Auto_areas02_R.tga", RangeTexture + 1, kLinear, kClamp, 0, 0) != 0;
    m_rangeSkinLoaded = outerRing && innerRing;

    const bool horizontal = OpenJPG("Interface/HelperClub/Nis_hframe.jpg", BorderBase, kLinear, kClamp, 0, 0) != 0;
    const bool vertical = OpenJPG("Interface/HelperClub/Nis_vframe.jpg", BorderBase + 1, kLinear, kClamp, 0, 0) != 0;
    g_borderLoaded = horizontal && vertical;

    m_skinLoaded = g_borderLoaded;
    const char* tga[] = {"OptionCheck", "MacroUI_RangeUp", "MacroUI_RangeMinus", "newui_guild_tab04", "InputNumber"};
    for (int i = 0; i < 5; ++i)
    {
        char path[128];
        std::snprintf(path, sizeof(path), "Interface/HelperClub/%s.tga", tga[i]);
        const bool loaded = OpenTGA(path, SkinBase + i + 5, kLinear, kClamp, 0, 0) != 0;
        m_skinLoaded = loaded && m_skinLoaded;
    }
    const bool inputLoaded = OpenTGA("Interface/HelperClub/InputString.tga", SkinBase + 13, kLinear, kClamp, 0, 0) != 0;
    m_skinLoaded = inputLoaded && m_skinLoaded;
    const bool radioLoaded = OpenTGA("Interface/HelperClub/OptionButton.tga", SkinBase + 14, kLinear, kClamp, 0, 0) != 0;
    m_skinLoaded = radioLoaded && m_skinLoaded;

    for (int digit = 0; digit < 10; ++digit)
    {
        char path[128];
        std::snprintf(path, sizeof(path), "Interface/HelperClub/icon_Rank_%d.tga", digit);
        const bool loaded = OpenTGA(path, RankBase + digit, kLinear, kClamp, 0, 0) != 0;
        m_skinLoaded = loaded && m_skinLoaded;
    }
    const char* jpg[] = {"text_button", "newui_Bt_clearness_illusion"};
    for (int i = 0; i < 2; ++i)
    {
        char path[128];
        std::snprintf(path, sizeof(path), "Interface/HelperClub/%s.jpg", jpg[i]);
        const bool loaded = OpenJPG(path, SkinBase + 11 + i, kLinear, kClamp, 0, 0) != 0;
        m_skinLoaded = loaded && m_skinLoaded;
    }
}

void CNewUIMuHelper::Frame(int x, int y)
{
    EnableAlphaTest(true);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    RenderInventoryInterface(x, y, 0);
}

void CNewUIMuHelper::RenderRangePreview()
{
    if (!m_open || !m_rangeSkinLoaded || (m_tab != 0 && m_tab != 1) ||
        m_picker >= 0 || m_settings >= 0 || Blocked() || !Hero)
        return;
    const CHARACTER* hero = AsCharacter(Hero);
    if (!hero->Object.Live || hero->Dead) return;

    const DWORD now = NowMs();
    if (!m_rangePreviewTick || now - m_rangePreviewTick > 2500) return;

    const int range = (m_tab == 0) ? m_draft.iHuntingRange : m_draft.iObtainingRange;
    const float size = static_cast<float>(range) / 0.44477464f;
    float light[3] = { 0.65f, 0.65f, 0.65f };

    GL_SetBlendAdditive();
    Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::One);
    RenderTerrainAlphaBitmap(RangeTexture, hero->Object.Position[0], hero->Object.Position[1],
        size, size, light, -std::fmod(static_cast<float>(WorldTime) * 0.01f, 360.0f), 0.5f);
    RenderTerrainAlphaBitmap(RangeTexture + 1, hero->Object.Position[0], hero->Object.Position[1],
        size, size, light, std::fmod(static_cast<float>(WorldTime) * 0.01f, 360.0f), 0.5f);
    GL_SetBlendAdditive();
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
}

void CNewUIMuHelper::Toggle()
{
    if (m_open) { Close(); return; }
    if (Blocked() || UIState::HasTextInput()) return;
    MUHelper::g_MuHelper.Load();
    m_draft = MUHelper::g_MuHelper.GetConfig();
    m_extraInput.clear();
    m_extraSelected = -1;
    m_extraPage = 0;
    if (gMoveList.IsOpen()) gMoveList.Close();
    if (gMiniMap.IsOpen()) gMiniMap.Close();
    if (gEventTimer.IsOpen()) gEventTimer.Close();
    m_open = true;
    m_rangePreviewTick = 0;
    m_extraFocus = 0;
    m_delayFocus = 0;
    m_delayInput.clear();
    m_picker = -1;
    m_settings = -1;
}

void CNewUIMuHelper::Close()
{
    m_open = false;
    m_rangePreviewTick = 0;
    m_extraFocus = 0;
    m_delayFocus = 0;
    m_delayInput.clear();
    m_picker = -1;
    m_settings = -1;
}

bool CNewUIMuHelper::CloseChild()
{
    if (m_picker < 0 && m_settings < 0 && !m_extraFocus && !m_delayFocus) return false;
    m_picker = -1;
    m_settings = -1;
    m_extraFocus = 0;
    if (m_delayFocus) CommitDelayInput();
    return true;
}

void CNewUIMuHelper::CommitDelayInput()
{
    if (m_delayFocus == 1 || m_delayFocus == 2)
    {
        int value = m_delayInput.empty() ? 0 : std::atoi(m_delayInput.c_str());
        if (value < 0) value = 0;
        if (value > 120) value = 120;
        m_draft.aiSkillInterval[m_delayFocus] = value;
    }
    m_delayFocus = 0;
    m_delayInput.clear();
}

void CNewUIMuHelper::EnablePickupList()
{
    m_draft.bPickExtraItems = true;
    m_draft.bPickAllItems = false;
    m_draft.bPickSelectItems = true;
}

bool CNewUIMuHelper::AddExtraItems()
{
    std::vector<std::string> names = ExtraNames(m_draft.extraItems);
    const std::vector<std::string> added = ExtraNames(m_extraInput);
    int selected = m_extraSelected;
    for (size_t i = 0; i < added.size(); ++i)
    {
        size_t n = 0;
        for (; n < names.size(); ++n)
            if (CaseInsensitiveEq(names[n], added[i])) break;
        if (n == names.size()) names.push_back(added[i]);
        selected = static_cast<int>(n);
    }
    const std::string combined = JoinNames(names);
    if (combined.size() > 120)
    {
        UIChatLogWindow_AddText("", "Danh sach toi da 120 ky tu. Hay xoa bot item.", 2);
        return false;
    }
    m_draft.extraItems = combined;
    if (!added.empty())
    {
        EnablePickupList();
        m_extraSelected = selected;
        m_extraPage = selected / 5;
    }
    m_extraInput.clear();
    return true;
}

bool CNewUIMuHelper::SaveDraft()
{
    CommitDelayInput();
    if (!AddExtraItems()) return false;
    if (!MUHelper::g_MuHelper.SaveConfig(m_draft))
    {
        UIChatLogWindow_AddText("", "Helper: khong luu duoc cai dat.", 2);
        return false;
    }
    m_draft = MUHelper::g_MuHelper.GetConfig();
    return true;
}

void CNewUIMuHelper::StartStop()
{
    if (MUHelper::g_MuHelper.IsActive()) { MUHelper::g_MuHelper.Stop(); return; }
    if (m_open && !SaveDraft()) return;
    MUHelper::g_MuHelper.Toggle();
    if (MUHelper::g_MuHelper.IsActive()) Close();
}

void CNewUIMuHelper::Text(int x, int y, const char* text)
{
    EnableAlphaTest(true);
    RenderText(x, y, const_cast<char*>(text), 0, RT3_SORT_LEFT, nullptr);
}

bool CNewUIMuHelper::Button(int x, int y, int width, const char* text, bool input, bool selected)
{
    const bool hover = IsWorkZone(x, y, width, 18);
    if (input) return hover && MouseLButton && MouseLButtonPush;
    if (m_skinLoaded)
    {
        if (std::strcmp(text, "Setting") == 0 || std::strcmp(text, "Add") == 0 || std::strcmp(text, "Delete") == 0)
            Skin(12, static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), 18.0f, 0.0f, hover ? 24.0f / 128.0f : 0.0f, 38.0f / 64.0f, 24.0f / 128.0f);
        else
            Skin(11, static_cast<float>(x), static_cast<float>(y), static_cast<float>(width), 18.0f, 0.0f, 0.0f, 56.0f / 64.0f, 24.0f / 32.0f);
        if (selected) Outline(x, y, width, 18);
    }
    else
    {
        Box(x, y, width, 18, selected ? 0.40f : 0.16f, hover ? 0.32f : 0.22f, 0.12f);
        Outline(x, y, width, 18);
    }
    EnableAlphaTest(true);
    RenderText(x + 2, y + 4, const_cast<char*>(text), RealWidth(width - 4), RT3_SORT_CENTER, nullptr);
    return false;
}

void CNewUIMuHelper::Check(int x, int y, const char* label, bool& value, bool input)
{
    if (input)
    {
        if (IsWorkZone(x, y, 16, 15) && MouseLButton && MouseLButtonPush) value = !value;
        return;
    }
    if (m_skinLoaded)
        Skin(5, static_cast<float>(x), static_cast<float>(y), 13.0f, 13.0f, 0.0f, value ? 0.0f : 15.0f / 32.0f, 15.0f / 16.0f, 15.0f / 32.0f);
    else
    {
        Box(x, y, 12, 12, 0.38f, 0.30f, 0.15f);
        Box(x + 1, y + 1, 10, 10, 0.03f, 0.03f, 0.02f);
        if (value) Text(x + 2, y, "x");
    }
    Text(x + 16, y + 1, label);
}

bool CNewUIMuHelper::Radio(int x, int y, const char* label, bool selected, bool input, int hitWidth)
{
    if (input)
        return IsWorkZone(x, y, hitWidth, 15) && MouseLButton && MouseLButtonPush;
    if (m_skinLoaded)
        Skin(14, static_cast<float>(x), static_cast<float>(y), 13.0f, 13.0f, 0.0f, selected ? 0.0f : 15.0f / 32.0f, 15.0f / 16.0f, 15.0f / 32.0f);
    else
    {
        Box(x, y, 12, 12, 0.38f, 0.30f, 0.15f);
        Box(x + 1, y + 1, 10, 10, 0.03f, 0.03f, 0.02f);
        if (selected) Text(x + 2, y, "o");
    }
    Text(x + 16, y + 1, label);
    return false;
}

void CNewUIMuHelper::Number(int x, int y, const char* label, int& value, int low, int high, int step, bool input, int width)
{
    if (!input && label[0]) Text(x, y + 4, label);
    if (StepButton(x + width - 60, y + 2, 7, m_skinLoaded, input)) value = (value - step < low) ? low : value - step;
    if (StepButton(x + width - 18, y + 2, 6, m_skinLoaded, input)) value = (value + step > high) ? high : value + step;
    if (!input)
    {
        char text[16];
        std::snprintf(text, sizeof(text), "%d", value);
        Text(x + width - 37, y + 4, text);
    }
}

void CNewUIMuHelper::Skill(int x, int y, int index, bool buff, bool input)
{
    int& skill = buff ? m_draft.aiBuff[index] : m_draft.aiSkill[index];
    if (input)
    {
        if (IsWorkZone(x, y, 28, 32))
        {
            if (MouseRButton && MouseRButtonPush)
            {
                skill = 0;
                if (m_picker == index && m_pickerBuff == buff) m_picker = -1;
            }
            else if (MouseLButton && MouseLButtonPush)
            {
                m_picker = index; m_pickerBuff = buff; m_pickerPage = 0; m_settings = -1;
            }
        }
        return;
    }
    if (skill) SkillIcon(skill, x, y);
    else EmptySkillIcon(x, y);

    if (IsWorkZone(x, y, 28, 32) && skill && m_picker < 0 && m_settings < 0)
    {
        char name[256]{};
        int mana = 0, range = 0, ag = 0;
        GetSkillInformation(skill, 1, name, &mana, &range, &ag);
        m_skillTooltip = name;
        m_skillTooltipX = x + 14;
        m_skillTooltipY = y + 34;
    }
}

void CNewUIMuHelper::Popup(bool input)
{
    const int popX = PopupX();
    const int x = popX + 20;
    if (!input)
    {
        Frame(popX, PopupY);
        Box(popX + 12, PopupY + 48, 166, 335, 0.015f, 0.015f, 0.015f, 0.84f);
        Outline(popX + 12, PopupY + 48, 166, 335);
        m_dwTextColor = PackABGR(230, 230, 230, 255);
        PanelTitle(popX, PopupY, m_picker >= 0 ? "Select Skill" : (m_settings == 1 || m_settings == 2 ? "Activation Skill" : "Setting"));
    }
    if (PanelClose(popX, PopupY, input)) { CloseChild(); return; }

    if (m_picker >= 0)
    {
        const std::vector<int> allSkills = MUHelper::g_MuHelper.GetSkills(m_pickerBuff);
        std::vector<int> skills;
        const std::array<int, 3>& slots = m_pickerBuff ? m_draft.aiBuff : m_draft.aiSkill;
        for (size_t s = 0; s < allSkills.size(); ++s)
        {
            bool usedElsewhere = false;
            for (int k = 0; k < 3; ++k)
                if (k != m_picker && slots[k] == allSkills[s]) { usedElsewhere = true; break; }
            if (!usedElsewhere) skills.push_back(allSkills[s]);
        }
        const int pages = (std::max)(1, (static_cast<int>(skills.size()) + 11) / 12);
        if (m_pickerPage >= pages) m_pickerPage = 0;
        if (!input && skills.empty())
            Text(x, PopupY + 72, "Khong con ky nang phu hop.");

        for (int i = 0; i < 12; ++i)
        {
            const int at = m_pickerPage * 12 + i;
            if (at >= static_cast<int>(skills.size())) break;
            const int bx = x + (i % 3) * 55, by = PopupY + 60 + (i / 3) * 54;
            if (!input)
            {
                Outline(bx, by, 44, 44);
                Box(bx + 1, by + 1, 42, 42, 0.035f, 0.035f, 0.025f);
                SkillIcon(skills[at], bx + 8, by + 6);
                if (IsWorkZone(bx, by, 44, 44))
                {
                    char name[256]{};
                    int a = 0, b = 0, c = 0;
                    GetSkillInformation(skills[at], 1, name, &a, &b, &c);
                    m_skillTooltip = name;
                    m_skillTooltipX = bx + 22;
                    m_skillTooltipY = by + 40;
                }
            }
            else if (IsWorkZone(bx, by, 44, 44) && MouseLButton && MouseLButtonPush)
            {
                (m_pickerBuff ? m_draft.aiBuff[m_picker] : m_draft.aiSkill[m_picker]) = skills[at];
                m_picker = -1;
                return;
            }
        }
        if (Button(x, PopupY + 310, 70, "< Truoc", input) && m_pickerPage > 0) --m_pickerPage;
        if (Button(x + 80, PopupY + 310, 70, "Sau >", input) && m_pickerPage + 1 < pages) ++m_pickerPage;
        // Touch-friendly clear button (works on both Mobile and PC)
        if (Button(x + 30, PopupY + 340, 90, "Bo skill", input))
        {
            (m_pickerBuff ? m_draft.aiBuff[m_picker] : m_draft.aiSkill[m_picker]) = 0;
            m_picker = -1;
            return;
        }
    }
    else if (m_settings == 0)
    {
        Check(x, PopupY + 55, "Dung binh HP", m_draft.bUseHealPotion, input);
        Number(x, PopupY + 80, "HP duoi (%)", m_draft.iPotionThreshold, 10, 90, 5, input, 150);
        Check(x, PopupY + 115, "Dung binh MP", m_draft.bUseManaPotion, input);
        Number(x, PopupY + 140, "MP duoi (%)", m_draft.iManaThreshold, 10, 90, 5, input, 150);
        Check(x, PopupY + 175, "Elf tu Heal", m_draft.bAutoHeal, input);
        Number(x, PopupY + 200, "Heal duoi (%)", m_draft.iHealThreshold, 10, 90, 5, input, 150);
    }
    else if (m_settings == 1 || m_settings == 2)
    {
        const int i = m_settings;
        const int rx = popX + 18;
        if (!input)
        {
            Text(rx, PopupY + 56, "Pre-con");
            if (g_borderLoaded)
                Skin(BorderBase - SkinBase, static_cast<float>(popX + 12), static_cast<float>(PopupY + 116), 166.0f, 2.0f, 0.0f, 0.0f, 1.0f, 5.0f / 8.0f);
            Text(rx, PopupY + 124, "Sub-con");
        }
        if (Radio(rx, PopupY + 74, "Monster Within Hunting range", m_draft.aiSkillPreCon[i] == 0, input, 154))
            m_draft.aiSkillPreCon[i] = 0;
        if (Radio(rx, PopupY + 94, "Monster Attacking Me", m_draft.aiSkillPreCon[i] == 1, input, 154))
            m_draft.aiSkillPreCon[i] = 1;
        if (Radio(rx, PopupY + 142, "More Than 2 Mobs", m_draft.aiSkillMobs[i] == 2, input, 154))
            m_draft.aiSkillMobs[i] = 2;
        if (Radio(rx, PopupY + 162, "More Than 3 Mobs", m_draft.aiSkillMobs[i] == 3, input, 154))
            m_draft.aiSkillMobs[i] = 3;
        if (Radio(rx, PopupY + 182, "More Than 4 Mobs", m_draft.aiSkillMobs[i] == 4, input, 154))
            m_draft.aiSkillMobs[i] = 4;
        if (Radio(rx, PopupY + 202, "More Than 5 Mobs", m_draft.aiSkillMobs[i] >= 5, input, 154))
            m_draft.aiSkillMobs[i] = 5;
    }
    else if (m_settings == 3)
    {
        Check(x, PopupY + 65, "Buff party gan", m_draft.bSupportParty, input);
        Number(x, PopupY + 100, "Lap buff (giay)", m_draft.iBuffCastInterval, 10, 600, 10, input, 150);
        if (!input)
        {
            Text(x, PopupY + 155, "Chon buff phu hop class.");
            Text(x, PopupY + 175, "Tu bo qua skill chua hoc.");
        }
    }
}

void CNewUIMuHelper::Layout(bool input)
{
    const int left = PanelLeft();
    const int x = left + 12;
    if (!input)
    {
        Frame(left, Top);
        PanelTitle(left, Top, "Helper");
        Box(x, 70, 166, 313, 0.015f, 0.015f, 0.015f, 0.84f);
        m_dwTextColor = PackABGR(230, 230, 230, 255);
        Outline(x, 70, 166, 313);
        if (g_borderLoaded && (m_tab == 0 || m_tab == 1))
        {
            const int hunting[] = { 155, 270, 337 };
            const int obtaining[] = { 121, 147, 337 };
            const int* rows = (m_tab == 0) ? hunting : obtaining;
            for (int i = 0; i < 3; ++i)
                Skin(BorderBase - SkinBase, static_cast<float>(x), static_cast<float>(rows[i]), 166.0f, 2.0f, 0.0f, 0.0f, 1.0f, 5.0f / 8.0f);
            Skin(BorderBase + 1 - SkinBase, static_cast<float>(x) + 61.0f, 70.0f, 2.0f, 52.0f, 0.0f, 0.0f, 5.0f / 8.0f, 40.0f / 64.0f);
            if (m_tab == 0)
                Skin(BorderBase - SkinBase, static_cast<float>(x), 120.0f, 63.0f, 2.0f, 0.0f, 0.0f, 1.0f, 5.0f / 8.0f);
        }
        else if (g_borderLoaded && m_tab == 2)
        {
            const int rows[] = { 122, 145, 232, 324 };
            for (int i = 0; i < 4; ++i)
                Skin(BorderBase - SkinBase, static_cast<float>(x), static_cast<float>(rows[i]), 166.0f, 2.0f, 0.0f, 0.0f, 1.0f, 5.0f / 8.0f);
        }
    }

    const char* tabs[] = { "Hunting", "Obtaining", "Setting" };
    for (int i = 0; i < 3; ++i)
    {
        const int tx = x + i * 166 / 3;
        const int tabWidth = (i + 1) * 166 / 3 - i * 166 / 3;
        if (input)
        {
            if (IsWorkZone(tx, 48, tabWidth, 22) && MouseLButton && MouseLButtonPush)
            {
                if (m_tab != i) m_rangePreviewTick = 0;
                CommitDelayInput();
                m_tab = i;
                m_extraFocus = 0;
            }
        }
        else
        {
            if (m_skinLoaded)
                Skin(8, static_cast<float>(tx), 48.0f, static_cast<float>(tabWidth), 22.0f, 0.0f, m_tab == i ? 0.0f : 22.0f / 64.0f, 56.0f / 64.0f, 22.0f / 64.0f);
            else
            {
                Box(tx, 48, tabWidth, 22, m_tab == i ? 0.24f : 0.10f, m_tab == i ? 0.20f : 0.10f, 0.10f);
                Outline(tx, 48, tabWidth, 22);
            }
            RenderText(tx, 54, const_cast<char*>(tabs[i]), RealWidth(tabWidth), RT3_SORT_CENTER, nullptr);
        }
    }

    if (m_tab == 0)
    {
        if (!input)
        {
            Text(left + 17, 78, "Range");
            EnableAlphaTest(true);
            Gfx::Color4f(1.0f, 0.9f, 0.8f, 1.0f);
            RangeNumber(left, m_draft.iHuntingRange, m_skinLoaded);
            Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
            if (m_skinLoaded)
            {
                Skin(6, static_cast<float>(left + 57), 80.0f, 14.0f, 14.0f, 0.0f, RangeButtonV(left + 57, 80), 1.0f, 15.0f / 32.0f);
                Skin(7, static_cast<float>(left + 57), 100.0f, 14.0f, 14.0f, 0.0f, RangeButtonV(left + 57, 100), 1.0f, 15.0f / 32.0f);
            }
            else
            {
                Box(left + 57, 80, 14, 14, 0.24f, 0.20f, 0.14f); Text(left + 61, 82, "+");
                Box(left + 57, 100, 14, 14, 0.24f, 0.20f, 0.14f); Text(left + 61, 102, "-");
            }
        }
        else if (MouseLButton && MouseLButtonPush)
        {
            if (IsWorkZone(left + 57, 80, 14, 14))
            {
                m_rangePreviewTick = NowMs();
                if (m_draft.iHuntingRange < MUHelper::MaxHelperRange) ++m_draft.iHuntingRange;
            }
            if (IsWorkZone(left + 57, 100, 14, 14))
            {
                m_rangePreviewTick = NowMs();
                if (m_draft.iHuntingRange > 1) --m_draft.iHuntingRange;
            }
        }

        Check(left + 81, 82, "Potion", m_draft.bUseHealPotion, input);
        if (Button(left + 137, 99, 35, "Setting", input)) m_settings = 0;
        Check(left + 18, 126, "Ve vi tri ban dau", m_draft.bReturnToOriginalPosition, input);
        if (!input)
        {
            char text[48];
            std::snprintf(text, sizeof(text), "Sau %d giay (Setting)", m_draft.iMaxSecondsAway);
            Text(left + 34, 143, text);
            Text(left + 17, 161, "Basic");
            Text(left + 61, 161, "Activation 1");
        }
        Skill(left + 17, 173, 0, false, input);
        Skill(left + 61, 173, 1, false, input);
        Skill(left + 61, 224, 2, false, input);
        Check(left + 18, 230, "Combo", m_draft.bUseCombo, input);

        int clickedDelay = 0;
        if (input && MouseLButton && MouseLButtonPush)
        {
            for (int i = 1; i < 3; ++i)
            {
                const int y = (i == 1) ? 177 : 228;
                if (IsWorkZone(left + 139, y, 25, 12)) clickedDelay = i;
            }
            if (m_delayFocus && m_delayFocus != clickedDelay) CommitDelayInput();
        }
        for (int i = 1; i < 3; ++i)
        {
            const int y = (i == 1) ? 177 : 228;
            bool delay = m_draft.aiSkillInterval[i] > 0;
            bool condition = m_draft.aiSkillMobs[i] > 0;
            const bool oldDelay = delay, oldCondition = condition;
            Check(left + 96, y, "Delay", delay, input);
            Check(left + 96, y + 17, "Con", condition, input);
            if (input && delay != oldDelay) m_draft.aiSkillInterval[i] = delay ? 5 : 0;
            if (input && condition != oldCondition) m_draft.aiSkillMobs[i] = condition ? 2 : 0;
            if (input && clickedDelay == i && m_delayFocus != i)
            {
                m_delayFocus = i;
                m_delayOriginal = m_draft.aiSkillInterval[i];
                char buf[12];
                std::snprintf(buf, sizeof(buf), "%d", m_draft.aiSkillInterval[i]);
                m_delayInput = buf;
                m_extraFocus = 0;
            }
            if (!input)
            {
                if (m_skinLoaded) Skin(9, static_cast<float>(left + 139), static_cast<float>(y), 25.0f, 12.0f, 0.0f, 0.0f, 28.0f / 32.0f, 15.0f / 16.0f);
                else Box(left + 139, y, 25, 12, 0.9f, 0.9f, 0.9f);
                std::string seconds;
                if (m_delayFocus == i)
                {
                    seconds = m_delayInput;
                    if ((NowMs() / 500) % 2 == 0) seconds += '-';
                }
                else
                {
                    char buf[12];
                    std::snprintf(buf, sizeof(buf), "%d", m_draft.aiSkillInterval[i]);
                    seconds = buf;
                }
                const DWORD oldColor = m_dwTextColor;
                m_dwTextColor = PackABGR(0, 0, 0, 255);
                RenderText(left + 139, y + 1, const_cast<char*>(seconds.c_str()), RealWidth(25), RT3_SORT_CENTER, nullptr);
                m_dwTextColor = oldColor;
                if (i == 1) Text(left + 61, 214, "Activation 2");
            }
            if (Button(left + 136, y + 18, 36, "Setting", input)) m_settings = i;
        }
        if (!input) Text(left + 20, 277, "Buff / Ho tro");
        for (int i = 0; i < 3; ++i) Skill(left + 20 + i * 35, 291, i, true, input);
        if (Button(left + 130, 300, 42, "Setting", input)) m_settings = 3;
        if (!input)
        {
            Text(left + 20, 346, "Bam o skill de chon ky nang.");
            Text(left + 20, 369, MUHelper::g_MuHelper.IsActive() ? "Helper dang hoat dong." : "Helper chua bat.");
        }
    }
    else if (m_tab == 1)
    {
        if (!input)
        {
            Text(left + 17, 78, "Range");
            EnableAlphaTest(true);
            Gfx::Color4f(1.0f, 0.9f, 0.8f, 1.0f);
            RangeNumber(left, m_draft.iObtainingRange, m_skinLoaded);
            Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
            if (m_skinLoaded)
            {
                Skin(6, static_cast<float>(left + 57), 80.0f, 14.0f, 14.0f, 0.0f, RangeButtonV(left + 57, 80), 1.0f, 15.0f / 32.0f);
                Skin(7, static_cast<float>(left + 57), 100.0f, 14.0f, 14.0f, 0.0f, RangeButtonV(left + 57, 100), 1.0f, 15.0f / 32.0f);
            }
            else
            {
                Box(left + 57, 80, 14, 14, 0.24f, 0.20f, 0.14f); Text(left + 61, 82, "+");
                Box(left + 57, 100, 14, 14, 0.24f, 0.20f, 0.14f); Text(left + 61, 102, "-");
            }
        }
        else if (MouseLButton && MouseLButtonPush)
        {
            if (IsWorkZone(left + 57, 80, 14, 14))
            {
                m_rangePreviewTick = NowMs();
                if (m_draft.iObtainingRange < MUHelper::MaxHelperRange) ++m_draft.iObtainingRange;
            }
            if (IsWorkZone(left + 57, 100, 14, 14))
            {
                m_rangePreviewTick = NowMs();
                if (m_draft.iObtainingRange > 1) --m_draft.iObtainingRange;
            }
        }

        Check(left + 81, 82, "Repair item", m_draft.bRepairItem, input);
        const bool oldAll = m_draft.bPickAllItems, oldSelected = m_draft.bPickSelectItems;
        Check(left + 18, 127, "Pick All Near Items", m_draft.bPickAllItems, input);
        Check(left + 18, 154, "Pick Selected Items", m_draft.bPickSelectItems, input);
        if (input && !oldAll && m_draft.bPickAllItems) m_draft.bPickSelectItems = false;
        if (input && !oldSelected && m_draft.bPickSelectItems) m_draft.bPickAllItems = false;

        Check(left + 23, 173, "Jewel/Gem", m_draft.bPickJewel, input);
        Check(left + 99, 173, "Excellent", m_draft.bPickExcellent, input);
        Check(left + 23, 190, "Zen", m_draft.bPickZen, input);

        const bool hadExtra = m_draft.bPickExtraItems;
        Check(left + 23, 207, "Add Extra Item", m_draft.bPickExtraItems, input);
        if (input && !hadExtra && m_draft.bPickExtraItems) { m_extraFocus = 1; EnablePickupList(); }
        if (input && hadExtra && !m_draft.bPickExtraItems) m_extraFocus = 0;
        if (input && IsWorkZone(left + 39, 207, 90, 13) && MouseLButton && MouseLButtonPush)
        {
            m_extraFocus = 1; EnablePickupList();
        }
        if (input && IsWorkZone(left + 35, 220, 90, 13) && MouseLButton && MouseLButtonPush)
        {
            m_extraFocus = 1; EnablePickupList();
        }

        if (!input)
        {
            if (m_skinLoaded) Skin(13, static_cast<float>(left + 35), 220.0f, 90.0f, 13.0f, 0.0f, 0.0f, 93.0f / 128.0f, 15.0f / 16.0f);
            else Box(left + 35, 220, 90, 13, 0.9f, 0.9f, 0.9f);
            std::string text = m_extraInput;
            if (text.size() > 13) text = text.substr(text.size() - 13);
            if (m_extraFocus && (NowMs() / 500) % 2 == 0) text += '|';
            const DWORD oldColor = m_dwTextColor;
            m_dwTextColor = PackABGR(0, 0, 0, 255);
            RenderText(left + 37, 221, const_cast<char*>(text.c_str()), RealWidth(86), RT3_SORT_LEFT, nullptr);
            m_dwTextColor = oldColor;
            Box(left + 18, 239, 154, 79, 0.28f, 0.28f, 0.28f, 1.0f);
            Outline(left + 18, 239, 154, 79);
        }
        if (Button(left + 133, 218, 39, "Add", input))
        {
            if (AddExtraItems()) m_extraFocus = 0;
        }
        std::vector<std::string> names = ExtraNames(m_draft.extraItems);
        const int pages = (std::max)(1, (static_cast<int>(names.size()) + 4) / 5);
        if (m_extraPage >= pages) m_extraPage = pages - 1;
        for (int row = 0; row < 5; ++row)
        {
            const int index = m_extraPage * 5 + row;
            if (index >= static_cast<int>(names.size())) break;
            const int y = 242 + row * 14;
            if (input)
            {
                if (IsWorkZone(left + 20, y, 150, 14) && MouseLButton && MouseLButtonPush)
                {
                    m_extraSelected = index; m_extraFocus = 0;
                }
            }
            else
            {
                if (m_extraSelected == index) Box(left + 20, y, 150, 14, 0.14f, 0.22f, 0.34f, 1.0f);
                std::string label = names[index];
                if (label.size() > 23) label = label.substr(0, 20) + "...";
                Text(left + 23, y + 1, label.c_str());
            }
        }
        if (pages > 1)
        {
            if (Button(left + 18, 319, 18, "<", input) && m_extraPage > 0) --m_extraPage;
            if (Button(left + 39, 319, 18, ">", input) && m_extraPage + 1 < pages) ++m_extraPage;
            if (!input)
            {
                char page[24];
                std::snprintf(page, sizeof(page), "%d/%d", m_extraPage + 1, pages);
                Text(left + 62, 324, page);
            }
        }
        if (Button(left + 133, 319, 39, "Delete", input) && m_extraSelected >= 0 && m_extraSelected < static_cast<int>(names.size()))
        {
            names.erase(names.begin() + m_extraSelected);
            m_draft.extraItems = JoinNames(names);
            m_extraSelected = -1;
        }

        const bool oldStack = m_draft.bStackPickup;
        Check(left + 20, 352, "Stack item", m_draft.bStackPickup, input);
        if (input && oldStack != m_draft.bStackPickup && !MUHelper::g_MuHelper.HasPickupServer())
        {
            m_draft.bStackPickup = oldStack;
            UIChatLogWindow_AddText("", "Can cap nhat GS de doi tuy chon Stack item.", 2);
        }
        if (!input) Text(left + 20, 371, "Extra Item: nhap ten item.");
    }
    else
    {
        Check(left + 20, 84, "Auto accept - Party", m_draft.bAutoAcceptParty, input);
        Check(left + 20, 106, "Auto accept - Guild", m_draft.bAutoAcceptGuild, input);
        Check(left + 20, 128, "Uu tien Large Mana", m_draft.bPreferLargeMana, input);
        Number(left + 20, 150, "Ve sau (giay)", m_draft.iMaxSecondsAway, 1, 60, 1, input, 150);
        Number(left + 20, 176, "Lap buff", m_draft.iBuffCastInterval, 10, 600, 10, input, 150);
        Check(left + 20, 208, "Buff party gan", m_draft.bSupportParty, input);
        if (!input)
        {
            Text(left + 20, 243, "O: mo/dong bang");
            Text(left + 20, 264, "Z: bat/tat Helper");
            Text(left + 20, 285, "Esc: dong cua so con");
            Text(left + 20, 306, "Esc lan nua: dong bang");
            Text(left + 20, 330, "Dung khi chet / doi map.");
        }
    }

    if (PanelClose(left, Top, input)) { Close(); return; }
    if (Button(left + 70, 390, 48, "Clear", input))
    {
        m_draft = MUHelper::ConfigData();
        m_extraFocus = 0; m_delayFocus = 0;
        m_delayInput.clear(); m_extraInput.clear();
        m_extraSelected = -1; m_extraPage = 0;
    }
    if (Button(left + 123, 390, 48, "Save", input))
    {
        m_extraFocus = 0;
        if (SaveDraft())
        {
            UIChatLogWindow_AddText("", "Da luu cai dat MU Helper.", 1);
            Close();
        }
    }
}

void CNewUIMuHelper::Render()
{
    MUHelper::g_MuHelper.UpdateState();
    if (SceneFlag != 5) return;
    if (!m_imagesAttempted) LoadImages();

    const bool hideClassicBar = MobileTouchHUD::HideClassicBottomBar();
    const bool blocked = Blocked();
    if (!m_open && (hideClassicBar || (!m_helperButtonsLoaded && blocked))) return;

    const DWORD oldText = m_dwTextColor, oldBack = SetBackgroundTextColor;
    HGDIOBJ oldFont = gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwTextColor = PackABGR(255, 232, 180, 255);
    SetBackgroundTextColor = 0;
    m_skillTooltip.clear();

    if (!hideClassicBar)
    {
        if (m_helperButtonsLoaded)
        {
            if (MUHelper::g_MuHelper.IsActive())
                HelperBarIcon(HelperPauseU, HelperPauseV, HelperBarX, HelperBarY);
            else
                HelperBarIcon(HelperPlayU, HelperPlayV, HelperBarX, HelperBarY);
            HelperBarIcon(HelperSettingU, HelperSettingV, HelperBarX, HelperBarSettingY);
            if (!pPickedItemKey)
            {
                if (IsWorkZone(HelperBarX, HelperBarY, HelperBarButtonWidth, HelperBarButtonHeight))
                {
                    m_skillTooltip = "Play Helper (Z)";
                    m_skillTooltipX = HelperBarX + HelperBarButtonWidth / 2;
                    m_skillTooltipY = HelperBarY - 15;
                }
                else if (IsWorkZone(HelperBarX, HelperBarSettingY, HelperBarButtonWidth, HelperBarButtonHeight))
                {
                    m_skillTooltip = "Setting (O)";
                    m_skillTooltipX = HelperBarX + HelperBarButtonWidth / 2;
                    m_skillTooltipY = HelperBarSettingY - 15;
                }
            }
        }
        else if (!blocked)
        {
            char status[64];
            const DWORD seconds = MUHelper::g_MuHelper.ElapsedSeconds();
            std::snprintf(status, sizeof(status), "Helper [O] %s %02u:%02u",
                MUHelper::g_MuHelper.IsActive() ? "ON" : "OFF",
                static_cast<unsigned>(seconds / 60), static_cast<unsigned>(seconds % 60));
            Button(5, 5, 156, status, false);
            Button(165, 5, 75, "Bat/Tat [Z]", false);
        }
    }

    if (m_open && !blocked)
    {
        Layout(false);
        if (m_picker >= 0 || m_settings >= 0) Popup(false);
    }

    if (!m_skillTooltip.empty())
    {
        SIZE measured{};
        if (gFont.GetTextDC())
            gFont.MeasureText(gFont.GetTextDC(), m_skillTooltip.c_str(), static_cast<int>(m_skillTooltip.size()), &measured);
        const int width = (gWindow.GetWidth() > 0) ? static_cast<int>(measured.cx * 640 / gWindow.GetWidth()) : static_cast<int>(measured.cx);
        const int right = (std::max)(2, gWindow.PanelOrigin(Ui::WindowRight) - 2 - width);
        const int tipX = (std::max)(2, (std::min)(right, m_skillTooltipX - width / 2));
        m_dwTextColor = PackABGR(255, 255, 255, 255);
        SetBackgroundTextColor = PackABGR(0, 0, 0, 255);
        RenderTipText(tipX, m_skillTooltipY, m_skillTooltip.c_str());
    }

    gFont.SelectFont(gFont.GetTextDC(), oldFont);
    m_dwTextColor = oldText;
    SetBackgroundTextColor = oldBack;
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
}

bool CNewUIMuHelper::UpdateMouse()
{
    if (SceneFlag != 5) { Close(); return false; }
    const bool blocked = Blocked();
    if (blocked) Close();

    const bool hideClassicBar = MobileTouchHUD::HideClassicBottomBar();
    const bool spriteHud = !hideClassicBar && m_helperButtonsLoaded &&
        (IsWorkZone(HelperBarX, HelperBarY, HelperBarButtonWidth, HelperBarButtonHeight) ||
         IsWorkZone(HelperBarX, HelperBarSettingY, HelperBarButtonWidth, HelperBarButtonHeight));
    const bool legacyHud = !hideClassicBar && !m_helperButtonsLoaded && !blocked &&
        (IsWorkZone(5, 5, 156, 18) || IsWorkZone(165, 5, 75, 18));
    const bool hud = spriteHud || legacyHud;

    const bool inPanel = m_open && (IsWorkZone(PanelLeft(), Top, 190, 433) ||
        ((m_picker >= 0 || m_settings >= 0) && IsWorkZone(PopupX(), PopupY, 190, 433)));

    if (!m_open && !hud) return false;
    if (m_open) MouseOnWindow = 1;
    else if (hud) MouseOnWindow = 1;

    const bool click = (MouseLButton != 0 && MouseLButtonPush != 0);
    const bool rclick = (MouseRButton != 0 && MouseRButtonPush != 0);

    if (hud && click)
    {
        if (m_helperButtonsLoaded)
        {
            if (IsWorkZone(HelperBarX, HelperBarSettingY, HelperBarButtonWidth, HelperBarButtonHeight))
            {
                if (!UIState::HasTextInput() && !MUHelper::HasBlockingActivity() && !pPickedItemKey)
                {
                    InventoryOpened = 0; CharacterOpened = 0;
                    GuildOpened = 0; PartyOpened = 0;
                    Toggle();
                }
            }
            else if (IsWorkZone(HelperBarX, HelperBarY, HelperBarButtonWidth, HelperBarButtonHeight))
            {
                if ((!GoldInputEnable && !GuildInputEnable && !MUHelper::HasBlockingActivity()) || MUHelper::g_MuHelper.IsActive())
                    StartStop();
            }
        }
        else if (!UIState::HasTextInput())
        {
            if (IsWorkZone(5, 5, 156, 18)) Toggle();
            else StartStop();
        }
    }
    else if (m_open && click)
    {
        if (m_picker >= 0 || m_settings >= 0) Popup(true);
        else Layout(true);
    }
    else if (m_open && rclick)
    {
        Layout(true);
    }

    if (inPanel || hud || (m_open && (click || rclick)))
    {
        if (click || rclick)
        {
            MouseLButton = 0; MouseLButtonPush = 0;
            MouseRButton = 0; MouseRButtonPush = 0;
            MouseUpdateTime = 0;
            MouseUpdateTimeMax = 6;
        }
        return true;
    }
    return m_open;
}

bool CNewUIMuHelper::HandleInputEvent(const Platform::InputEvent& ev)
{
    if (!m_open || Blocked()) return false;
    if (UIState::HasTextInput() && !IsEditing()) return false;

    if (ev.type == Platform::InputEventType::Text)
    {
        const uint32_t ch = ev.character;
        if (m_delayFocus)
        {
            if (ch == 27) // Escape cancels delay edit
            {
                if (m_delayFocus == 1 || m_delayFocus == 2) m_draft.aiSkillInterval[m_delayFocus] = m_delayOriginal;
                m_delayFocus = 0; m_delayInput.clear();
            }
            else if (ch == 8) // Backspace
            {
                if (!m_delayInput.empty()) m_delayInput.pop_back();
                if (m_delayFocus == 1 || m_delayFocus == 2)
                    m_draft.aiSkillInterval[m_delayFocus] = m_delayInput.empty() ? 0 : std::atoi(m_delayInput.c_str());
            }
            else if (ch == 13 || ch == 9)
            {
                CommitDelayInput();
            }
            else if (ch >= '0' && ch <= '9')
            {
                if (m_delayInput == "0") m_delayInput.clear();
                if (m_delayInput.size() < 3) m_delayInput.push_back(static_cast<char>(ch));
                int value = std::atoi(m_delayInput.c_str());
                if (value > 120) { value = 120; m_delayInput = "120"; }
                if (m_delayFocus == 1 || m_delayFocus == 2) m_draft.aiSkillInterval[m_delayFocus] = value;
            }
            return true;
        }
        if (m_extraFocus)
        {
            if (ch == 27)
            {
                m_extraInput.clear();
                m_extraFocus = 0;
            }
            else if (ch == 22) // Ctrl+V paste
            {
                const std::string clip = Platform::GetInput().ClipboardText();
                for (size_t i = 0; i < clip.size() && m_extraInput.size() < 120; ++i)
                {
                    const unsigned char c = static_cast<unsigned char>(clip[i]);
                    if (c == '\r' || c == '\n' || c == '\t')
                    {
                        if (!m_extraInput.empty() && m_extraInput.back() != ';') m_extraInput.push_back(';');
                    }
                    else if (c >= 32 && c < 127)
                    {
                        m_extraInput.push_back(static_cast<char>(c));
                    }
                }
            }
            else if (ch == 8)
            {
                if (!m_extraInput.empty()) m_extraInput.pop_back();
            }
            else if (ch == 13 || ch == 9)
            {
                if (AddExtraItems()) m_extraFocus = 0;
            }
            else if (ch >= 32 && ch < 127 && m_extraInput.size() < 120)
            {
                m_extraInput.push_back(static_cast<char>(ch));
            }
            return true;
        }
    }

    return false;
}
