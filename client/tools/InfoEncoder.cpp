#include "app/config/MainInfoPack.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {

std::string Trim(std::string s)
{
    auto isWs = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!s.empty() && isWs(static_cast<unsigned char>(s.front()))) s.erase(s.begin());
    while (!s.empty() && isWs(static_cast<unsigned char>(s.back()))) s.pop_back();
    return s;
}

std::string StripInlineCommentAndQuotes(std::string v)
{
    v = Trim(v);
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') {
        return v.substr(1, v.size() - 2);
    }
    const std::size_t semi = v.find(';');
    const std::size_t hash = v.find('#');
    const std::size_t cut = (std::min)(semi, hash);
    if (cut != std::string::npos) {
        v = Trim(v.substr(0, cut));
    }
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"') {
        v = v.substr(1, v.size() - 2);
    }
    return v;
}

std::string ToLower(std::string s)
{
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

template <std::size_t N>
bool AssignString(char (&dst)[N], const std::string& val, const char* keyName, std::string& err)
{
    if (val.size() >= N) {
        err = std::string(keyName) + " is too long (max " + std::to_string(N - 1) + " chars)";
        return false;
    }
    std::memset(dst, 0, N);
    std::memcpy(dst, val.data(), val.size());
    return true;
}

bool ParsePort(const std::string& val, std::uint16_t& outPort, const char* keyName, std::string& err)
{
    if (val.empty()) {
        err = std::string(keyName) + " is empty";
        return false;
    }
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(val.c_str(), &end, 10);
    if (!end || *end != '\0' || parsed > 65535UL) {
        err = std::string("Invalid port for ") + keyName + ": " + val;
        return false;
    }
    outPort = static_cast<std::uint16_t>(parsed);
    return true;
}

bool ParseMainInfoIni(const std::filesystem::path& iniPath,
                      MainInfoPack::Payload& outPayload,
                      std::string& outFileFromIni,
                      std::string& err)
{
    std::ifstream in(iniPath);
    if (!in) {
        err = "Could not open INI file: " + iniPath.string();
        return false;
    }

    outPayload = MainInfoPack::MakeDefaults();
    outFileFromIni = "Data/MainInfo.dat";

    std::string section;
    std::string line;
    int lineNo = 0;

    while (std::getline(in, line)) {
        ++lineNo;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        // Strip UTF-8 BOM on line 1 if edited in Notepad.
        if (lineNo == 1 && line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF) {
            line.erase(0, 3);
        }

        const std::string trimmed = Trim(line);
        if (trimmed.empty() || trimmed[0] == ';' || trimmed[0] == '#') continue;

        if (trimmed.front() == '[' && trimmed.back() == ']') {
            section = ToLower(Trim(trimmed.substr(1, trimmed.size() - 2)));
            continue;
        }

        const std::size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            err = "Syntax error at line " + std::to_string(lineNo) + " (expected Key=Value)";
            return false;
        }

        const std::string key = ToLower(Trim(trimmed.substr(0, eq)));
        const std::string val = StripInlineCommentAndQuotes(trimmed.substr(eq + 1));

        bool ok = true;
        if (key == "customername") {
            ok = AssignString(outPayload.customerName, val, "CustomerName", err);
        } else if (key == "ipaddress" || key == "serverip" || key == "ip") {
            ok = AssignString(outPayload.connectServerIP, val, "IpAddress", err) &&
                 AssignString(outPayload.gameServerIP, val, "IpAddress", err);
        } else if (key == "connectserverip") {
            ok = AssignString(outPayload.connectServerIP, val, "ConnectServerIP", err);
        } else if (key == "connectserverport") {
            ok = ParsePort(val, outPayload.connectServerPort, "ConnectServerPort", err);
        } else if (key == "gameserverip") {
            ok = AssignString(outPayload.gameServerIP, val, "GameServerIP", err);
        } else if (key == "gameserverport") {
            ok = ParsePort(val, outPayload.gameServerPort, "GameServerPort", err);
        } else if (key == "ipaddressport" || key == "serverport" || key == "port") {
            ok = ParsePort(val, outPayload.connectServerPort, "IpAddressPort", err);
        } else if (key == "serverserial" || key == "clientserial") {
            ok = AssignString(outPayload.serverSerial, val, "ServerSerial", err);
        } else if (key == "clientversion") {
            ok = AssignString(outPayload.clientVersion, val, "ClientVersion", err);
        } else if (key == "serverpublickey") {
            ok = AssignString(outPayload.serverPublicKey, val, "ServerPublicKey", err);
        } else if (key == "servername") {
            ok = AssignString(outPayload.serverName, val, "ServerName", err);
        } else if (key == "windowtitle" || key == "windowname") {
            ok = AssignString(outPayload.windowTitle, val, "WindowTitle", err);
        } else if (section == "output" && (key == "file" || key == "outputfile")) {
            if (!val.empty()) outFileFromIni = val;
        }

        if (!ok) {
            err = "Line " + std::to_string(lineNo) + ": " + err;
            return false;
        }
    }

    return MainInfoPack::ValidatePayload(outPayload, &err);
}

