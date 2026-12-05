// Font.cpp — CFont. Ver Font.h.

#include "stdafx.h"
#include "render/GlyphAtlas.h"
#include <algorithm>
#ifndef _WIN32
#include <strings.h>
#define _stricmp strcasecmp
#endif
#include "app/core/Font.h"
#include "app/config/UserSettings.h"
#include "render/text/TextCore.h"
#if defined(_WIN32) && !defined(MU_SDL_FONTS)
#include "render/BufferedDraw.h"
#include "render/Gfx.h"
#include "render/RenderState.h"
#include <d2d1.h>
#include <dwrite.h>
#include <unordered_map>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#endif
#ifdef MU_SDL_FONTS
#include "platform/SDL3/SDLFont.h"
#include "render/text/TextCore.h"
#include "render/text/TextShaper.h"
#include "render/text/TextAtlas.h"
#include <stdexcept>
namespace {
Platform::SDLFont portableFonts[MAX_FONT_TYPES];
TextEngine::FontStack portableStacks[MAX_FONT_TYPES];
}
#endif

CFont gFont;

HGDIOBJ CFont::SelectFont(HDC dc, HGDIOBJ font)
{
#ifdef _WIN32
    return ::SelectObject(dc, font);
#else
    if (dc != m_hTextDC) return nullptr;
    for (int i = 0; i < MAX_FONT_TYPES; ++i) {
        if (font == m_Fonts[i]) {
            auto previous = m_Fonts[m_SelectedFont];
            m_SelectedFont = i;
            return previous;
        }
    }
    return nullptr;
#endif
}
HFONT CFont::CurrentFont(HDC dc) const
{
#ifdef _WIN32
    return (HFONT)::GetCurrentObject(dc, OBJ_FONT);
#else
    return dc == m_hTextDC ? m_Fonts[m_SelectedFont] : nullptr;
#endif
}


void CFont::Create(DWORD windowWidth)
{
    const UserFontSettings& cfg = gUserSettings.GetFont();
#ifndef _WIN32
    m_Height = cfg.present ? cfg.height : windowWidth == 800 ? 13 : windowWidth == 1024 ? 14 : windowWidth >= 1280 ? 15 : 12;
    CreatePortableFonts(windowWidth);
    for (int i = 0; i < MAX_FONT_TYPES; ++i)
        m_Fonts[i] = reinterpret_cast<HFONT>(&portableFonts[i]);
    m_SelectedFont = FONT_NORMAL;
#else
    if (cfg.present) {
        // DESVIACION (DLL, Font.cpp): la fuente sale de Config.ini [Font]. El
        // alto es fijo (no depende de la resolución), con tope 25; la fuente
        // común puede ir en negrita (FontBold) y la grande mide el doble.
        m_Height = cfg.height;
        const DWORD pitch = DEFAULT_PITCH;
        m_Fonts[FONT_NORMAL] = CreateFontA(m_Height, cfg.width, 0, 0,
                                           cfg.bold ? FW_BOLD : FW_NORMAL,
                                           cfg.italic, cfg.underline, cfg.strikeOut,
                                           cfg.charset, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           cfg.quality, pitch, cfg.faceName);
        m_Fonts[FONT_BOLD]   = CreateFontA(m_Height, cfg.width, 0, 0, FW_BOLD,
                                           cfg.italic, cfg.underline, cfg.strikeOut,
                                           cfg.charset, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           cfg.quality, pitch, cfg.faceName);
        m_Fonts[FONT_BIG]    = CreateFontA(m_Height * 2, cfg.width, 0, 0, FW_BOLD,
                                           cfg.italic, cfg.underline, cfg.strikeOut,
                                           cfg.charset, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           cfg.quality, pitch, cfg.faceName);
        CreatePortableFonts(windowWidth);
        return;
    }

    // Sin [Font] en Config.ini: como el binario (WinMain, paso 15). El alto
    // depende de la resolución.
    int fontSize = 0x0c;                              // 640x480
    if      (windowWidth == 0x320) fontSize = 0x0d;   // 800
    else if (windowWidth == 0x400) fontSize = 0x0e;   // 1024
    else if (windowWidth >= 0x500) fontSize = 0x0f;   // 1280 o más
    m_Height = fontSize;

    // DESVIACION: el binario usa 129 (HANGEUL_CHARSET) porque su Text.bmd es
    // coreano. El nuestro está en Windows-1252, y con HANGEUL_CHARSET la GDI
    // toma los bytes 0x81..0xFE como primer byte de un par DBCS y se come el
    // carácter siguiente ("da? o" en vez de "daño"). En el original sale de
    // g_dwCharSet según el idioma; para datos en 1252 corresponde DEFAULT_CHARSET.
    const DWORD charSet = DEFAULT_CHARSET;

    m_Fonts[FONT_NORMAL] = CreateFontA(fontSize, 0, 0, 0, 400, 0, 0, 0, charSet, 0, 0, 0, 0, "Arial");
    m_Fonts[FONT_BOLD]   = CreateFontA(fontSize, 0, 0, 0, 700, 0, 0, 0, charSet, 0, 0, 0, 0, "Arial");
    // IDA WinMain 0x41F151: el doble de la base (m_Height - 1), bold.
    m_Fonts[FONT_BIG]    = CreateFontA(2 * (fontSize - 1), 0, 0, 0, 700, 0, 0, 0, charSet, 0, 0, 0, 0, "Arial");
    CreatePortableFonts(windowWidth);
#endif
}

