#include "stdafx.h"
#include "net/NetText.h"
#include "render/Gfx.h"
#include "platform/Text.h"
#include "ui/MiniMap.h"
#include "ui/helper/NewUIMuHelper.h"
#include "ui/MoveList.h"
#include "ui/EventTimer.h"
#include "app/core/Font.h"
#include "app/core/Window.h"
#include "ui/UIState.h"
#include "assets/text/ClientText.h"

CMoveList gMoveList;
namespace {
#ifdef MU_MOBILE
constexpr int RowsPerPage = 18; // 3 columns x 6 rows of compact grey touch buttons
struct MobileMoveLayout {
    static constexpr int Cols = 3;
    static constexpr int BtnW = 120, BtnH = 30;
    static constexpr int GapX = 6, GapY = 6;
    static constexpr int PadX = 10;
    static constexpr int HeaderH = 28, FooterH = 32;
    static constexpr int Width = PadX * 2 + Cols * BtnW + (Cols - 1) * GapX; // 392
    static constexpr int X = (640 - Width) / 2;                              // 124 (dead center)
    static constexpr int CloseTopW = 28, CloseTopH = 18;
    static constexpr int FooterBtnH = 22;
};
struct MobileMoveBounds {
    int x, y, w, h, gridRows, gridY, footerY;
};
MobileMoveBounds CalcMobileBounds(int countOnPage)
{
    const int gridRows = countOnPage > 0 ? (countOnPage + MobileMoveLayout::Cols - 1) / MobileMoveLayout::Cols : 1;
    const int gridH = gridRows * MobileMoveLayout::BtnH + (gridRows - 1) * MobileMoveLayout::GapY;
    const int h = MobileMoveLayout::HeaderH + gridH + MobileMoveLayout::FooterH + 8;
    const int y = (480 - h) / 2;
    return {
        MobileMoveLayout::X, y, MobileMoveLayout::Width, h,
        gridRows, y + MobileMoveLayout::HeaderH, y + MobileMoveLayout::HeaderH + gridH + 8
    };
}
bool MobileInside(int x, int y, int w, int h)
{
    return Ui::Rect{x, y, w, h}.Contains((int)MouseX, (int)MouseY);
}
void MobileRect(int x, int y, int w, int h, float r, float g, float b, float a)
{
    EnableAlphaTest(true);
    Gfx::Color4f(r, g, b, a);
    GL_DrawRect((float)x, (float)y, (float)w, (float)h);
    GL_ResetState();
    Gfx::Color4f(1, 1, 1, 1);
}
void MobileBorder(int x, int y, int w, int h, float r, float g, float b, float a)
{
    MobileRect(x, y, w, 1, r, g, b, a);
    MobileRect(x, y + h - 1, w, 1, r, g, b, a);
    MobileRect(x, y, 1, h, r, g, b, a);
    MobileRect(x + w - 1, y, 1, h, r, g, b, a);
}
void MobileText(int x, int y, const char* text, int width)
{
    RenderText(x, y, const_cast<char*>(text),
        (int)(width * gWindow.GetWidth() / 640), 1, nullptr);
}
#else
constexpr int RowsPerPage = 30;
// DESVIACION: panel compacto de 180 unidades, con columnas y título centrados.
struct MoveListLayout {
    static constexpr int X = 5, Y = 5, Width = 180, Margin = 5;
    static constexpr int ContentX = X + Margin, ContentWidth = Width - 2 * Margin;
    static constexpr int MapWidth = 55, LevelWidth = 30, ZenWidth = 60, VipWidth = 25;
    static constexpr int MapX = ContentX, LevelX = MapX + MapWidth;
    static constexpr int ZenX = LevelX + LevelWidth, VipX = ZenX + ZenWidth;
    static constexpr int TitleY = 12, HeaderY = 28, RowsY = 40, RowStep = 12;
    static constexpr int RowHeight = 10, BaseHeight = 60, FooterY = 45;
    static constexpr int ButtonWidth = ContentWidth / 3;
    static constexpr int PreviousX = ContentX, CloseX = X + (Width - ButtonWidth) / 2;
    static constexpr int NextX = ContentX + ContentWidth - ButtonWidth;
};
using Layout = MoveListLayout;
bool Inside(int x, int y, int w, int h)
{
    x += gWindow.PanelOrigin(Ui::Move);
    return Ui::Rect{x, y, w, h}.Contains((int)MouseX, (int)MouseY);
}
void Text(int x, int y, const char* text, int width)
{
    // DLL MoveList.cpp: centrar dentro de cada columna; ancho físico para RenderText.
    RenderText(gWindow.PanelOrigin(Ui::Move) + x, y, const_cast<char*>(text),
        (int)(width * gWindow.GetWidth() / 640), 1, nullptr);
}
void Rect(int x, int y, int w, int h, float r, float g, float b, float a)
{
    EnableAlphaTest(true);
    Gfx::Color4f(r, g, b, a);
    GL_DrawRect((float)(gWindow.PanelOrigin(Ui::Move) + x), (float)y, (float)w, (float)h);
    GL_ResetState();
    // DLL MoveList.cpp: el texto no debe heredar el color del fondo o del hover.
    Gfx::Color4f(1, 1, 1, 1);
}
#endif
}

