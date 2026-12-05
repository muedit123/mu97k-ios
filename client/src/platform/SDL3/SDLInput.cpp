#include "platform/SDL3/SDLPlatform.h"
#include "platform/IWindow.h"
#include <array>
#include <cmath>
namespace Platform {
void DeliverSDLInput(const InputEvent& event);
bool DispatchSDLTouchFilter(int phase, uint64_t fingerId, float nx, float ny);
namespace {
std::array<bool, 256> held{};
std::array<bool, 256> pressed{};
bool composing = false;
float wheelRemainder = 0;
bool primaryFingerActive = false;
SDL_FingerID primaryFingerId = 0;
bool secondaryFingerActive = false;
SDL_FingerID secondaryFingerId = 0;
#if defined(__ANDROID__) || defined(__APPLE__)
void SetKey(int key, bool down);
bool mobileCursorKnown = false;
int mobileLastCursorPx = 0;
int mobileLastCursorPy = 0;
bool mobileRightActive = false;
uint64_t mobileRightDownMs = 0;
bool mobileDeferredRightUp = false;
int mobileDeferredRightUpX = 0;
int mobileDeferredRightUpY = 0;

void RememberMobileCursor(int px, int py) {
    mobileCursorKnown = true;
    mobileLastCursorPx = px;
    mobileLastCursorPy = py;
}

void BeginMobileRightClick(int px, int py, bool hasCoords) {
    if (hasCoords) {
        RememberMobileCursor(px, py);
        DeliverSDLInput({InputEventType::MouseMove, px, py});
    } else if (!mobileCursorKnown) {
        int pw = 0, ph = 0;
        if (SDL_Window* win = SDLWindow()) SDL_GetWindowSizeInPixels(win, &pw, &ph);
        if (pw <= 0) pw = 640;
        if (ph <= 0) ph = 480;
        px = pw / 2;
        py = (ph * 46) / 100;
        RememberMobileCursor(px, py);
        DeliverSDLInput({InputEventType::MouseMove, px, py});
    } else {
        px = mobileLastCursorPx;
        py = mobileLastCursorPy;
    }
    mobileRightActive = true;
    mobileDeferredRightUp = false;
    mobileRightDownMs = SDL_GetTicks();
    SetKey(2, true);
    DeliverSDLInput({InputEventType::RightDown, px, py});
}

void EndMobileRightClick(int px, int py, bool hasCoords) {
    const int rx = hasCoords ? px : mobileLastCursorPx;
    const int ry = hasCoords ? py : mobileLastCursorPy;
    if (mobileRightActive && (SDL_GetTicks() - mobileRightDownMs) < 80) {
        mobileDeferredRightUp = true;
        mobileDeferredRightUpX = rx;
        mobileDeferredRightUpY = ry;
        return;
    }
    mobileRightActive = false;
    mobileDeferredRightUp = false;
    SetKey(2, false);
    DeliverSDLInput({InputEventType::RightUp, rx, ry});
}
#endif

void FingerToPixels(float nx, float ny, int& x, int& y) {
    int width = 0, height = 0;
    if (SDL_Window* win = SDLWindow()) SDL_GetWindowSizeInPixels(win, &width, &height);
    if (width <= 0) width = 640;
    if (height <= 0) height = 480;
    x = int(std::lround(nx * float(width)));
    y = int(std::lround(ny * float(height)));
}
int VirtualKey(SDL_Scancode key) {
    if (key >= SDL_SCANCODE_A && key <= SDL_SCANCODE_Z) return 'A' + key - SDL_SCANCODE_A;
    if (key >= SDL_SCANCODE_1 && key <= SDL_SCANCODE_9) return '1' + key - SDL_SCANCODE_1;
    if (key >= SDL_SCANCODE_F1 && key <= SDL_SCANCODE_F12) return 0x70 + key - SDL_SCANCODE_F1;
    if (key >= SDL_SCANCODE_KP_1 && key <= SDL_SCANCODE_KP_9) return 0x61 + key - SDL_SCANCODE_KP_1;
    switch (key) {
    case SDL_SCANCODE_0: return '0';
    case SDL_SCANCODE_BACKSPACE: return 8;
    case SDL_SCANCODE_TAB: return 9;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: return 13;
    case SDL_SCANCODE_ESCAPE: return 27;
    case SDL_SCANCODE_SPACE: return 32;
    case SDL_SCANCODE_LSHIFT: return 0xa0;
    case SDL_SCANCODE_RSHIFT: return 0xa1;
    case SDL_SCANCODE_LCTRL: return 0xa2;
    case SDL_SCANCODE_RCTRL: return 0xa3;
    case SDL_SCANCODE_LALT: return 0xa4;
    case SDL_SCANCODE_RALT: return 0xa5;
    case SDL_SCANCODE_CAPSLOCK: return 20;
    case SDL_SCANCODE_PAGEUP: return 33;
    case SDL_SCANCODE_PAGEDOWN: return 34;
    case SDL_SCANCODE_END: return 35;
    case SDL_SCANCODE_HOME: return 36;
    case SDL_SCANCODE_LEFT: return 37;
    case SDL_SCANCODE_UP: return 38;
    case SDL_SCANCODE_RIGHT: return 39;
    case SDL_SCANCODE_DOWN: return 40;
    case SDL_SCANCODE_PRINTSCREEN: return 44;
    case SDL_SCANCODE_INSERT: return 45;
    case SDL_SCANCODE_DELETE: return 46;
    case SDL_SCANCODE_KP_0: return 0x60;
    case SDL_SCANCODE_KP_MULTIPLY: return 0x6a;
    case SDL_SCANCODE_KP_PLUS: return 0x6b;
    case SDL_SCANCODE_KP_MINUS: return 0x6d;
    case SDL_SCANCODE_KP_PERIOD: return 0x6e;
    case SDL_SCANCODE_KP_DIVIDE: return 0x6f;
    default: return 0;
    }
}
void SetKey(int key, bool down) {
    if (!key) return;
    if (down && !held[key]) pressed[key] = true;
    held[key] = down;
}
void Composition(bool active) {
    if (composing == active) return;
    composing = active;
    DeliverSDLInput({active ? InputEventType::ImeStart : InputEventType::ImeEnd});
}
void ReleaseAllInputs() {
    held.fill(false);
    pressed.fill(false);
    primaryFingerActive = false;
    secondaryFingerActive = false;
#if defined(__ANDROID__) || defined(__APPLE__)
    mobileRightActive = false;
    mobileDeferredRightUp = false;
#endif
    Composition(false);
    DeliverSDLInput({InputEventType::LeftUp});
    DeliverSDLInput({InputEventType::RightUp});
    DeliverSDLInput({InputEventType::MiddleUp});
}
void Text(const char* utf8) {
    Composition(false);
    // El texto del cliente es UTF-8 (Fase 4): se entrega cada code point tal
    // cual y el campo de texto lo guarda en UTF-8. Lo inválido se descarta.
    const auto* p = reinterpret_cast<const unsigned char*>(utf8);
    while (*p) {
        uint32_t code = *p++;
        int rest = 0;
        if (code >= 0xf0) { code &= 7; rest = 3; }
        else if (code >= 0xe0) { code &= 15; rest = 2; }
        else if (code >= 0xc0) { code &= 31; rest = 1; }
        else if (code >= 0x80) continue;
        while (rest-- > 0) { if ((*p & 0xc0) != 0x80) return; code = (code << 6) | (*p++ & 63); }
        InputEvent event{InputEventType::Text}; event.character = code; DeliverSDLInput(event);
    }
}
void ProcessEvent(const SDL_Event* event) {
    InputEvent input{};
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
#if defined(__ANDROID__) || defined(__APPLE__)
        // Emuladores Android (p. ej. NoxPlayer con rightbutton_backkey_enabled=true)
        // y muchos mouses Android envían el clic derecho como KEYCODE_BACK (AC_BACK).
        if (event->key.scancode == SDL_SCANCODE_AC_BACK) {
            if (event->key.down) {
                if (!event->key.repeat) BeginMobileRightClick(0, 0, false);
            } else {
                EndMobileRightClick(0, 0, false);
            }
            return;
        }
#endif
        const int key = VirtualKey(event->key.scancode);
        SetKey(key, event->key.down);
        SetKey(16, held[0xa0] || held[0xa1]);
        SetKey(17, held[0xa2] || held[0xa3]);
        SetKey(18, held[0xa4] || held[0xa5]);
        if (event->key.down && (key == 8 || key == 9 || key == 13 || key == 27)) {
            input.type = InputEventType::Text; input.character = key; DeliverSDLInput(input);
        }
        // Ctrl+V: SDL no genera texto para la combinación; se entrega el mismo
        // carácter de control que arma TranslateMessage en Win32.
        if (event->key.down && key == 'V' && held[17] && !held[18]) {
            input.type = InputEventType::Text; input.character = 0x16; DeliverSDLInput(input);
            return;
        }
#if defined(__ANDROID__) || defined(__APPLE__)
        // Cuando el teclado virtual no está activo (p. ej. teclado físico en Nox
        // o teclado Bluetooth), SDL no emite SDL_EVENT_TEXT_INPUT: traducir las
        // teclas imprimibles directamente a InputEventType::Text.
        if (event->key.down && !held[17] && !held[18] &&
            (!SDLWindow() || !SDL_TextInputActive(SDLWindow()))) {
            const SDL_Keycode mapped = SDL_GetKeyFromScancode(event->key.scancode, event->key.mod, false);
            if (mapped >= 32 && mapped <= 126) {
                input.type = InputEventType::Text;
                input.character = static_cast<uint32_t>(mapped);
                DeliverSDLInput(input);
            }
        }
#endif
        return;
    }
    case SDL_EVENT_TEXT_INPUT: Text(event->text.text); return;
    case SDL_EVENT_TEXT_EDITING: Composition(event->edit.text && *event->edit.text); return;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        ReleaseAllInputs(); return;
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
        SetSDLSuspended(true);
        ReleaseAllInputs();
        return;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        SetSDLSuspended(false);
        return;
    case SDL_EVENT_TERMINATING:
        GetWindow().RequestCloseApplication();
        return;
    case SDL_EVENT_FINGER_DOWN: {
        if (DispatchSDLTouchFilter(0, static_cast<uint64_t>(event->tfinger.fingerID), event->tfinger.x, event->tfinger.y))
            return;
        int px = 0, py = 0;
        FingerToPixels(event->tfinger.x, event->tfinger.y, px, py);
        if (!primaryFingerActive) {
            primaryFingerActive = true;
            primaryFingerId = event->tfinger.fingerID;
#if defined(__ANDROID__) || defined(__APPLE__)
            RememberMobileCursor(px, py);
#endif
            DeliverSDLInput({InputEventType::MouseMove, px, py});
            SetKey(1, true);
            input.type = InputEventType::LeftDown;
            input.x = px; input.y = py;
            break;
        }
        if (!secondaryFingerActive && event->tfinger.fingerID != primaryFingerId) {
            secondaryFingerActive = true;
            secondaryFingerId = event->tfinger.fingerID;
            SetKey(2, true);
            input.type = InputEventType::RightDown;
            input.x = px; input.y = py;
            break;
        }
        return;
    }
    case SDL_EVENT_FINGER_MOTION: {
        if (DispatchSDLTouchFilter(1, static_cast<uint64_t>(event->tfinger.fingerID), event->tfinger.x, event->tfinger.y))
            return;
        if (!primaryFingerActive || event->tfinger.fingerID != primaryFingerId) return;
        int px = 0, py = 0;
        FingerToPixels(event->tfinger.x, event->tfinger.y, px, py);
#if defined(__ANDROID__) || defined(__APPLE__)
        RememberMobileCursor(px, py);
#endif
        input.type = InputEventType::MouseMove;
        input.x = px; input.y = py;
        break;
    }
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        if (DispatchSDLTouchFilter(2, static_cast<uint64_t>(event->tfinger.fingerID), event->tfinger.x, event->tfinger.y))
            return;
        int px = 0, py = 0;
        FingerToPixels(event->tfinger.x, event->tfinger.y, px, py);
        if (primaryFingerActive && event->tfinger.fingerID == primaryFingerId) {
            primaryFingerActive = false;
            DeliverSDLInput({InputEventType::MouseMove, px, py});
            SetKey(1, false);
            input.type = InputEventType::LeftUp;
            input.x = px; input.y = py;
            break;
        }
        if (secondaryFingerActive && event->tfinger.fingerID == secondaryFingerId) {
            secondaryFingerActive = false;
            SetKey(2, false);
            input.type = InputEventType::RightUp;
            input.x = px; input.y = py;
            break;
        }
        return;
    }
    case SDL_EVENT_MOUSE_MOTION: {
        if (event->motion.which == SDL_TOUCH_MOUSEID) return;
        float sx = 1.0f, sy = 1.0f;
        if (SDL_Window* win = SDLWindow()) {
            int lw = 0, lh = 0, pw = 0, ph = 0;
            SDL_GetWindowSize(win, &lw, &lh);
            SDL_GetWindowSizeInPixels(win, &pw, &ph);
            if (lw > 0 && lh > 0 && pw > 0 && ph > 0) { sx = float(pw) / float(lw); sy = float(ph) / float(lh); }
        }
        const int px = int(std::lround(event->motion.x * sx));
        const int py = int(std::lround(event->motion.y * sy));
        if (event->motion.state & SDL_BUTTON_LMASK) {
            int pw = 0, ph = 0;
            if (SDL_Window* win = SDLWindow()) SDL_GetWindowSizeInPixels(win, &pw, &ph);
            if (pw > 0 && ph > 0 && DispatchSDLTouchFilter(1, 0x4D4F555345ULL, float(px) / float(pw), float(py) / float(ph)))
                return;
        }
#if defined(__ANDROID__) || defined(__APPLE__)
        RememberMobileCursor(px, py);
#endif
        input.type = InputEventType::MouseMove;
        input.x = px;
        input.y = py;
        break;
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
        if (event->button.which == SDL_TOUCH_MOUSEID) return;
        const bool down = event->button.down;
        float sx = 1.0f, sy = 1.0f;
        if (SDL_Window* win = SDLWindow()) {
            int lw = 0, lh = 0, pw = 0, ph = 0;
            SDL_GetWindowSize(win, &lw, &lh);
            SDL_GetWindowSizeInPixels(win, &pw, &ph);
            if (lw > 0 && lh > 0 && pw > 0 && ph > 0) { sx = float(pw) / float(lw); sy = float(ph) / float(lh); }
        }
        const int px = int(std::lround(event->button.x * sx));
        const int py = int(std::lround(event->button.y * sy));
        // Permitir clic con mouse sobre los botones del MobileTouchHUD (p. ej. en emuladores).
        int pw = 0, ph = 0;
        if (SDL_Window* win = SDLWindow()) SDL_GetWindowSizeInPixels(win, &pw, &ph);
        if (event->button.button == SDL_BUTTON_LEFT && pw > 0 && ph > 0) {
            if (DispatchSDLTouchFilter(down ? 0 : 2, 0x4D4F555345ULL, float(px) / float(pw), float(py) / float(ph)))
                return;
        }
        DeliverSDLInput({InputEventType::MouseMove, px, py});
        input.x = px; input.y = py;
        switch (event->button.button) {
        case SDL_BUTTON_LEFT:
#if defined(__ANDROID__) || defined(__APPLE__)
            RememberMobileCursor(px, py);
#endif
            SetKey(1, down); input.type = down ? (event->button.clicks == 2 ? InputEventType::LeftDoubleClick : InputEventType::LeftDown) : InputEventType::LeftUp; break;
        case SDL_BUTTON_RIGHT:
#if defined(__ANDROID__) || defined(__APPLE__)
            if (down) BeginMobileRightClick(px, py, true);
            else EndMobileRightClick(px, py, true);
            return;
#else
            SetKey(2, down); input.type = down ? InputEventType::RightDown : InputEventType::RightUp; break;
#endif
        case SDL_BUTTON_MIDDLE: SetKey(4, down); input.type = down ? InputEventType::MiddleDown : InputEventType::MiddleUp; break;
        default: return;
        }
        break;
    }
    case SDL_EVENT_MOUSE_WHEEL:
        wheelRemainder += event->wheel.y * (event->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f);
        input.type = InputEventType::Wheel;
        input.wheel = int(wheelRemainder) * 120; wheelRemainder -= int(wheelRemainder);
        if (!input.wheel) return;
        break;
    case SDL_EVENT_QUIT: case SDL_EVENT_WINDOW_CLOSE_REQUESTED: GetWindow().RequestCloseApplication(); return;
    default: return;
    }
    DeliverSDLInput(input);
}