void CFont::CreateTextSurface(HDC hdc, LONG width, LONG height)
{
    m_SurfaceWidth = width;
    m_SurfaceHeight = height;
#ifdef MU_SDL_FONTS
    // El DC conserva temporalmente la selección HFONT de los callers Windows.
    // FreeType escribe en memoria propia, nunca en una superficie GDI.
#ifdef _WIN32
    m_hTextDC = CreateCompatibleDC(hdc);
#else
    m_hTextDC = reinterpret_cast<HDC>(this);
#endif
    m_Mask.assign(size_t((width * 3 + 3) & ~3) * height, 0);
    m_pTextBits = m_Mask.data();
    return;
#else
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = width;
    bmi.bmiHeader.biHeight      = -height;   // de arriba hacia abajo
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    m_hTextBitmap = CreateDIBSection(hdc, &bmi, DIB_RGB_COLORS, &m_pTextBits, nullptr, 0);
    m_hTextDC     = CreateCompatibleDC(hdc);
    SelectObject(m_hTextDC, m_hTextBitmap);
    SetBkMode(m_hTextDC, TRANSPARENT);
#endif
}

void CFont::Reload(DWORD windowWidth)
{
#if defined(_WIN32) && !defined(MU_SDL_FONTS)
    Win32Emoji::Release();
#endif
    for (HFONT& font : m_Fonts) {
#ifdef _WIN32
        if (font) DeleteObject(font);
#endif
        font = nullptr;
    }
    Create(windowWidth);
    if (m_hTextDC) SelectFont(m_hTextDC, m_Fonts[FONT_NORMAL]);
}

void CFont::Release()
{
#if defined(_WIN32) && !defined(MU_SDL_FONTS)
    Win32Emoji::Release();
#endif
    for (HFONT& font : m_Fonts) {
#ifdef _WIN32
        if (font) DeleteObject(font);
#endif
        font = nullptr;
    }
#ifdef _WIN32
    if (m_hTextDC)     DeleteDC(m_hTextDC);
    if (m_hTextBitmap) DeleteObject(m_hTextBitmap);
#else
    m_Mask.clear();
#endif
    m_hTextDC     = NULL;
    m_hTextBitmap = NULL;
    m_pTextBits   = nullptr;
}