bool CMoveList::SetCatalog(const BYTE* records, int recordSize, int count)
{
    const int stride = (int)sizeof(Proto::CATALOG_MOVE);
    if (recordSize != stride || count < 0 || count > (int)(sizeof(m_Maps) / sizeof(m_Maps[0])) ||
        (count > 0 && !records)) return false;
    // Validar toda la lista antes de reemplazarla.
    for (int i = 0; i < count; ++i) {
        const BYTE* name = records + i * stride + offsetof(Proto::CATALOG_MOVE, Name);
        if (name[0] == 0 || !memchr(name, 0, 32)) return false;
        for (int n = 0; n < 32 && name[n]; ++n)
            if (name[n] < 32 || name[n] == 127) return false;
    }
    m_PKLimitFree = 0;
    for (int i = 0; i < count; ++i) {
        Proto::CATALOG_MOVE row;
        memcpy(&row, records + i * stride, sizeof(row));
        Proto::MOVE_LIST_INFO& map = m_Maps[i];
        map = {};
        map.MapNumber = row.Map;
        memcpy(map.MapName, row.Name, sizeof(map.MapName));
        map.CanMove = 1;
        map.MinLevel = row.MinLevel;
        map.MaxLevel = row.MaxLevel;
        map.MinReset = row.MinReset;
        map.MaxReset = row.MaxReset;
        map.AccountLevel = row.AccountLevel;
        map.Money = row.Money;
        if (row.Flags & Proto::CATALOG_MOVE_PK_FREE) m_PKLimitFree = 1;
        // DESVIACION (Fase 4, texto Unicode): nombres de mapa a UTF-8;
        // lo que ya es UTF-8 se deja y el resto se
        // toma como Windows-1252 (NormalizeTextFileInPlace).
        TextEngine::NormalizeTextFileInPlace(map.MapName, sizeof(map.MapName));
    }
    m_Count = count;
    m_Received = true;
    m_Page = 0;
    return true;
}

void CMoveList::Clear()
{
    m_Count = 0;
    m_Received = false;
    m_PKLimitFree = 0;
    ResetCharacter();
}

void CMoveList::ResetCharacter()
{
    m_Page = 0;
    m_Open = false;
    m_Resets = 0;
}

// CGate::GetMoveLevel del server: el Magic Gladiator necesita 2/3 del nivel.
// Antes lo aplicaba el server al armar el F3:E5 de cada personaje; la lista del
// catálogo es la misma para todos.
int CMoveList::MinLevelFor(const Proto::MOVE_LIST_INFO& map) const
{
    if (map.MinLevel == -1) return -1;
    const BYTE* attr = (const BYTE*)(uintptr_t)CharacterAttribute;
    if (attr && (attr[11] & 7) == 3) return (map.MinLevel * 2) / 3;
    return map.MinLevel;
}

const Proto::MOVE_LIST_INFO* CMoveList::Get(int index) const
{
    return index >= 0 && index < m_Count ? &m_Maps[index] : nullptr;
}