bool SDLCALL Watch(void*, SDL_Event* event) {
    if (!SDL_IsMainThread()) return true;
    ProcessEvent(event);
    return true;
}
class SDLInput final : public IInput {
public:
    bool HasImeModeIndicator() const override {
#ifdef _WIN32
        return true;
#else
        // DESVIACION aprobada: Linux no muestra un modo IMM que SDL no proporciona.
        return false;
#endif
    }
    int16_t KeyState(int key) override {
        if (key < 0 || key >= 256) return 0;
        const auto result = static_cast<int16_t>((held[key] ? 0x8000 : 0) | (pressed[key] ? 1 : 0));
        pressed[key] = false;
        return result;
    }
    void SetVirtualKey(int key, bool down) override {
        if (key <= 0 || key >= 256) return;
        SetKey(key, down);
    }
    void CaptureMouse(bool capture) override { SDL_CaptureMouse(capture); }
    ImeState ReadImeState(bool clearActive) override {
        ImeState result{composing ? 1u : 0u, 0};
        // SDL expresa composición, no los bits de modo de idioma de IMM32.
        if (clearActive && composing) { SDL_ClearComposition(SDLWindow()); Composition(false); }
        return result;
    }
    void PositionIme(int x, int y, int width, int height) override {
        SDL_Rect area{x, y, width > x ? width - x : 1, height > 0 ? height : 1};
        SDL_SetTextInputArea(SDLWindow(), &area, 0);
#if defined(__ANDROID__) || defined(__APPLE__)
        GetWindow().SetTextInputActive(true);
#endif
    }
    std::string ClipboardText() override {
        std::string result;
        if (char* text = SDL_GetClipboardText()) { result = text; SDL_free(text); }
        return result;
    }
};
}
IInput& GetInput() { static SDLInput input; return input; }
void InstallSDLInput() {
    held.fill(false); pressed.fill(false); composing = false; wheelRemainder = 0;
    primaryFingerActive = false; secondaryFingerActive = false;
#if defined(__ANDROID__) || defined(__APPLE__)
    mobileCursorKnown = false;
    mobileRightActive = false;
    mobileDeferredRightUp = false;
#endif
#if !defined(__ANDROID__) && !defined(__APPLE__)
    SDL_AddEventWatch(Watch, nullptr);
#endif
}
void RemoveSDLInput() {
#if !defined(__ANDROID__) && !defined(__APPLE__)
    SDL_RemoveEventWatch(Watch, nullptr);
#endif
}
void ServiceSDLEvents(bool pumpNative) {
#if defined(__ANDROID__) || defined(__APPLE__)
    // En Android/iOS los eventos de toque y mouse llegan desde el hilo UI del
    // sistema, distinto del hilo SDL_main: hay que despacharlos con SDL_PollEvent.
    (void)pumpNative;
    if (mobileDeferredRightUp && (SDL_GetTicks() - mobileRightDownMs) >= 80) {
        mobileDeferredRightUp = false;
        mobileRightActive = false;
        SetKey(2, false);
        DeliverSDLInput({InputEventType::RightUp, mobileDeferredRightUpX, mobileDeferredRightUpY});
    }
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        const bool isPress = (ev.type == SDL_EVENT_FINGER_DOWN ||
                              ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                              (ev.type == SDL_EVENT_KEY_DOWN && ev.key.scancode == SDL_SCANCODE_AC_BACK));
        ProcessEvent(&ev);
        // Asegurar que el juego procese al menos un cuadro con MouseLButtonPush=1
        // o MouseRButtonPush=1 antes de entregar el Up de un toque/clic rápido.
        if (isPress) break;
    }
#else
    if (pumpNative) SDL_PumpEvents();
    // El watch ya entregó los eventos sin diferirlos respecto del pump del host.
    SDL_FlushEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
#endif
}
}