#if defined(_WIN32) && !defined(MU_SDL_FONTS)
namespace Win32Emoji {
namespace {
struct Entry { Gfx::Texture texture = 0; int side = 0; };
ID2D1Factory* s_d2d = nullptr;
IDWriteFactory* s_dwrite = nullptr;
ID2D1DCRenderTarget* s_rt = nullptr;
ID2D1SolidColorBrush* s_brush = nullptr;
bool s_initTried = false;
HDC s_dibDC = nullptr;
HBITMAP s_dibBmp = nullptr;
void* s_dibBits = nullptr;
int s_dibSide = 0;
std::unordered_map<int, IDWriteTextFormat*> s_formats;
std::unordered_map<std::string, Entry> s_entries;

int CellSizeForDC(HDC dc)
{
    TEXTMETRICA tm = {};
    if (dc && GetTextMetricsA(dc, &tm) && tm.tmHeight > 0) return tm.tmHeight;
    return gFont.GetHeight() > 0 ? gFont.GetHeight() : 14;
}

bool EnsureD2D()
{
    if (s_rt && s_brush && s_dwrite) return true;
    if (s_initTried) return false;
    s_initTried = true;
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &s_d2d)) || !s_d2d) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                   reinterpret_cast<IUnknown**>(&s_dwrite))) || !s_dwrite) return false;
    const D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
    if (FAILED(s_d2d->CreateDCRenderTarget(&props, &s_rt)) || !s_rt) return false;
    if (FAILED(s_rt->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f), &s_brush)) || !s_brush) return false;
    s_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    return true;
}

bool EnsureDIB(int side)
{
    if (s_dibBmp && s_dibSide >= side && s_dibBits) return true;
    if (s_dibBmp) { DeleteObject(s_dibBmp); s_dibBmp = nullptr; }
    if (!s_dibDC) s_dibDC = CreateCompatibleDC(nullptr);
    if (!s_dibDC) return false;
    BITMAPINFO bmi = {};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = side;
    bmi.bmiHeader.biHeight = -side;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    s_dibBmp = CreateDIBSection(s_dibDC, &bmi, DIB_RGB_COLORS, &s_dibBits, nullptr, 0);
    if (!s_dibBmp || !s_dibBits) return false;
    SelectObject(s_dibDC, s_dibBmp);
    s_dibSide = side;
    return true;
}

IDWriteTextFormat* FormatForSize(int side)
{
    auto it = s_formats.find(side);
    if (it != s_formats.end()) return it->second;
    IDWriteTextFormat* fmt = nullptr;
    const float emSize = (float)side * 0.84f;
    if (FAILED(s_dwrite->CreateTextFormat(L"Segoe UI Emoji", nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
            emSize, L"en-us", &fmt)) || !fmt)
        return nullptr;
    fmt->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    fmt->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    s_formats.emplace(side, fmt);
    return fmt;
}