bool CMoveList::Blocked() const
{
    return !UIState::CanOpenInformationalPanel();
}

// DLL MoveList.cpp CheckMove: el F3:E5 llega una sola vez, al entrar al mapa, y el
// server no evalúa al personaje (manda CanMove = 1 siempre). El DLL recalculaba la
// disponibilidad en cada render con el estado actual del héroe; el server sigue
// validando el /move.
bool CMoveList::CheckMove(const Proto::MOVE_LIST_INFO& map) const
{
    if (!map.CanMove) return false;
    const BYTE* attr = (const BYTE*)(uintptr_t)CharacterAttribute;
    const BYTE* hero = (const BYTE*)(uintptr_t)Hero;
    if (!attr || !hero) return false;
    const WORD level = *(const WORD*)(attr + 0x0E);
    const int minLevel = MinLevelFor(map);
    if (minLevel != -1 && level < minLevel) return false;
    if (map.MaxLevel != -1 && level > map.MaxLevel) return false;
    if (map.MinReset != -1 && m_Resets < (DWORD)map.MinReset) return false;
    if (map.MaxReset != -1 && m_Resets > (DWORD)map.MaxReset) return false;
    if (*(const DWORD*)(attr + 0x548) < map.Money) return false;
    if (m_PKLimitFree == 0 && AsCharacter(hero)->PK >= PKLVL_OUTLAW) return false;
    const short wing = *(const short*)&((CHARACTER*)(uintptr_t)(hero))->Wing.Type;
    const short helper = *(const short*)&((CHARACTER*)(uintptr_t)(hero))->Helper.Type;
    const bool uniria = helper == GET_ITEM_MODEL(13, 2);
    const bool dinorant = helper == GET_ITEM_MODEL(13, 3);
    if (map.MapNumber == MAP_ATLANS && (uniria || dinorant)) return false;
    if (map.MapNumber == MAP_ICARUS && ((wing == -1 && !dinorant) || uniria)) return false;
    return true;
}

int CMoveList::VisibleRows() const
{
    const int remaining = m_Count - m_Page * RowsPerPage;
    return remaining < RowsPerPage ? remaining : RowsPerPage;
}

void CMoveList::Toggle()
{
    if (Blocked()) { m_Open = false; return; }
    // DLL: los paneles M y H comparten espacio y se cierran mutuamente.
    if (!m_Open) { gEventTimer.Close(); gMiniMap.Close(); g_MuHelperUI.Close(); }
    m_Open = !m_Open;
    PlayBuffer(25, 0, 0);
}

