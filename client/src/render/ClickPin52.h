#pragma once

// ClickPin52.h — Authentic MU Online Season 5.2 3D ground move-click pointer effect
// (BITMAP_TARGET_POSITION_EFFECT1 = cursorpin01.OZJ, BITMAP_TARGET_POSITION_EFFECT2 = cursorpin02.OZJ).
// Uses embedded JPEG textures so PC, Android OTA, and iOS all display it with zero asset repackaging.

#include "platform/ITimer.h"
#include "render/BufferedDraw.h"
#include "render/ClickPin52Data.h"
#include "render/Gfx.h"
#include "render/Texture/ImageCodec.h"
#include <cmath>
#include <cstring>
#include <vector>

extern DWORD CachTexture;
extern int AlphaBlendType;
extern char AlphaTestEnable;
extern char TextureEnable;
extern float __cdecl RequestTerrainHeight(float xf, float yf);

namespace ClickPin52 {

struct State {
    bool active = false;
    float worldX = 0.0f;
    float worldY = 0.0f;
    DWORD startMs = 0;
    Gfx::Texture texPin1 = 0;
    Gfx::Texture texPin2 = 0;
    bool texTried = false;
};

inline State& Get() {
    static State s;
    return s;
}

inline Gfx::Texture DecodeEmbeddedJpeg(const std::uint8_t* data, std::size_t len) {
    if (!data || len == 0) return 0;
    std::vector<unsigned char> buf(len + 2, 0);
    std::memcpy(buf.data(), data, len);
    ImageCodec::Image img;
    if (!ImageCodec::DecodeBuffer(buf.data(), len, ImageCodec::Format::Jpeg, 512, img) ||
        !img.pixels || img.width <= 0 || img.height <= 0) {
        return 0;
    }
    Gfx::Texture tex = Gfx::CreateTexture();
    if (!tex) return 0;
    Gfx::BindTexture(tex);
    const int prevAlign = Gfx::UnpackAlignment();
    Gfx::SetUnpackAlignment(1);
    Gfx::TexParameter(Gfx::TexParam::MinFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::MagFilter, Gfx::TexValue::Linear);
    Gfx::TexParameter(Gfx::TexParam::WrapS, Gfx::TexValue::ClampToEdge);
    Gfx::TexParameter(Gfx::TexParam::WrapT, Gfx::TexValue::ClampToEdge);
    const Gfx::Format fmt = (img.channels == 4) ? Gfx::Format::RGBA : Gfx::Format::RGB;
    Gfx::TexImage2D(img.channels, img.width, img.height, fmt, img.pixels);
    Gfx::SetUnpackAlignment(prevAlign);
    return tex;
}

inline void EnsureTextures() {
    auto& s = Get();
    if (s.texTried) return;
    s.texTried = true;
    s.texPin1 = DecodeEmbeddedJpeg(ClickPin52Data::kCursorPin01Jpg, sizeof(ClickPin52Data::kCursorPin01Jpg));
    s.texPin2 = DecodeEmbeddedJpeg(ClickPin52Data::kCursorPin02Jpg, sizeof(ClickPin52Data::kCursorPin02Jpg));
    CachTexture = 0xFFFFFFFFu;
}

inline void Spawn(float worldX, float worldY) {
    auto& s = Get();
    s.worldX = worldX;
    s.worldY = worldY;
    s.startMs = Platform::GetTimer().Ticks();
    s.active = true;
}

inline void Clear() {
    Get().active = false;
}

inline void DrawTerrainQuad(Gfx::Texture tex, float cx, float cy, float halfSize, float angleRad,
                            float r, float g, float b, float a) {
    if (!tex || halfSize <= 1.0f || a <= 0.01f) return;
    const float cs = std::cos(angleRad);
    const float sn = std::sin(angleRad);
    const float lx[4] = { -halfSize,  halfSize,  halfSize, -halfSize };
    const float ly[4] = { -halfSize, -halfSize,  halfSize,  halfSize };
    const float u[4]  = { 0.0f, 1.0f, 1.0f, 0.0f };
    const float v[4]  = { 0.0f, 0.0f, 1.0f, 1.0f };

    Gfx::BindTexture(tex);
    BufferedDraw::Color4f(r, g, b, a);
    BufferedDraw::Begin(BufferedDraw::Primitive::Quads);
    for (int i = 0; i < 4; ++i) {
        const float wx = cx + lx[i] * cs - ly[i] * sn;
        const float wy = cy + lx[i] * sn + ly[i] * cs;
        const float wz = RequestTerrainHeight(wx, wy) + 10.0f;
        BufferedDraw::TexCoord2f(u[i], v[i]);
        BufferedDraw::Vertex3f(wx, wy, wz);
    }
    BufferedDraw::End();
}

inline void Render() {
    auto& s = Get();
    if (!s.active) return;

    constexpr DWORD kDurationMs = 1200; // Season 5.2: LifeTime = 30 ticks * 40ms
    const DWORD elapsed = Platform::GetTimer().Ticks() - s.startMs;
    if (elapsed >= kDurationMs) {
        s.active = false;
        return;
    }

    EnsureTextures();
    if (!s.texPin1 && !s.texPin2) return;

    const float ticks = float(elapsed) / 40.0f; // 0..30 ticks (25Hz equivalent)
    float masterFade = 1.0f;
    if (ticks > 20.0f) {
        masterFade = (30.0f - ticks) / 10.0f;
        if (masterFade < 0.0f) masterFade = 0.0f;
    }

    // Warm Season 5.2 golden-orange light (1.0, 0.7, 0.3)
    const float baseR = 1.0f * masterFade;
    const float baseG = 0.72f * masterFade;
    const float baseB = 0.32f * masterFade;

    // Setup additive terrain decal state (matches EnableAlphaBlend)
    Gfx::Enable(Gfx::Cap::Texture2D);
    Gfx::Enable(Gfx::Cap::Blend);
    Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::One);
    Gfx::Disable(Gfx::Cap::CullFace);
    Gfx::Disable(Gfx::Cap::AlphaTest);
    Gfx::Enable(Gfx::Cap::DepthTest);
    Gfx::DepthMask(false);