const Entry* FindOrCreate(int side, const char* utf8, int bytes)
{
    std::string key;
    key.reserve((size_t)bytes + 8);
    key.append(std::to_string(side));
    key.push_back(':');
    key.append(utf8, (size_t)bytes);
    auto it = s_entries.find(key);
    if (it != s_entries.end()) return it->second.texture ? &it->second : nullptr;

    Entry entry{ 0, side };
    if (!EnsureD2D() || !EnsureDIB(side)) {
        s_entries.emplace(std::move(key), entry);
        return nullptr;
    }
    IDWriteTextFormat* fmt = FormatForSize(side);
    wchar_t wide[32] = {};
    const int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8, bytes, wide, 31);
    if (!fmt || wlen <= 0) {
        s_entries.emplace(std::move(key), entry);
        return nullptr;
    }

    const int stride = s_dibSide;
    for (int y = 0; y < side; ++y)
        memset(static_cast<uint32_t*>(s_dibBits) + size_t(y) * stride, 0, size_t(side) * 4);

    RECT rc = { 0, 0, side, side };
    if (FAILED(s_rt->BindDC(s_dibDC, &rc))) {
        s_entries.emplace(std::move(key), entry);
        return nullptr;
    }
    s_rt->BeginDraw();
    s_rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    const D2D1_RECT_F layout = D2D1::RectF(0.0f, 0.0f, (float)side, (float)side);
    s_rt->DrawText(wide, (UINT32)wlen, fmt, &layout, s_brush, D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    if (FAILED(s_rt->EndDraw())) {
        s_entries.emplace(std::move(key), entry);
        return nullptr;
    }

    std::vector<unsigned char> rgba(size_t(side) * side * 4, 0);
    const unsigned char* src = static_cast<const unsigned char*>(s_dibBits);
    for (int y = 0; y < side; ++y) {
        const unsigned char* row = src + size_t(y) * stride * 4;
        for (int x = 0; x < side; ++x) {
            unsigned char b = row[x * 4 + 0];
            unsigned char g = row[x * 4 + 1];
            unsigned char r = row[x * 4 + 2];
            unsigned char a = row[x * 4 + 3];
            if (a > 0 && a < 255) {
                r = (unsigned char)(std::min)(255, (int)r * 255 / a);
                g = (unsigned char)(std::min)(255, (int)g * 255 / a);
                b = (unsigned char)(std::min)(255, (int)b * 255 / a);
            }
            const size_t dst = (size_t(y) * side + x) * 4;
            rgba[dst + 0] = r;
            rgba[dst + 1] = g;
            rgba[dst + 2] = b;
            rgba[dst + 3] = a;
        }
    }

    BufferedDraw::Suspend();
    const Gfx::Texture bound = RenderState::Get().texture;
    const int alignment = Gfx::UnpackAlignment();
    Gfx::SetUnpackAlignment(1);
    entry.texture = Gfx::CreateTexture();
    Gfx::BindTexture(entry.texture);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValue::ClampToEdge);
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValue::ClampToEdge);
    Gfx::TexImage2D(4, side, side, Gfx::Format::RGBA, rgba.data());
    Gfx::SetUnpackAlignment(alignment);
    Gfx::BindTexture(bound);

    auto inserted = s_entries.emplace(std::move(key), entry);
    return inserted.first->second.texture ? &inserted.first->second : nullptr;
}

bool IsWindows1252Cluster(std::string_view cluster, unsigned char& outByte)
{
    char32_t cp = 0;
    const std::size_t n = TextEngine::Decode(cluster, 0, cp);
    return n > 0 && n == cluster.size() && TextEngine::EncodeWindows1252(cp, outByte);
}

void ReleaseAll()
{
    for (auto& kv : s_entries) if (kv.second.texture) Gfx::DeleteTexture(kv.second.texture);
    s_entries.clear();
    for (auto& kv : s_formats) if (kv.second) kv.second->Release();
    s_formats.clear();
    if (s_brush) { s_brush->Release(); s_brush = nullptr; }
    if (s_rt) { s_rt->Release(); s_rt = nullptr; }
    if (s_dwrite) { s_dwrite->Release(); s_dwrite = nullptr; }
    if (s_d2d) { s_d2d->Release(); s_d2d = nullptr; }
    if (s_dibBmp) { DeleteObject(s_dibBmp); s_dibBmp = nullptr; }
    if (s_dibDC) { DeleteDC(s_dibDC); s_dibDC = nullptr; }
    s_dibBits = nullptr;
    s_dibSide = 0;
    s_initTried = false;
}

bool IsAsciiOnly(std::string_view sv)
{
    for (unsigned char c : sv) if (c >= 0x80) return false;
    return true;
}