void CMoveList::UpdateMouse()
{
    if (Blocked()) { m_Open = false; return; }
    if (!m_Open) return;
    const int rows = VisibleRows();
#ifdef MU_MOBILE
    const MobileMoveBounds b = CalcMobileBounds(rows);
    const bool insidePanel = MobileInside(b.x, b.y, b.w, b.h);
    UIState::CaptureMouseForUI();
    const bool click = MouseLButtonPush != 0;
    MouseLButton = 0;
    MouseLButtonPush = 0;
    MouseLButtonPop = 0;
    if (!click) return;
    // Tap outside modal closes it cleanly.
    if (!insidePanel) { Toggle(); return; }
    // Top-right X button
    const int topCloseX = b.x + b.w - MobileMoveLayout::PadX - MobileMoveLayout::CloseTopW;
    const int topCloseY = b.y + 6;
    if (MobileInside(topCloseX, topCloseY, MobileMoveLayout::CloseTopW, MobileMoveLayout::CloseTopH)) {
        Toggle();
        return;
    }
    // Footer buttons (Prev / Close / Next)
    const int contentW = b.w - 2 * MobileMoveLayout::PadX;
    const int contentX = b.x + MobileMoveLayout::PadX;
    const bool hasPages = m_Count > RowsPerPage;
    if (hasPages) {
        const int btnW = (contentW - 16) / 3;
        if (MobileInside(contentX, b.footerY, btnW, MobileMoveLayout::FooterBtnH) && m_Page > 0) {
            --m_Page;
            PlayBuffer(25, 0, 0);
            return;
        }
        if (MobileInside(contentX + btnW + 8, b.footerY, btnW, MobileMoveLayout::FooterBtnH)) {
            Toggle();
            return;
        }
        if (MobileInside(contentX + (btnW + 8) * 2, b.footerY, btnW, MobileMoveLayout::FooterBtnH) &&
            (m_Page + 1) * RowsPerPage < m_Count) {
            ++m_Page;
            PlayBuffer(25, 0, 0);
            return;
        }
    } else {
        const int closeW = 140;
        const int closeX = b.x + (b.w - closeW) / 2;
        if (MobileInside(closeX, b.footerY, closeW, MobileMoveLayout::FooterBtnH)) {
            Toggle();
            return;
        }
    }
    // Individual map buttons (3-column grid)
    for (int i = 0; i < rows; ++i) {
        const int col = i % MobileMoveLayout::Cols;
        const int row = i / MobileMoveLayout::Cols;
        const int bx = contentX + col * (MobileMoveLayout::BtnW + MobileMoveLayout::GapX);
        const int by = b.gridY + row * (MobileMoveLayout::BtnH + MobileMoveLayout::GapY);
        if (!MobileInside(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH)) continue;
        const auto& map = m_Maps[m_Page * RowsPerPage + i];
        if (!CheckMove(map)) return;
        char command[64];
        Platform::TextFormatSecure(command, "/move %s", map.MapName);
        SendChat(command);
        Toggle();
        return;
    }
    return;
#else
    if (!Inside(Layout::X, Layout::Y, Layout::Width, Layout::BaseHeight + rows * Layout::RowStep)) return;
    UIState::CaptureMouseForUI();
    const bool click = MouseLButtonPush != 0;
    MouseLButton = 0;
    MouseLButtonPush = 0;
    MouseLButtonPop = 0;
    if (!click) return;
    const int footer = Layout::FooterY + rows * Layout::RowStep;
    const int closeX = m_Count > RowsPerPage ? Layout::CloseX : Layout::ContentX;
    const int closeWidth = m_Count > RowsPerPage ? Layout::ButtonWidth : Layout::ContentWidth;
    if (Inside(closeX, footer, closeWidth, Layout::RowStep)) { Toggle(); return; }
    if (m_Count > RowsPerPage) {
        if (Inside(Layout::PreviousX, footer, Layout::ButtonWidth, Layout::RowStep) && m_Page > 0) { --m_Page; return; }
        if (Inside(Layout::NextX, footer, Layout::ButtonWidth, Layout::RowStep) && (m_Page + 1) * RowsPerPage < m_Count) {
            ++m_Page; return;
        }
    }
    for (int i = 0; i < rows; ++i) {
        if (!Inside(Layout::ContentX, Layout::RowsY + i * Layout::RowStep, Layout::ContentWidth, Layout::RowHeight)) continue;
        const auto& map = m_Maps[m_Page * RowsPerPage + i];
        if (!CheckMove(map)) return;
        char command[64];
        Platform::TextFormatSecure(command, "/move %s", map.MapName);
        // DESVIACION (DLL MoveList.cpp): el server valida saldo, PK, equipo y requisitos.
        SendChat(command); // C1/00 mediante gNetwork; conserva el límite de frecuencia.
        Toggle();
        return;
    }
#endif
}

