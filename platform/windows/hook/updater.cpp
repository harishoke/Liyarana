#include "updater.h"

#include <winhttp.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>

#include "../tsf/src/engine_ffi.h"

namespace liyanasekara::updater {
namespace {

// One endpoint, one asset shape: the project's own releases. The API call is
// unauthenticated, so it is rate limited per IP, which a startup check a day
// per machine will never reach.
constexpr wchar_t kLatestUrl[] =
    L"https://api.github.com/repos/harishoke/liyanasekara/releases/latest";
constexpr char kAssetHint[] = "-setup.exe";

// HTTPS GET over WinHTTP. WinHTTP follows the release download redirect to the
// CDN by itself, so one call covers both the API document and the installer.
bool HttpGet(const std::wstring& url, std::string* body) {
    constexpr wchar_t kHttps[] = L"https://";
    constexpr size_t kHttpsLen = 8;
    if (url.size() < kHttpsLen || url.compare(0, kHttpsLen, kHttps) != 0) {
        return false;
    }
    const size_t host_start = kHttpsLen;
    const size_t slash = url.find(L'/', host_start);
    if (slash == std::wstring::npos) {
        return false;
    }
    const std::wstring host = url.substr(host_start, slash - host_start);
    const std::wstring path = url.substr(slash);

    // The agent string is also what the GitHub API requires.
    std::wstring agent = L"LiyanaSekara/" + CurrentVersion();
    HINTERNET session =
        WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (session == nullptr) {
        return false;
    }
    // Connect and receive must not hang the machine's startup: the whole check
    // is best effort, a failed check is silence, not an error.
    WinHttpSetTimeouts(session, 8000, 8000, 15000, 30000);

    HINTERNET connect = WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (connect == nullptr) {
        WinHttpCloseHandle(session);
        return false;
    }
    HINTERNET request = WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr,
                                           WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                           WINHTTP_FLAG_SECURE);
    if (request == nullptr) {
        WinHttpCloseHandle(connect);
        WinHttpCloseHandle(session);
        return false;
    }

    bool ok = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                 WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
              WinHttpReceiveResponse(request, nullptr);
    if (ok) {
        DWORD status = 0;
        DWORD size = sizeof(status);
        ok = WinHttpQueryHeaders(request,
                                 WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                                 &status, &size, nullptr) &&
             status == 200;
    }
    while (ok) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) {
            ok = false;
            break;
        }
        if (available == 0) {
            break;
        }
        std::vector<char> chunk(available);
        DWORD read = 0;
        if (!WinHttpReadData(request, chunk.data(), available, &read)) {
            ok = false;
            break;
        }
        body->append(chunk.data(), read);
        if (read == 0) {
            break;
        }
    }

    WinHttpCloseHandle(request);
    WinHttpCloseHandle(connect);
    WinHttpCloseHandle(session);
    return ok;
}

// Reads the string value that follows the first `key` at or after `from` in a
// flat JSON document. The GitHub API response for one release has no nested
// surprises in the two fields read here, so escapes are only handled for the
// quote and backslash.
std::string JsonStringAfter(const std::string& json, const char* key, size_t from) {
    const size_t at = json.find(key, from);
    if (at == std::string::npos) {
        return {};
    }
    const size_t colon = json.find(':', at + std::strlen(key));
    if (colon == std::string::npos) {
        return {};
    }
    size_t i = json.find('"', colon);
    if (i == std::string::npos) {
        return {};
    }
    ++i;
    std::string value;
    while (i < json.size() && json[i] != '"') {
        if (json[i] == '\\' && i + 1 < json.size()) {
            ++i;
        }
        value.push_back(json[i]);
        ++i;
    }
    return value;
}

std::wstring ToWide(const std::string& narrow) {
    if (narrow.empty()) {
        return {};
    }
    const int units = MultiByteToWideChar(CP_UTF8, 0, narrow.data(),
                                          static_cast<int>(narrow.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(units), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, narrow.data(), static_cast<int>(narrow.size()),
                        wide.data(), units);
    return wide;
}

// One worker at a time; a second request is dropped rather than queued.
volatile LONG g_busy = 0;

struct CheckRequest {
    HWND notify;
    bool manual;
};

struct DownloadRequest {
    std::wstring url;
    std::wstring version;
    HWND notify;
};

void PostCheck(HWND notify, CheckStatus status, bool manual, const std::wstring& version,
               const std::wstring& url) {
    auto* result = new CheckResult{manual, version, url};
    if (!PostMessageW(notify, kMsgChecked, static_cast<WPARAM>(status),
                      reinterpret_cast<LPARAM>(result))) {
        delete result;
    }
}

DWORD WINAPI CheckThread(void* raw) {
    std::unique_ptr<CheckRequest> request(static_cast<CheckRequest*>(raw));
    std::string json;
    std::wstring version;
    std::wstring url;
    if (!HttpGet(kLatestUrl, &json) || !ParseLatest(json, kAssetHint, &version, &url)) {
        PostCheck(request->notify, CheckStatus::Failed, request->manual, {}, {});
    } else if (IsNewer(version, CurrentVersion())) {
        PostCheck(request->notify, CheckStatus::Available, request->manual, version, url);
    } else {
        PostCheck(request->notify, CheckStatus::UpToDate, request->manual, version, url);
    }
    InterlockedExchange(&g_busy, 0);
    return 0;
}

// The download lands beside the logs, in the app's own LocalAppData folder: the
// installer survives there until the next one replaces it, and the folder is
// one the app already owns.
std::wstring DownloadPath(const std::wstring& url) {
    wchar_t base[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH) == 0) {
        return {};
    }
    const size_t slash = url.find_last_of(L'/');
    if (slash == std::wstring::npos) {
        return {};
    }
    std::wstring name = url.substr(slash + 1);
    if (name.empty() || name.size() > 100) {
        return {};
    }
    std::wstring full = std::wstring(base) + L"\\LiyanaSekara\\update";
    CreateDirectoryW(full.c_str(), nullptr);
    return full + L"\\" + name;
}