bool DrawCluster(HDC dc, const char* utf8, int bytes, float x, float rasterY,
                 int ascent, unsigned char alpha, int vw, int vh, int* outAdvance)
{
    const int side = CellSizeForDC(dc);
    if (outAdvance) *outAdvance = side;
    const Entry* e = FindOrCreate(side, utf8, bytes);
    if (!e || !e->texture) return false;

    BufferedDraw::Flush();
    const auto mode = RenderState::MatrixMode();
    Gfx::PushAttrib(Gfx::AttribEnable | Gfx::AttribCurrent | Gfx::AttribViewport | Gfx::AttribTexture | Gfx::AttribColorBuffer);
    Gfx::MatrixMode(Gfx::Matrix::Texture); Gfx::PushMatrix(); Gfx::LoadIdentity();
    Gfx::MatrixMode(Gfx::Matrix::Projection); Gfx::PushMatrix(); Gfx::LoadIdentity(); Gfx::Ortho2D(0, vw, 0, vh);
    Gfx::MatrixMode(Gfx::Matrix::ModelView); Gfx::PushMatrix(); Gfx::LoadIdentity(); Gfx::Viewport(0, 0, vw, vh);
    Gfx::Enable(Gfx::Cap::Texture2D);
    Gfx::BindTexture(e->texture);
    Gfx::Disable(Gfx::Cap::CullFace);
    Gfx::Disable(Gfx::Cap::PolygonSmooth);
    Gfx::TexEnvMode(Gfx::TexEnv::Modulate);
    Gfx::Disable(Gfx::Cap::AlphaTest);
    Gfx::Enable(Gfx::Cap::Blend);
    Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);

    const float x0 = std::floor(x);
    const float x1 = x0 + (float)e->side;
    const float y1 = std::floor(rasterY) + (float)ascent;
    const float y0 = y1 - (float)e->side;
    BufferedDraw::Color4ub(255, 255, 255, alpha);
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    BufferedDraw::TexCoord2f(0.0f, 1.0f); BufferedDraw::Vertex2f(x0, y0);
    BufferedDraw::TexCoord2f(1.0f, 1.0f); BufferedDraw::Vertex2f(x1, y0);
    BufferedDraw::TexCoord2f(1.0f, 0.0f); BufferedDraw::Vertex2f(x1, y1);
    BufferedDraw::TexCoord2f(0.0f, 0.0f); BufferedDraw::Vertex2f(x0, y1);
    BufferedDraw::End();

    Gfx::MatrixMode(Gfx::Matrix::ModelView); Gfx::PopMatrix();
    Gfx::MatrixMode(Gfx::Matrix::Projection); Gfx::PopMatrix();
    Gfx::MatrixMode(Gfx::Matrix::Texture); Gfx::PopMatrix();
    Gfx::MatrixMode(mode);
    Gfx::PopAttrib();
    return true;
}

template<class OnLegacy, class OnEmoji>
void WalkSegments(std::string_view sv, OnLegacy onLegacy, OnEmoji onEmoji)
{
    std::string legacy;
    std::size_t off = 0;
    while (off < sv.size()) {
        const std::size_t next = TextEngine::NextCluster(sv, off);
        if (next <= off) break;
        const std::string_view cluster = sv.substr(off, next - off);
        unsigned char b = 0;
        if (IsWindows1252Cluster(cluster, b)) {
            legacy.push_back(static_cast<char>(b));
        } else {
            if (!legacy.empty()) { onLegacy(legacy); legacy.clear(); }
            onEmoji(cluster);
        }
        off = next;
    }
    if (!legacy.empty()) onLegacy(legacy);
}

BOOL Measure(HDC dc, LPCSTR text, int count, SIZE* size)
{
    if (!size || count < 0 || (!text && count)) return FALSE;
    *size = {};
    if (!count) return TRUE;
    const std::string_view sv(text, size_t(count));
    if (IsAsciiOnly(sv)) return GetTextExtentPointA(dc, text, count, size);

    const int side = CellSizeForDC(dc);
    LONG totalCx = 0, maxCy = 0;
    bool ok = true;
    WalkSegments(sv,
        [&](const std::string& legacy) {
            SIZE seg = {};
            if (GetTextExtentPointA(dc, legacy.c_str(), (int)legacy.size(), &seg)) {
                totalCx += seg.cx;
                if (seg.cy > maxCy) maxCy = seg.cy;
            } else {
                ok = false;
            }
        },
        [&](std::string_view) {
            totalCx += side;
            if (side > maxCy) maxCy = side;
        });
    size->cx = totalCx;
    size->cy = maxCy;
    return ok ? TRUE : FALSE;
}
} // namespace

