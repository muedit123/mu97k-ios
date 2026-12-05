#pragma once
#include "platform/IIdentity.h"
#if defined(__ANDROID__) || defined(__APPLE__)
#include "platform/UserPath.h"
#include <random>
#endif
#include <cstdio>
#include <cstring>
namespace Platform {
class PosixIdentity final : public IIdentity {
    const char* primary;
    const char* alternate;
    static bool ReadFile(const char* path, char (&output)[36]) {
        FILE* file = std::fopen(path, "rb");
        if (!file) return false;
        char input[128];
        const auto count = std::fread(input, 1, sizeof(input), file);
        const bool failed = std::ferror(file) != 0;
        std::fclose(file);
        if (failed || count < 32 || count == sizeof(input)) return false;
        bool nonzero = false;
        for (unsigned i = 0; i < 32; ++i) {
            char c = input[i];
            if (c >= 'a' && c <= 'f') c -= 'a' - 'A';
            if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F'))) return false;
            nonzero |= c != '0'; input[i] = c;
        }
        if (!nonzero) return false;
        for (auto i = std::size_t(32); i < count; ++i)
            if (input[i] != '\n' && input[i] != '\r' && input[i] != ' ' && input[i] != '\t') return false;
        // Representación determinista de los 128 bits, sin identificador constante de respaldo.
        unsigned position = 0;
        for (unsigned i = 0; i < 32; ++i) {
            if (i && i % 8 == 0) output[position++] = '-';
            output[position++] = input[i];
        }
        output[position] = 0;
        return true;
    }
#if defined(__ANDROID__) || defined(__APPLE__)
    static bool ReadOrCreateMobileId(char (&output)[36]) {
        PrepareUserDir();
        char idPath[128];
        UserPath(idPath, "device.id");
        if (ReadFile(idPath, output)) return true;
        static constexpr char kHex[] = "0123456789ABCDEF";
        std::random_device rd;
        char raw[33]{};
        bool nonzero = false;
        for (int i = 0; i < 4; ++i) {
            uint32_t v = rd();
            if (v == 0 && i == 3 && !nonzero) v = 1;
            nonzero |= v != 0;
            for (int j = 0; j < 8; ++j)
                raw[i * 8 + j] = kHex[(v >> (28 - j * 4)) & 0xF];
        }
        if (FILE* out = std::fopen(idPath, "wb")) {
            std::fwrite(raw, 1, 32, out);
            std::fclose(out);
        }
        unsigned position = 0;
        for (unsigned i = 0; i < 32; ++i) {
            if (i && i % 8 == 0) output[position++] = '-';
            output[position++] = raw[i];
        }
        output[position] = 0;
        return true;
    }
#endif
public:
    explicit PosixIdentity(const char* first = "/etc/machine-id", const char* second = "/var/lib/dbus/machine-id")
        : primary(first), alternate(second) {}
    bool Read(char (&output)[36], const char*& error) override {
        output[0] = 0; error = nullptr;
#if defined(__ANDROID__) || defined(__APPLE__)
        if (ReadOrCreateMobileId(output)) return true;
        error = "No se pudo crear la identidad del dispositivo móvil";
        return false;
#else
        if (ReadFile(primary, output) || ReadFile(alternate, output)) return true;
        error = "No hay machine-id válido en /etc/machine-id ni /var/lib/dbus/machine-id";
        return false;
#endif
    }
};
}