DWORD WINAPI DownloadThread(void* raw) {
    std::unique_ptr<DownloadRequest> request(static_cast<DownloadRequest*>(raw));
    std::string installer;
    std::wstring path;
    // The installer is a few megabytes; holding it in memory keeps the code
    // without a second streaming path and lets the "MZ" check happen before
    // anything touches the disk.
    if (HttpGet(request->url, &installer) && installer.size() > 2 &&
        installer[0] == 'M' && installer[1] == 'Z') {
        path = DownloadPath(request->url);
        if (!path.empty()) {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                      CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE) {
                path.clear();
            } else {
                DWORD written = 0;
                if (!WriteFile(file, installer.data(),
                               static_cast<DWORD>(installer.size()), &written, nullptr) ||
                    written != installer.size()) {
                    path.clear();
                }
                CloseHandle(file);
            }
        }
    }
    auto* result = new DownloadResult{path, request->version};
    if (!PostMessageW(request->notify, kMsgDownloaded,
                      path.empty() ? static_cast<WPARAM>(DownloadStatus::Failed)
                                   : static_cast<WPARAM>(DownloadStatus::Ok),
                      reinterpret_cast<LPARAM>(result))) {
        delete result;
    }
    InterlockedExchange(&g_busy, 0);
    return 0;
}

}  // namespace

std::wstring CurrentVersion() {
    const char* narrow = sa_engine_version();
    if (narrow == nullptr) {
        return {};
    }
    return ToWide(narrow);
}

bool IsNewer(const std::wstring& candidate, const std::wstring& current) {
    struct Version {
        int parts[3];
    };
    auto parse = [](const std::wstring& text) -> Version {
        Version v{{0, 0, 0}};
        std::wstring digits;
        int part = 0;
        wchar_t previous = 0;
        for (const wchar_t ch : text) {
            if (ch == L'v' && previous == 0) {
                previous = ch;
                continue;
            }
            previous = ch;
            if (ch >= L'0' && ch <= L'9') {
                digits.push_back(ch);
            } else if ((ch == L'.' || ch == L'-' || ch == L'+') && !digits.empty()) {
                if (part < 3) {
                    v.parts[part] = std::wcstol(digits.c_str(), nullptr, 10);
                }
                ++part;
                digits.clear();
                if (ch != L'.') {
                    break;
                }
            } else if (!digits.empty()) {
                break;
            }
        }
        if (!digits.empty() && part < 3) {
            v.parts[part] = std::wcstol(digits.c_str(), nullptr, 10);
        }
        return v;
    };
    const Version a = parse(candidate);
    const Version b = parse(current);
    for (int i = 0; i < 3; ++i) {
        if (a.parts[i] != b.parts[i]) {
            return a.parts[i] > b.parts[i];
        }
    }
    return false;
}

bool ParseLatest(const std::string& json, const char* asset_hint, std::wstring* version,
                 std::wstring* url) {
    const std::string tag = JsonStringAfter(json, "\"tag_name\"", 0);
    if (tag.empty()) {
        return false;
    }
    // Walk the assets and take the first download URL that carries the hint.
    // The response holds several *_url fields; only the browser one points at
    // the file itself.
    size_t search = 0;
    while (true) {
        const size_t found = json.find("\"browser_download_url\"", search);
        if (found == std::string::npos) {
            return false;
        }
        const std::string candidate = JsonStringAfter(json, "\"browser_download_url\"", found);
        if (!candidate.empty() && candidate.find(asset_hint) != std::string::npos) {
            *url = ToWide(candidate);
            break;
        }
        search = found + 1;
    }
    *version = ToWide(tag);
    if (!version->empty() && (*version)[0] == L'v') {
        version->erase(0, 1);
    }
    return true;
}

bool StartCheck(HWND notify, bool manual) {
    if (notify == nullptr) {
        return false;
    }
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
        return false;
    }
    auto* request = new (std::nothrow) CheckRequest{notify, manual};
    if (request == nullptr) {
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    const HANDLE thread = CreateThread(nullptr, 0, CheckThread, request, 0, nullptr);
    if (thread == nullptr) {
        delete request;
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    CloseHandle(thread);
    return true;
}

bool StartDownload(const std::wstring& url, const std::wstring& version, HWND notify) {
    if (notify == nullptr || url.empty()) {
        return false;
    }
    if (InterlockedCompareExchange(&g_busy, 1, 0) != 0) {
        return false;
    }
    auto* request = new (std::nothrow)
        DownloadRequest{url, version, notify};
    if (request == nullptr) {
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    const HANDLE thread = CreateThread(nullptr, 0, DownloadThread, request, 0, nullptr);
    if (thread == nullptr) {
        delete request;
        InterlockedExchange(&g_busy, 0);
        return false;
    }
    CloseHandle(thread);
    return true;
}

}  // namespace liyanasekara::updater