void Release() { ReleaseAll(); }

bool Draw(HDC dc, unsigned fontAtlas, float x, float rasterY, int ascent,
          const char* utf8, int bytes, unsigned char r, unsigned char g,
          unsigned char b, unsigned char alpha, int vw, int vh)
{
    if (!utf8 || bytes <= 0) return true;
    const std::string_view sv(utf8, size_t(bytes));
    if (IsAsciiOnly(sv)) {
        BufferedDraw::Color4ub(r, g, b, alpha);
        return GlyphAtlas::Draw(fontAtlas, x, rasterY, utf8, bytes, vw, vh);
    }

    float penX = x;
    WalkSegments(sv,
        [&](const std::string& legacy) {
            BufferedDraw::Color4ub(r, g, b, alpha);
            GlyphAtlas::Draw(fontAtlas, penX, rasterY, legacy.c_str(), (int)legacy.size(), vw, vh);
            SIZE seg = {};
            if (GetTextExtentPointA(dc, legacy.c_str(), (int)legacy.size(), &seg))
                penX += (float)seg.cx;
        },
        [&](std::string_view cluster) {
            int adv = 0;
            if (!DrawCluster(dc, cluster.data(), (int)cluster.size(), penX, rasterY, ascent, alpha, vw, vh, &adv)) {
                BufferedDraw::Color4ub(r, g, b, alpha);
                GlyphAtlas::Draw(fontAtlas, penX, rasterY, "?", 1, vw, vh);
                SIZE seg = {};
                if (GetTextExtentPointA(dc, "?", 1, &seg)) adv = seg.cx;
            }
            penX += (float)adv;
        });
    return true;
}
} // namespace Win32Emoji
#endif

#ifdef _WIN32
namespace {
int CALLBACK CollectFace(const LOGFONTA* lf, const TEXTMETRICA*, DWORD, LPARAM param)
{
    // Las familias con '@' son las variantes verticales de las fuentes asiáticas.
    if (lf->lfFaceName[0] && lf->lfFaceName[0] != '@')
        reinterpret_cast<std::vector<std::string>*>(param)->push_back(lf->lfFaceName);
    return 1;
}
}

#endif
int CFont::GetFaceCount()
{
    if (m_Faces.empty()) {
#ifdef MU_SDL_FONTS
        m_Faces.emplace_back("Liberation Sans");
#endif
#ifdef _WIN32
        LOGFONTA lf = {};
        lf.lfCharSet = DEFAULT_CHARSET;
        HDC dc = GetDC(NULL);
        EnumFontFamiliesExA(dc, &lf, CollectFace, (LPARAM)&m_Faces, 0);
        ReleaseDC(NULL, dc);
#else
        auto installed = Platform::SDLFont::InstalledFamilies();
        m_Faces.insert(m_Faces.end(), installed.begin(), installed.end());
#endif
        std::sort(m_Faces.begin(), m_Faces.end(), [](const std::string& a, const std::string& b) {
            return _stricmp(a.c_str(), b.c_str()) < 0;
        });
        m_Faces.erase(std::unique(m_Faces.begin(), m_Faces.end(), [](const std::string& a, const std::string& b) {
            return _stricmp(a.c_str(), b.c_str()) == 0;
        }), m_Faces.end());
    }
    return (int)m_Faces.size();
}

const char* CFont::GetFaceName(int index)
{
    return index >= 0 && index < GetFaceCount() ? m_Faces[index].c_str() : "";
}

int CFont::FindFace(const char* name)
{
    const int count = GetFaceCount();
    for (int i = 0; i < count; ++i)
        if (_stricmp(m_Faces[i].c_str(), name) == 0) return i;
    return -1;
}