void CMoveList::Render()
{
    if (!m_Open || Blocked()) return;
    const int rows = VisibleRows();
    const DWORD color = m_dwTextColor, back = m_dwBackColor;
    HGDIOBJ font = gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwBackColor = 0;
#ifdef MU_MOBILE
    const MobileMoveBounds b = CalcMobileBounds(rows);
    const int contentX = b.x + MobileMoveLayout::PadX;
    const int contentW = b.w - 2 * MobileMoveLayout::PadX;

    // Dimmed full-screen backdrop
    MobileRect(-400, 0, 1440, 480, 0.0f, 0.0f, 0.0f, 0.45f);
    // Main centered compact uniform-grey card
    MobileRect(b.x, b.y, b.w, b.h, 0.13f, 0.14f, 0.15f, 0.94f);
    MobileBorder(b.x, b.y, b.w, b.h, 0.56f, 0.58f, 0.62f, 0.95f);
    // Title bar strip (grey)
    MobileRect(b.x + 1, b.y + 1, b.w - 2, MobileMoveLayout::HeaderH - 4, 0.19f, 0.20f, 0.22f, 0.96f);
    MobileRect(b.x + 1, b.y + MobileMoveLayout::HeaderH - 3, b.w - 2, 1, 0.45f, 0.47f, 0.50f, 0.85f);
    m_dwTextColor = 0xFFE6E8ECu;
    if (m_Count > RowsPerPage) {
        const int totalPages = (m_Count + RowsPerPage - 1) / RowsPerPage;
        char title[64];
        Platform::TextFormatSecure(title, "%s (%d/%d)", gClientText.Get(ClientTextId::MoveTitle), m_Page + 1, totalPages);
        MobileText(contentX, b.y + 7, title, contentW);
    } else {
        MobileText(contentX, b.y + 7, gClientText.Get(ClientTextId::MoveTitle), contentW);
    }
    // Top-right X close button (grey)
    const int topCloseX = b.x + b.w - MobileMoveLayout::PadX - MobileMoveLayout::CloseTopW;
    const int topCloseY = b.y + 5;
    const bool topCloseHover = MobileInside(topCloseX, topCloseY, MobileMoveLayout::CloseTopW, MobileMoveLayout::CloseTopH);
    MobileRect(topCloseX, topCloseY, MobileMoveLayout::CloseTopW, MobileMoveLayout::CloseTopH,
               topCloseHover ? 0.40f : 0.27f, topCloseHover ? 0.42f : 0.28f, topCloseHover ? 0.45f : 0.30f, 0.95f);
    MobileBorder(topCloseX, topCloseY, MobileMoveLayout::CloseTopW, MobileMoveLayout::CloseTopH, 0.60f, 0.62f, 0.66f, 0.9f);
    m_dwTextColor = 0xFFFFFFFFu;
    MobileText(topCloseX, topCloseY + 3, "X", MobileMoveLayout::CloseTopW);

    if (!m_Count) {
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        m_dwTextColor = 0xFFD0D4DCu;
        MobileText(contentX, b.gridY + 10,
                   gClientText.Get(m_Received ? ClientTextId::MoveEmpty : ClientTextId::MoveWaiting),
                   contentW);
    }

    // Individual map buttons in a 3-column uniform-grey grid
    for (int i = 0; i < rows; ++i) {
        const auto& map = m_Maps[m_Page * RowsPerPage + i];
        const int col = i % MobileMoveLayout::Cols;
        const int row = i / MobileMoveLayout::Cols;
        const int bx = contentX + col * (MobileMoveLayout::BtnW + MobileMoveLayout::GapX);
        const int by = b.gridY + row * (MobileMoveLayout::BtnH + MobileMoveLayout::GapY);
        const bool canMove = CheckMove(map);
        const bool hover = MobileInside(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH);

        if (canMove) {
            if (hover) {
                MobileRect(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH, 0.36f, 0.38f, 0.41f, 0.96f);
                MobileBorder(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH, 0.78f, 0.80f, 0.84f, 1.0f);
            } else {
                MobileRect(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH, 0.21f, 0.22f, 0.24f, 0.94f);
                MobileBorder(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH, 0.48f, 0.50f, 0.54f, 0.88f);
            }
        } else {
            MobileRect(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH, 0.14f, 0.14f, 0.15f, 0.86f);
            MobileBorder(bx, by, MobileMoveLayout::BtnW, MobileMoveLayout::BtnH, 0.30f, 0.31f, 0.34f, 0.72f);
        }

        // Line 1: Bold map name
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
        m_dwTextColor = canMove ? 0xFFFFFFFFu : 0xFF7A7E86u;
        MobileText(bx + 3, by + 3, map.MapName, MobileMoveLayout::BtnW - 6);

        // Line 2: Level + Zen (+ VIP star)
        gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
        char sub[48];
        const int minLevel = MinLevelFor(map);
        if (minLevel == -1) {
            Platform::TextFormatSecure(sub, "Lv ~ | %lu Zen%s",
                (unsigned long)map.Money, map.AccountLevel > 0 ? "*" : "");
        } else {
            Platform::TextFormatSecure(sub, "Lv %d | %lu Zen%s",
                minLevel, (unsigned long)map.Money, map.AccountLevel > 0 ? "*" : "");
        }
        m_dwTextColor = canMove ? 0xFFB8BEC8u : 0xFF5A5E66u;
        MobileText(bx + 3, by + 16, sub, MobileMoveLayout::BtnW - 6);
    }

    // Footer buttons (uniform grey)
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_BOLD));
    m_dwTextColor = 0xFFFFFFFFu;
    const bool hasPages = m_Count > RowsPerPage;
    if (hasPages) {
        const int btnW = (contentW - 12) / 3;
        const bool canPrev = m_Page > 0;
        const bool canNext = (m_Page + 1) * RowsPerPage < m_Count;
        // Prev
        const bool prevHover = canPrev && MobileInside(contentX, b.footerY, btnW, MobileMoveLayout::FooterBtnH);
        MobileRect(contentX, b.footerY, btnW, MobileMoveLayout::FooterBtnH,
                   canPrev ? (prevHover ? 0.36f : 0.24f) : 0.15f,
                   canPrev ? (prevHover ? 0.38f : 0.25f) : 0.16f,
                   canPrev ? (prevHover ? 0.41f : 0.27f) : 0.17f, 0.95f);
        MobileBorder(contentX, b.footerY, btnW, MobileMoveLayout::FooterBtnH, 0.52f, 0.54f, 0.58f, canPrev ? 0.9f : 0.35f);
        m_dwTextColor = canPrev ? 0xFFFFFFFFu : 0xFF666A70u;
        MobileText(contentX, b.footerY + 5, gClientText.Get(ClientTextId::PagePrevious), btnW);

        // Close
        const int closeX = contentX + btnW + 6;
        const bool closeHover = MobileInside(closeX, b.footerY, btnW, MobileMoveLayout::FooterBtnH);
        MobileRect(closeX, b.footerY, btnW, MobileMoveLayout::FooterBtnH,
                   closeHover ? 0.38f : 0.26f, closeHover ? 0.40f : 0.27f, closeHover ? 0.43f : 0.29f, 0.95f);
        MobileBorder(closeX, b.footerY, btnW, MobileMoveLayout::FooterBtnH, 0.58f, 0.60f, 0.64f, 0.9f);
        m_dwTextColor = 0xFFFFFFFFu;
        MobileText(closeX, b.footerY + 5, GlobalText[247], btnW);

        // Next
        const int nextX = contentX + (btnW + 6) * 2;
        const bool nextHover = canNext && MobileInside(nextX, b.footerY, btnW, MobileMoveLayout::FooterBtnH);
        MobileRect(nextX, b.footerY, btnW, MobileMoveLayout::FooterBtnH,
                   canNext ? (nextHover ? 0.36f : 0.24f) : 0.15f,
                   canNext ? (nextHover ? 0.38f : 0.25f) : 0.16f,
                   canNext ? (nextHover ? 0.41f : 0.27f) : 0.17f, 0.95f);
        MobileBorder(nextX, b.footerY, btnW, MobileMoveLayout::FooterBtnH, 0.52f, 0.54f, 0.58f, canNext ? 0.9f : 0.35f);
        m_dwTextColor = canNext ? 0xFFFFFFFFu : 0xFF666A70u;
        MobileText(nextX, b.footerY + 5, gClientText.Get(ClientTextId::PageNext), btnW);
    } else {
        const int closeW = 110;
        const int closeX = b.x + (b.w - closeW) / 2;
        const bool closeHover = MobileInside(closeX, b.footerY, closeW, MobileMoveLayout::FooterBtnH);
        MobileRect(closeX, b.footerY, closeW, MobileMoveLayout::FooterBtnH,
                   closeHover ? 0.38f : 0.26f, closeHover ? 0.40f : 0.27f, closeHover ? 0.43f : 0.29f, 0.95f);
        MobileBorder(closeX, b.footerY, closeW, MobileMoveLayout::FooterBtnH, 0.58f, 0.60f, 0.64f, 0.9f);
        m_dwTextColor = 0xFFFFFFFFu;
        MobileText(closeX, b.footerY + 5, GlobalText[247], closeW);
    }

    gFont.SelectFont(gFont.GetTextDC(), font);
    m_dwTextColor = color;
    m_dwBackColor = back;
    Gfx::Color4f(1, 1, 1, 1);