    // 1) BITMAP_TARGET_POSITION_EFFECT2 (cursorpin02.OZJ): pulsing scale 1.8 <-> 0.8
    if (s.texPin2) {
        const float cycle = std::fmod(ticks * 0.15f, 2.0f);
        const float scale2 = (cycle <= 1.0f) ? (1.8f - cycle) : (0.8f + (cycle - 1.0f));
        const float rot2 = float(elapsed) * 0.0018f;
        DrawTerrainQuad(s.texPin2, s.worldX, s.worldY, scale2 * 44.0f, rot2, baseR, baseG, baseB, masterFade);
    }

    // 2) BITMAP_TARGET_POSITION_EFFECT1 (cursorpin01.OZJ): shrinking ring 1.2 -> 0.25 (spawns twice at t=0 and t=600ms)
    if (s.texPin1) {
        const float subTicks = std::fmod(ticks, 15.0f);
        const float scale1 = 1.25f - subTicks * 0.065f;
        if (scale1 > 0.20f) {
            const float ringFade = masterFade * (subTicks > 10.0f ? (15.0f - subTicks) / 5.0f : 1.0f);
            const float rot1 = -float(elapsed) * 0.0024f;
            DrawTerrainQuad(s.texPin1, s.worldX, s.worldY, scale1 * 56.0f, rot1,
                            1.0f * ringFade, 0.76f * ringFade, 0.36f * ringFade, ringFade);
        }
    }

    // Restore GL state & legacy caches cleanly
    Gfx::DepthMask(true);
    Gfx::BlendFunc(Gfx::Factor::SrcAlpha, Gfx::Factor::OneMinusSrcAlpha);
    BufferedDraw::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    Gfx::Color4f(1.0f, 1.0f, 1.0f, 1.0f);
    TextureEnable = 1;
    AlphaBlendType = 0;
    AlphaTestEnable = 0;
    CachTexture = 0xFFFFFFFFu;
}

} // namespace ClickPin52