void CFont::CreatePortableFonts(DWORD windowWidth)
{
    ++m_Generation;
#ifdef MU_SDL_FONTS
    const auto& cfg = gUserSettings.GetFont();
    // DESVIACION (Fase 4): FontQuality con suavizado (cualquiera menos
    // NONANTIALIASED, que es el default del DLL) rasteriza en grises.
    Platform::SDLFont::SetAntialias(cfg.present && cfg.quality != NONANTIALIASED_QUALITY);
    TextEngine::SetColorEmoji(gUserSettings.GetColorEmoji());
    for (int i = 0; i < MAX_FONT_TYPES; ++i) {
        const int height = i == FONT_BIG ? (cfg.present ? m_Height * 2 : (m_Height - 1) * 2) : m_Height;
        std::string error;
        if (!portableFonts[i].LoadFamily(cfg.present ? cfg.faceName : "Arial",
            i != FONT_NORMAL || (cfg.present && cfg.bold), cfg.present && cfg.italic, height,
            cfg.present ? cfg.width : 0, cfg.present && cfg.underline, cfg.present && cfg.strikeOut, error))
            throw std::runtime_error(error);
        portableStacks[i].Reset(&portableFonts[i], height, i != FONT_NORMAL || (cfg.present && cfg.bold));
    }
    // Las entradas del atlas apuntan a las caras anteriores.
    TextAtlas::Release();
#endif
    (void)windowWidth;
}

int CFont::SelectedFont(HDC dc) const
{
    const auto selected = CurrentFont(dc);
    for (int i = 0; i < MAX_FONT_TYPES; ++i) if (selected == m_Fonts[i]) return i;
    return FONT_NORMAL;
}

const TextEngine::ShapedText* CFont::Shape(HDC dc, LPCSTR text, int count)
{
#ifdef MU_SDL_FONTS
    if (!text || count < 0) return nullptr;
    // El texto del cliente está en UTF-8 (Fase 4); lo arma el layout.
    return &portableStacks[SelectedFont(dc)].Shape(std::string_view(text, size_t(count)));
#else
    (void)dc; (void)text; (void)count;
    return nullptr;
#endif
}

BOOL CFont::MeasureText(HDC dc, LPCSTR text, int count, SIZE* size)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Measure);
#ifdef MU_SDL_FONTS
    if (!size || count < 0 || (!text && count)) return FALSE;
    *size = {};
    if (!count) return TRUE;
    size->cx = Shape(dc, text, count)->width;
    size->cy = portableFonts[SelectedFont(dc)].Metrics().height;
    return TRUE;
#else
    // DESVIACION (Fase 4): el texto está en UTF-8; GDI ANSI recibe 1252 y los
    // emojis van por DirectWrite en color.
    return Win32Emoji::Measure(dc, text, count, size);
#endif
}
BOOL CFont::MeasureText32(HDC dc, LPCSTR text, int count, SIZE* size)
{
#ifdef MU_SDL_FONTS
    return MeasureText(dc, text, count, size);
#else
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Measure);
    return Win32Emoji::Measure(dc, text, count, size);
#endif
}
BOOL CFont::TextMetrics(HDC dc, TEXTMETRICA* metrics)
{
#ifdef MU_SDL_FONTS
    if (!metrics) return FALSE;
    *metrics = {};
    const auto value = portableFonts[SelectedFont(dc)].Metrics();
    metrics->tmHeight = value.height;
    metrics->tmAscent = value.ascent;
    metrics->tmDescent = value.height - value.ascent;
    return TRUE;
#else
    return GetTextMetricsA(dc, metrics);
#endif
}
void CFont::SetMaskColor(DWORD color)
{
    m_MaskColor = color;
#ifdef _WIN32
    SetTextColor(m_hTextDC, color);
#endif
}
void CFont::BeginTextMask()
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Raster);
#ifdef MU_SDL_FONTS
    std::fill(m_Mask.begin(), m_Mask.end(), 0);