#else
    Rect(Layout::X, Layout::Y, Layout::Width, Layout::BaseHeight + rows * Layout::RowStep, 0, 0, 0, .8f);
    m_dwTextColor = 0xFF1ACCFFu;
    Text(Layout::ContentX, Layout::TitleY, gClientText.Get(ClientTextId::MoveTitle), Layout::ContentWidth);
    gFont.SelectFont(gFont.GetTextDC(), gFont.GetFont(FONT_NORMAL));
    m_dwTextColor = 0xFFFFCC66;
    Text(Layout::MapX, Layout::HeaderY, gClientText.Get(ClientTextId::MoveMap), Layout::MapWidth);
    Text(Layout::LevelX, Layout::HeaderY, GlobalText[161], Layout::LevelWidth);
    Text(Layout::ZenX, Layout::HeaderY, GlobalText[100], Layout::ZenWidth);
    Text(Layout::VipX, Layout::HeaderY, gClientText.Get(ClientTextId::MoveVip), Layout::VipWidth);
    m_dwTextColor = 0xFFFFFFFF;
    if (!m_Count) Text(Layout::ContentX, Layout::RowsY, gClientText.Get(m_Received ? ClientTextId::MoveEmpty : ClientTextId::MoveWaiting), Layout::ContentWidth);
    for (int i = 0; i < rows; ++i) {
        const auto& map = m_Maps[m_Page * RowsPerPage + i];
        const int y = Layout::RowsY + i * Layout::RowStep;
        if (Inside(Layout::ContentX, y, Layout::ContentWidth, Layout::RowHeight)) {
            Rect(Layout::ContentX, y, Layout::ContentWidth, Layout::RowHeight, .8f, .8f, .1f, .6f);
        }
        m_dwTextColor = CheckMove(map) ? 0xFFFFFFFF : 0xFF1127A4;
        Text(Layout::MapX, y, map.MapName, Layout::MapWidth);
        char text[32];
        const int minLevel = MinLevelFor(map);
        if (minLevel == -1) Platform::TextCopySecure(text, "~"); else Platform::TextFormatSecure(text, "%d", minLevel);
        Text(Layout::LevelX, y, text, Layout::LevelWidth);
        Platform::TextFormatSecure(text, "%lu", (unsigned long)map.Money); Text(Layout::ZenX, y, text, Layout::ZenWidth);
        if (map.AccountLevel > 0) Text(Layout::VipX, y, "*", Layout::VipWidth);
    }
    m_dwTextColor = 0xFFFFFFFF;
    const int footer = Layout::FooterY + rows * Layout::RowStep;
    const int closeX = m_Count > RowsPerPage ? Layout::CloseX : Layout::ContentX;
    const int closeWidth = m_Count > RowsPerPage ? Layout::ButtonWidth : Layout::ContentWidth;
    // Cierre rojo como en el DLL; dejar lugar a los botones si hay paginación.
    const bool closeHover = Inside(closeX, footer, closeWidth, Layout::RowStep);
    Rect(closeX, footer, closeWidth, Layout::RowStep, closeHover ? 1.0f : .8f, 0, 0, 1);
    Text(closeX, footer, GlobalText[247], closeWidth);
    if (m_Count > RowsPerPage) {
        if (m_Page > 0) Text(Layout::PreviousX, footer, gClientText.Get(ClientTextId::PagePrevious), Layout::ButtonWidth);
        if ((m_Page + 1) * RowsPerPage < m_Count) Text(Layout::NextX, footer, gClientText.Get(ClientTextId::PageNext), Layout::ButtonWidth);
    }
    gFont.SelectFont(gFont.GetTextDC(), font);
    m_dwTextColor = color;
    m_dwBackColor = back;
    Gfx::Color4f(1, 1, 1, 1);
#endif
}
