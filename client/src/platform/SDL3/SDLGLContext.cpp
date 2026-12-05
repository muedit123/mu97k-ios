#include "platform/SDL3/SDLPlatform.h"
#include "platform/IGLContext.h"
#include "platform/GLFunctions.h"
#if defined(__ANDROID__) || defined(__APPLE__)
#include <SDL3/SDL_opengles2.h>
#else
#include <SDL3/SDL_opengl.h>
#endif
#if defined(__ANDROID__)
#include <arpa/inet.h>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <netinet/in.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#endif
namespace Platform {
namespace {
#if defined(__ANDROID__)
void SendAndroidDiagAsync(const char* vendor, const char* renderer, const char* version,
                          int rBits, int gBits, int bBits, int aBits, int dBits, int maxTex, unsigned err) {
    auto esc = [](const char* s) {
        std::string out;
        if (!s) return out;
        for (; *s; ++s) {
            unsigned char c = static_cast<unsigned char>(*s);
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')
                out.push_back(static_cast<char>(c));
            else
                out.push_back('_');
        }
        return out;
    };
    std::error_code ec;
    std::string cwd = std::filesystem::current_path(ec).string();
    bool hasLoginTex = std::filesystem::exists("Content/ui/login/0account_new.ozt", ec);
    bool hasLogoBmd = std::filesystem::exists("Content/ui/login/Logo01.bmd", ec);
    std::string q = "/diag?v=" + esc(vendor) + "&r=" + esc(renderer) + "&ver=" + esc(version)
        + "&rgba=" + std::to_string(rBits) + "_" + std::to_string(gBits) + "_" + std::to_string(bBits) + "_" + std::to_string(aBits)
        + "&depth=" + std::to_string(dBits) + "&maxtex=" + std::to_string(maxTex)
        + "&err=" + std::to_string(err)
        + "&tex=" + (hasLoginTex ? "1" : "0") + "&bmd=" + (hasLogoBmd ? "1" : "0")
        + "&cwd=" + esc(cwd.c_str());
    std::thread([q]() {
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return;
        struct timeval tv; tv.tv_sec = 2; tv.tv_usec = 0;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(8097);
        inet_pton(AF_INET, "192.168.1.222", &addr.sin_addr);
        if (connect(s, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0) {
            std::string req = "GET " + q + " HTTP/1.1\r\nHost: 192.168.1.222\r\nConnection: close\r\n\r\n";
            send(s, req.data(), req.size(), 0);
        }
        close(s);
    }).detach();
}
#endif
GLProc ResolveGL(const char* name) { return reinterpret_cast<GLProc>(SDL_GL_GetProcAddress(name)); }
class SDLGLContext final : public IGLContext {
    SDL_GLContext context = nullptr;
public:
    void* CurrentIdentity() const override { return SDL_GL_GetCurrentContext(); }
    bool Initialize() override {
        if (context) return SDL_GL_MakeCurrent(SDLWindow(),context);
        context = SDL_GL_CreateContext(SDLWindow());
        if (!context) return false;
        if (!SDL_GL_MakeCurrent(SDLWindow(), context)) { SDL_GL_DestroyContext(context); context = nullptr; return false; }
        // DESVIACION: validar perfil y cargar funciones antes del primer draw.
        if (!LoadGL33(ResolveGL)) {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,"%s",GL33Error());
            Release(); return false;
        }
        // El paso de 40 ms pertenece a CFrameLimiter, no al swap del monitor.
        SDL_GL_SetSwapInterval(0);
        const char* vendor = (const char*)glGetString(GL_VENDOR);
        const char* renderer = (const char*)glGetString(GL_RENDERER);
        const char* version = (const char*)glGetString(GL_VERSION);
        SDL_Log("OpenGL: %s | %s | %s", vendor ? vendor : "?", renderer ? renderer : "?", version ? version : "?");
#if defined(__ANDROID__)
        GLint rB=0, gB=0, bB=0, aB=0, dB=0, maxT=0;
        glGetIntegerv(GL_RED_BITS, &rB); glGetIntegerv(GL_GREEN_BITS, &gB);
        glGetIntegerv(GL_BLUE_BITS, &bB); glGetIntegerv(GL_ALPHA_BITS, &aB);
        glGetIntegerv(GL_DEPTH_BITS, &dB); glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxT);
        SendAndroidDiagAsync(vendor, renderer, version, rB, gB, bB, aB, dB, maxT, glGetError());
#endif
        return true;
    }
    void Release() override {
        if (context) { SDL_GL_DestroyContext(context); context = nullptr; ResetGL33(); }
    }
    void Present() override { if (context) SDL_GL_SwapWindow(SDLWindow()); }
    // DESVIACION: el mismo control de vsync que el backend WGL.
    bool SetSwapInterval(int interval) override {
        return context && (interval == 0 || interval == 1) && SDL_GL_SetSwapInterval(interval);
    }
};
}
IGLContext& GetGLContext() { static auto* instance = new SDLGLContext; return *instance; }
}
#if defined(__ANDROID__)
extern "C" void SendAndroidDiagQuery(const char* query) {
    if (!query || !*query) return;
    std::string q(query);
    std::thread([q]() {
        int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return;
        struct timeval tv; tv.tv_sec = 2; tv.tv_usec = 0;
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(8097);
        inet_pton(AF_INET, "192.168.1.222", &addr.sin_addr);
        if (connect(s, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) == 0) {
            std::string req = "GET " + q + " HTTP/1.1\r\nHost: 192.168.1.222\r\nConnection: close\r\n\r\n";
            send(s, req.data(), req.size(), 0);
        }
        close(s);
    }).detach();
}
#endif
