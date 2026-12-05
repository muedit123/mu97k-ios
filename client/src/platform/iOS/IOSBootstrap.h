#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Ensures game assets (Content/, Data/, System/, Config.ini) exist in the app's
// writable Documents/ directory on iOS. If missing, extracts bundled mu_assets.zip
// or displays a native UIKit downloader fetching mu_assets.zip from the LAN OTA server.
// Writes the chosen writable directory path into outDir (NUL-terminated) and returns 1 on success.
int IOSBootstrap_EnsureAssets(char* outDir, int outDirCapacity);

#ifdef __cplusplus
}
#endif