#endif
}
BOOL CFont::DrawTextMask(HDC dc, int x, int y, LPCSTR text, int count)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Raster);
#ifdef MU_SDL_FONTS
    if (!m_pTextBits || !text || count < 0) return FALSE;
    auto& font = portableFonts[SelectedFont(dc)];
    const int baseline = y + font.Metrics().ascent;
    const int stride = (m_SurfaceWidth * 3 + 3) & ~3;
    const TextEngine::ShapedText* shaped = count ? Shape(dc, text, count) : nullptr;
    for (size_t i = 0; shaped && i < shaped->glyphs.size(); ++i) {
        const auto& placed = shaped->glyphs[i];
        const auto& glyph = placed.font->GlyphIndex(placed.glyph);
        for (int row = 0; row < glyph.height; ++row) {
            const int dy = baseline - placed.y - glyph.top + row;
            if (dy < 0 || dy >= m_SurfaceHeight) continue;
            for (int col = 0; col < glyph.width; ++col) {
                const int dx = x + placed.x + glyph.left + col;
                if (dx < 0 || dx >= m_SurfaceWidth || !glyph.coverage[size_t(row) * glyph.width + col]) continue;
                auto* pixel = static_cast<unsigned char*>(m_pTextBits) + dy * stride + dx * 3;
                pixel[0] = (m_MaskColor >> 16) & 255;
                pixel[1] = (m_MaskColor >> 8) & 255;
                pixel[2] = m_MaskColor & 255;
            }
        }
    }
    return TRUE;
#else
    const std::string legacy = TextEngine::ToWindows1252(std::string_view(text ? text : "", text ? size_t(count) : 0));
    return TextOutA(dc, x, y, legacy.c_str(), (int)legacy.size());
#endif
}
BOOL CFont::BuildGlyphs(HDC dc, unsigned first, unsigned count, GlyphAtlas::Bitmap* out)
{
    RenderProfile::TextScope profileText(RenderProfile::TextWork::Raster);
#ifdef MU_SDL_FONTS
    (void)dc; (void)first; (void)count; (void)out;
    return FALSE;
#else
    // Mismos datos que wglUseFontBitmaps le pasa a glBitmap: caja negra,
    // origen del glifo y avance de celda; filas de arriba hacia abajo,
    // alineadas a 32 bits, que se invierten para la máscara.
    static const MAT2 identity = { {0, 1}, {0, 0}, {0, 0}, {0, 1} };
    std::vector<unsigned char> bits;
    for (unsigned i = 0; i < count; ++i) {
        GlyphAtlas::Bitmap& glyph = out[i];
        glyph = GlyphAtlas::Bitmap();
        GLYPHMETRICS gm = {};
        const DWORD size = GetGlyphOutlineA(dc, first + i, GGO_BITMAP, &gm, 0, nullptr, &identity);
        if (size == GDI_ERROR) {
            INT advance = 0;
            if (GetCharWidth32A(dc, first + i, first + i, &advance)) glyph.advanceX = float(advance);
            continue;
        }
        glyph.advanceX = float(gm.gmCellIncX);
        glyph.advanceY = float(gm.gmCellIncY);
        if (!size) continue;
        bits.assign(size, 0);
        if (GetGlyphOutlineA(dc, first + i, GGO_BITMAP, &gm, size, bits.data(), &identity) == GDI_ERROR) continue;
        const int width = int(gm.gmBlackBoxX), height = int(gm.gmBlackBoxY);
        const int stride = ((width + 31) / 32) * 4;
        if (width <= 0 || height <= 0 || size_t(stride) * height > bits.size()) continue;
        glyph.left = gm.gmptGlyphOrigin.x;
        glyph.bottom = gm.gmptGlyphOrigin.y - height;
        glyph.width = width;
        glyph.height = height;
        glyph.coverage.assign(size_t(width) * height, 0);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                if (bits[size_t(y) * stride + x / 8] & (0x80 >> (x % 8)))
                    glyph.coverage[size_t(height - 1 - y) * width + x] = 255;
    }
    return TRUE;
#endif
}
