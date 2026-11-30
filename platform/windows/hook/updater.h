// In-app update check against the project's GitHub releases.
//
// The host asks for a check (or the automatic startup check runs), a worker
// thread talks to the GitHub API, and the result comes back as a message posted
// to the host window. Everything that can block - DNS, TLS, a slow network -
// stays off the hook thread, which every keystroke on the machine waits for.
//
// A release counts as an update when its tag is a plain higher version and it
// carries the installer asset. The download also runs on the worker; when it is
// done the host is free to launch the installer, whose own PrepareToInstall
// stops this process.
#pragma once

#include <windows.h>

#include <string>

namespace liyanasekara::updater {

// Messages posted to the host window. The pointer in lParam is owned by the
// receiver and must be deleted; it was allocated by the worker on the heap.
inline constexpr UINT kMsgChecked = WM_APP + 10;
inline constexpr UINT kMsgDownloaded = WM_APP + 11;

// kMsgChecked wParam.
enum class CheckStatus : WPARAM {
    UpToDate = 0,
    Available = 1,
    Failed = 2,
};

// kMsgDownloaded wParam.
enum class DownloadStatus : WPARAM {
    Ok = 0,
    Failed = 1,
};

// kMsgChecked lParam. `manual` marks a check the user asked for, so a failure
// is worth a balloon; the startup check fails silently instead.
struct CheckResult {
    bool manual;
    // Version without the leading v, and the installer download URL. Valid
    // only for Available, and only until the next check.
    std::wstring version;
    std::wstring url;
};

// kMsgDownloaded lParam. The installer is already on disk.
struct DownloadResult {
    // Full path of the downloaded installer. Empty on failure.
    std::wstring path;
    std::wstring version;
};

// Version of the running build, from the engine.
std::wstring CurrentVersion();

// True when `candidate` (optionally with a leading v) is a plain higher
// a.b.c than `current`. Anything unparseable is never newer.
bool IsNewer(const std::wstring& candidate, const std::wstring& current);

// Picks the version and the installer asset out of a GitHub release response.
// `asset_hint` marks the asset to take, for example "-setup.exe".
bool ParseLatest(const std::string& json, const char* asset_hint,
                 std::wstring* version, std::wstring* url);

// Starts a check on a worker thread. One at a time; returns false when one is
// already running.
bool StartCheck(HWND notify, bool manual);

// Starts downloading `url` (with `version` for bookkeeping) to the app's
// LocalAppData folder. One download at a time.
bool StartDownload(const std::wstring& url, const std::wstring& version, HWND notify);

}  // namespace liyanasekara::updater