std::filesystem::path ExecutableDir(const char* argv0)
{
#ifdef _WIN32
    char buf[MAX_PATH] = {};
    const DWORD len = GetModuleFileNameA(nullptr, buf, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        return std::filesystem::path(buf).parent_path();
    }
#endif
    if (argv0 && *argv0) {
        std::error_code ec;
        const auto p = std::filesystem::weakly_canonical(argv0, ec);
        if (!ec && p.has_parent_path()) return p.parent_path();
    }
    return std::filesystem::current_path();
}

void PrintUsage()
{
    std::cout << "Mu-Linux InfoEncoder (XChaCha20-Poly1305 MainInfo.dat generator)\n"
              << "Usage:\n"
              << "  InfoEncoder.exe                         Read MainInfo.ini next to EXE and write Output File\n"
              << "  InfoEncoder.exe <input.ini> [out.dat]   Encode specified INI to encrypted MainInfo.dat\n"
              << "  InfoEncoder.exe --verify <MainInfo.dat> Verify MAC and display encoded settings\n";
}

} // namespace

int main(int argc, char** argv)
{
    if (argc >= 2 && (std::strcmp(argv[1], "-h") == 0 || std::strcmp(argv[1], "--help") == 0)) {
        PrintUsage();
        return 0;
    }

    if (argc >= 3 && std::strcmp(argv[1], "--verify") == 0) {
        MainInfoPack::Payload payload = {};
        std::string err;
        if (!MainInfoPack::DecodeFile(argv[2], payload, &err)) {
            std::cerr << "[FAIL] " << err << "\n";
            return 1;
        }
        std::cout << "[OK] Authenticated MainInfo.dat: " << argv[2] << "\n"
                  << "  ConnectServer : " << payload.connectServerIP << ":" << payload.connectServerPort << "\n"
                  << "  GameServer    : " << payload.gameServerIP << ":" << payload.gameServerPort << "\n"
                  << "  CustomerName  : " << payload.customerName << "\n"
                  << "  ServerSerial  : " << payload.serverSerial << "\n"
                  << "  ClientVersion : " << payload.clientVersion << "\n"
                  << "  PublicKey     : " << (payload.serverPublicKey[0] ? payload.serverPublicKey : "(TOFU / empty)") << "\n"
                  << "  ServerName    : " << payload.serverName << "\n"
                  << "  WindowTitle   : " << payload.windowTitle << "\n";
        return 0;
    }

    const std::filesystem::path exeDir = ExecutableDir(argc > 0 ? argv[0] : nullptr);
    const std::filesystem::path iniPath = (argc >= 2)
        ? std::filesystem::path(argv[1])
        : (std::filesystem::exists("MainInfo.ini") ? std::filesystem::path("MainInfo.ini") : (exeDir / "MainInfo.ini"));

    MainInfoPack::Payload payload = {};
    std::string iniOutPath;
    std::string err;
    if (!ParseMainInfoIni(iniPath, payload, iniOutPath, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return 1;
    }

    std::filesystem::path outPath;
    if (argc >= 3) {
        outPath = std::filesystem::path(argv[2]);
    } else {
        const std::filesystem::path p(iniOutPath);
        outPath = p.is_absolute() ? p : (iniPath.has_parent_path() ? (iniPath.parent_path() / p) : p);
    }

    if (!MainInfoPack::EncodeFile(outPath.string().c_str(), payload, &err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return 1;
    }

    std::cout << "[OK] Generated encrypted MainInfo: " << outPath.string() << "\n"
              << "  Source INI    : " << iniPath.string() << "\n"
              << "  ConnectServer : " << payload.connectServerIP << ":" << payload.connectServerPort << "\n"
              << "  GameServer    : " << payload.gameServerIP << ":" << payload.gameServerPort << "\n"
              << "  Version/Serial: " << payload.clientVersion << " / " << payload.serverSerial << "\n"
              << "  PublicKey     : " << (payload.serverPublicKey[0] ? payload.serverPublicKey : "(empty - first-use pin)") << "\n";
    return 0;
}
