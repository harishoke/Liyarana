// Global keyboard hook that turns Singlish keystrokes into Sinhala Unicode.
//
// The TSF text service stays registered and does appear in the language list, but
// on this machine TSF never hands it a key event: the service is activated and
// focused, and ITfKeystrokeMgr::TestKeyDown reaches it when the service asks
// itself, while the applications' own calls route to the keyboard layout instead.
// That is documented in PLAN.md. Until the service receives keys, the input path
// runs here instead.
//
// Design: a low-level hook only *decides*. It swallows the keys the engine claims
// and queues the text to render; the actual typing happens on this process's
// message loop, because SendInput called from inside a hook callback is dropped
// while the hook is still on the stack. The composition is kept on screen by
// retyping it: delete what was written, type the new text. Injected events carry a
// marker so this process's own output never re-enters the engine.
//
// The rewrite is only exact while the caret has not moved. A click can place the
// caret anywhere - inside another word above all - and no keystroke announces
// that, so a mouse hook drops the open composition on every button press before
// the application moves the caret: the pending deletes can then never land in
// text that is not ours, which is what used to eat the letters of a word the
// user clicked into.
//
// A composition belongs to the window it was typed into. When the focus moves the
// pending word is dropped, because the characters it describes are in the window
// the user left and replacing them would edit the one they moved to.
//
// Switching between Sinhala and plain English follows the Windows keyboard, the
// way the language bar works: selecting the Sinhala language with Win+Space turns
// LiyanaSekara on, selecting English turns it off. The host watches the foreground
// thread's input language for that.
//
// Manual overrides, for a single word without leaving the language:
//   Ctrl+Alt+L            toggle
//   Shift, Shift          toggle (a double tap, nothing typed in between)
//   tray icon             click for the state, right click for the menu

#include <windows.h>
#include <shellapi.h>

#include <mmsystem.h>

#include <cstdarg>
#include <cstdio>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "composition.h"
#include "../tsf/src/engine_ffi.h"
#include "config.h"
#include "host.h"
#include "updater.h"

namespace {

constexpr UINT kRenderMessage = WM_APP + 1;
constexpr UINT kTrayMessage = WM_APP + 2;
constexpr UINT kTrayId = 1;
constexpr UINT kMenuSinhala = 1;
constexpr UINT kMenuEnglish = 2;
constexpr UINT kMenuExit = 3;
constexpr UINT kMenuSettings = 4;
constexpr UINT kMenuModePhonetic = 5;
constexpr UINT kMenuModeLegacy = 6;

// Two Shift taps closer than this switch the input language.
constexpr ULONGLONG kDoubleTapMs = 400;

// How often the foreground input language is checked. Short enough to feel
// immediate after Win+Space, long enough to stay invisible.
constexpr UINT kLanguagePollMs = 200;
constexpr UINT_PTR kLanguageTimer = 1;

// The startup update check waits until after login has settled; the hook does
// not need it, and it keeps the first seconds of a session quiet.
constexpr UINT kUpdateCheckDelayMs = 7000;
constexpr UINT_PTR kUpdateTimer = 2;

constexpr LANGID kSinhalaLang = 0x045B;

// Marks the events this process types, so its own output never re-enters the
// engine while other applications' injected keys still can.
constexpr ULONG_PTR kOwnEvent = 0x4C495941;  // "LIYA"

// Same directory the text service logs to, so both halves of the input path end
// up in one place.
void Log(const wchar_t* format, ...) {
    wchar_t path[MAX_PATH] = {};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", path, MAX_PATH) == 0) {
        return;
    }
    std::wstring full = std::wstring(path) + L"\\LiyanaSekara";
    CreateDirectoryW(full.c_str(), nullptr);
    full += L"\\hook.log";

    wchar_t message[1024] = {};
    va_list args;
    va_start(args, format);
    _vsnwprintf_s(message, _TRUNCATE, format, args);
    va_end(args);

    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t line[1280] = {};
    _snwprintf_s(line, _TRUNCATE, L"%02u:%02u:%02u.%03u %s\n", now.wHour, now.wMinute,
                 now.wSecond, now.wMilliseconds, message);

    HANDLE file = CreateFileW(full.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                              OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, line, -1, nullptr, 0, nullptr, nullptr);
    if (bytes > 1) {
        std::vector<char> utf8(static_cast<size_t>(bytes));
        WideCharToMultiByte(CP_UTF8, 0, line, -1, utf8.data(), bytes, nullptr, nullptr);
        DWORD written = 0;
        WriteFile(file, utf8.data(), static_cast<DWORD>(bytes - 1), &written, nullptr);
    }
    CloseHandle(file);
}

// One screen update: delete this many characters, then type this text. The stamp
// is when the key that caused it arrived, so a slow round trip is visible.
struct RenderJob {
    size_t deletes;
    std::wstring text;
    ULONGLONG start;
};

LARGE_INTEGER g_clock_frequency = {};
ULONGLONG g_key_arrived = 0;

double Milliseconds(ULONGLONG ticks) {
    if (g_clock_frequency.QuadPart == 0) {
        return 0.0;
    }
    return static_cast<double>(ticks) * 1000.0 / static_cast<double>(g_clock_frequency.QuadPart);
}

liyanasekara::Engine* g_engine = nullptr;
liyanasekara::Composition* g_composition = nullptr;
HHOOK g_hook = nullptr;
HHOOK g_mouse_hook = nullptr;
HWND g_pump = nullptr;
std::deque<RenderJob> g_jobs;
bool g_enabled = true;

// Set for automated tests, which have to inject the keystrokes they exercise.
bool g_allow_injected = false;

// Per-keystroke logging is off by default: the log would otherwise hold what the
// user typed, which is exactly the content this tool exists to keep local.
bool g_verbose = false;

// Between the first and the second Shift tap nothing else may be typed, or the
// switch would fire while somebody is simply typing capitals.
bool g_shift_tap_pending = false;
ULONGLONG g_last_shift_up = 0;

// What the open composition reads as in the document right now lives in the
// Composition object; the host only owns the queue of edits still to inject.

// The window the open composition was typed into. Its characters are in that
// window's text, so once the focus moves they are no longer ours to rewrite.
HWND g_compose_window = nullptr;

// Last language seen on the foreground thread, so a change is acted on once and
// a manual override is not undone on every poll.
LANGID g_language = 0;
bool g_have_language = false;

// A Win+Space gesture ends the moment the language switches, but the
// application's thread still answers GetKeyboardLayout with the old language
// until it has processed the switch - on a busy application that is later than
// the first key. With exactly two layouts, one of them Sinhala, the gesture is
// a toggle the hook can predict; while the prediction settles the stale reads
// are ignored.
ULONGLONG g_language_settles_at = 0;
LANGID g_layout_pair[2] = {};

bool LanguagePairKnown() {
    HKL layouts[8] = {};
    const int count = GetKeyboardLayoutList(8, layouts);
    if (count != 2 || (LOWORD(layouts[0]) != kSinhalaLang &&
                       LOWORD(layouts[1]) != kSinhalaLang)) {
        return false;
    }
    g_layout_pair[0] = LOWORD(layouts[0]);
    g_layout_pair[1] = LOWORD(layouts[1]);
    return true;
}

// The update the last check found, if any. Written on the message loop only.
bool g_update_available = false;
bool g_update_busy = false;
std::wstring g_update_version;
std::wstring g_update_url;

// The user's settings, read at startup and replaced whole by the settings
// window. The hook consults the one copy on every keystroke.
liyanasekara::config::Config g_config;

// The settings window is a separate process. It writes the same registry keys
// and then announces the change with this broadcast message, which the pump
// turns into a fresh read of the config - no shared state, no restart.
UINT g_reload_config = 0;

// A second start of this executable is the user double-clicking the app's own
// icon while the host is already running. There is nothing for a second host to
// do - one owns the hooks - so it asks the running one, by this message, to open
// the window the icon is for. Appearing to do nothing is what made the app look
// broken.
UINT g_open_settings = 0;

const wchar_t* TrayTip() {
    return g_enabled ? L"LiyanaSekara: Sinhala (Win+Space for English)"
                     : L"LiyanaSekara: English (Win+Space for Sinhala)";
}

void RefreshTray() {
    if (g_pump == nullptr) {
        return;
    }
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = g_pump;
    icon.uID = kTrayId;
    icon.uFlags = NIF_TIP;
    wcscpy_s(icon.szTip, TrayTip());
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

// A balloon is the only window this host shows, and it goes through the tray
// icon: no focus to steal, no taskbar entry, and focus assist is respected.
void ShowBalloon(const wchar_t* title, const wchar_t* text) {
    if (g_pump == nullptr) {
        return;
    }
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = g_pump;
    icon.uID = kTrayId;
    icon.uFlags = NIF_INFO;
    icon.dwInfoFlags = NIIF_INFO | NIIF_RESPECT_QUIET_TIME;
    icon.uTimeout = 10000;
    wcscpy_s(icon.szInfoTitle, title);
    wcscpy_s(icon.szInfo, text);
    Shell_NotifyIconW(NIM_MODIFY, &icon);
}

// The language of the foreground thread; defined below, used in Render to
// decide whether the Sinhala layout's own keys can type the joiners.
LANGID ForegroundLanguage();

// The Sinhala layout types the zero-width joiner itself: the rakaransaya and
// yansaya sequences and a lone ZWJ are real keys on it. Some applications
// mangle a KEYEVENTF_UNICODE packet for those code points - the joiner
// surfaces as a literal 'z' in the middle of a word - while the same
// applications handle real keystrokes, which is what a typist on that layout
// produces, without trouble. When the foreground layout is Sinhala the joiners
// therefore go out as the layout's own keys, probed at runtime so a layout
// variant that moves them still works.
struct JoinerKey {
    bool found = false;
    WORD vk = 0;
    bool shift = false;
};

JoinerKey g_rakaransaya_key;
JoinerKey g_yansaya_key;
JoinerKey g_zwj_key;
bool g_joiners_probed = false;

bool MatchesSequence(const wchar_t* typed, int count, const wchar_t* want) {
    for (int i = 0; i < count; ++i) {
        if (typed[i] != want[i]) {
            return false;
        }
    }
    return want[count] == 0;
}

void ProbeJoinerKeys() {
    g_joiners_probed = true;
    const HKL sinhala = LoadKeyboardLayoutW(L"0000045B", 0);
    if (sinhala == nullptr) {
        return;
    }
    static const wchar_t kRakaransaya[] = {0x0DCA, 0x200D, 0x0DBB, 0};
    static const wchar_t kYansaya[] = {0x0DCA, 0x200D, 0x0DBA, 0};
    static const wchar_t kZwj[] = {0x200D, 0};
    BYTE state[256] = {};
    wchar_t typed[8] = {};
    for (DWORD vk = 0x08; vk < 0x100; ++vk) {
        for (int shift = 0; shift < 2; ++shift) {
            ZeroMemory(state, sizeof(state));
            if (shift != 0) {
                state[VK_SHIFT] = 0x80;
            }
            const UINT scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, sinhala);
            const int count = ToUnicodeEx(vk, scan, state, typed, 8, 1, sinhala);
            if (count <= 0) {
                continue;
            }
            typed[count] = 0;
            JoinerKey* hit = nullptr;
            if (MatchesSequence(typed, count, kRakaransaya) && !g_rakaransaya_key.found) {
                hit = &g_rakaransaya_key;
            } else if (MatchesSequence(typed, count, kYansaya) && !g_yansaya_key.found) {
                hit = &g_yansaya_key;
            } else if (MatchesSequence(typed, count, kZwj) && !g_zwj_key.found) {
                hit = &g_zwj_key;
            }
            if (hit != nullptr) {
                hit->found = true;
                hit->vk = static_cast<WORD>(vk);
                hit->shift = shift != 0;
            }
        }
    }
}

// Deletes and the text that replaces them go out together, so the application
// sees one batch instead of a burst of separate calls.
void Render(size_t deletes, const std::wstring& text) {
    if (deletes == 0 && text.empty()) {
        return;
    }
    if (!g_joiners_probed) {
        ProbeJoinerKeys();
    }
    std::vector<INPUT> events;
    events.reserve(deletes * 2 + text.size() * 2 + 8);
    for (size_t i = 0; i < deletes; ++i) {
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = VK_BACK;
        down.ki.dwExtraInfo = kOwnEvent;
        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        up.ki.dwExtraInfo = kOwnEvent;
        events.push_back(down);
        events.push_back(up);
    }
    // Real layout keys only help when the foreground really is on the Sinhala
    // layout; a manual override types through an English layout, where those
    // keys are letters.
    const bool sinhala_layout = g_enabled && ForegroundLanguage() == kSinhalaLang;
    auto push_unicode = [&events](wchar_t unit) {
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wScan = unit;
        down.ki.dwFlags = KEYEVENTF_UNICODE;
        down.ki.dwExtraInfo = kOwnEvent;
        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
        up.ki.dwExtraInfo = kOwnEvent;
        events.push_back(down);
        events.push_back(up);
    };
    auto push_layout_key = [&events](const JoinerKey& key) {
        if (key.shift) {
            INPUT shift_down{};
            shift_down.type = INPUT_KEYBOARD;
            shift_down.ki.wVk = VK_SHIFT;
            shift_down.ki.dwExtraInfo = kOwnEvent;
            events.push_back(shift_down);
        }
        INPUT down{};
        down.type = INPUT_KEYBOARD;
        down.ki.wVk = key.vk;
        down.ki.dwExtraInfo = kOwnEvent;
        INPUT up = down;
        up.ki.dwFlags = KEYEVENTF_KEYUP;
        up.ki.dwExtraInfo = kOwnEvent;
        events.push_back(down);
        events.push_back(up);
        if (key.shift) {
            INPUT shift_up{};
            shift_up.type = INPUT_KEYBOARD;
            shift_up.ki.wVk = VK_SHIFT;
            shift_up.ki.dwFlags = KEYEVENTF_KEYUP;
            shift_up.ki.dwExtraInfo = kOwnEvent;
            events.push_back(shift_up);
        }
    };
    auto at = [&text](size_t i, size_t n) {
        return i + n <= text.size() ? text.substr(i, n) : std::wstring();
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const wchar_t a = text[i];
        const wchar_t b = i + 1 < text.size() ? text[i + 1] : 0;
        const wchar_t c = i + 2 < text.size() ? text[i + 2] : 0;
        if (sinhala_layout && a == 0x0DCA && b == 0x200D && c == 0x0DBB &&
            g_rakaransaya_key.found) {
            push_layout_key(g_rakaransaya_key);
            i += 2;
            continue;
        }
        if (sinhala_layout && a == 0x0DCA && b == 0x200D && c == 0x0DBA &&
            g_yansaya_key.found) {
            push_layout_key(g_yansaya_key);
            i += 2;
            continue;
        }
        if (sinhala_layout && a == 0x200D && g_zwj_key.found) {
            push_layout_key(g_zwj_key);
            continue;
        }
        push_unicode(a);
    }
    const UINT sent = SendInput(static_cast<UINT>(events.size()), events.data(), sizeof(INPUT));
    if (sent != events.size()) {
        Log(L"render: SendInput %u of %zu, error=%lu", sent, events.size(), GetLastError());
    }
}

// Runs on the message loop, never inside the hook callback.
void DrainJobs() {
    while (!g_jobs.empty()) {
        const RenderJob job = g_jobs.front();
        g_jobs.pop_front();
        if (g_verbose) {
            std::wstring codes;
            for (wchar_t unit : job.text) {
                codes += std::to_wstring(static_cast<unsigned>(unit));
                codes.push_back(L' ');
            }
            Log(L"render deletes=%zu units=%zu cps=%s", job.deletes, job.text.size(),
                codes.c_str());
        }
        LARGE_INTEGER before{};
        QueryPerformanceCounter(&before);
        Render(job.deletes, job.text);
        LARGE_INTEGER after{};
        QueryPerformanceCounter(&after);
        if (g_verbose) {
            Log(L"timing queue=%.2fms send=%.2fms total=%.2fms",
                Milliseconds(static_cast<ULONGLONG>(before.QuadPart) - job.start),
                Milliseconds(static_cast<ULONGLONG>(after.QuadPart - before.QuadPart)),
                Milliseconds(static_cast<ULONGLONG>(after.QuadPart) - job.start));
        }
    }
}

void PostRender() {
    if (g_pump != nullptr) {
        PostMessageW(g_pump, kRenderMessage, 0, 0);
    }
}

void QueueRender(size_t deletes, const std::wstring& text) {
    if (deletes == 0 && text.empty()) {
        return;
    }
    g_jobs.push_back(RenderJob{deletes, text, g_key_arrived});
    PostRender();
}

// Popup menus follow the dark theme only when the process tells uxtheme it
// prefers it, before the menu is created. Ordinal 135 is SetPreferredAppMode
// on 1903+ - 1 allows the system's dark mode, 2 forces it against a light
// system - and AllowDarkModeForApp on 1809, where any nonzero value means
// allow.
void SetMenusDark(int mode) {
    HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (uxtheme == nullptr) {
        return;
    }
    using Fn = void(WINAPI*)(int);
    const Fn prefer = reinterpret_cast<Fn>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    if (prefer != nullptr) {
        prefer(mode);
    }
}

bool Down(int vk);

// The Sinhala typewriter layout, loaded once: the legacy mode asks it what
// every physical key means instead of carrying its own copy of the table.
HKL g_legacy_layout = nullptr;

HKL LegacyLayout() {
    if (g_legacy_layout == nullptr) {
        g_legacy_layout = LoadKeyboardLayoutW(L"0000045B", 0);
    }
    return g_legacy_layout;
}

// One keystroke in the legacy mode: the cluster the Sinhala layout gives for
// this key, injected as Unicode. There is no composition to re-render - each
// key is its own cluster, and backspace belongs to the application. The
// joiner sequences the layout produces are real keys on it, and Render
// already prefers those keys over Unicode packets while the foreground is on
// the Sinhala layout, so the same mitigation covers this path. Anything the
// layout does not turn into Sinhala stays with the application.
bool LegacyKey(DWORD vk, bool shift) {
    const HKL sinhala = LegacyLayout();
    if (sinhala == nullptr) {
        return false;
    }
    BYTE state[256] = {};
    if (shift) {
        state[VK_SHIFT] = 0x80;
    }
    if (Down(VK_CAPITAL)) {
        state[VK_CAPITAL] = 1;
    }
    wchar_t typed[8] = {};
    const UINT scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, sinhala);
    const int count = ToUnicodeEx(vk, scan, state, typed, 8, 0, sinhala);
    if (count <= 0) {
        return false;
    }
    bool sinhala_unit = false;
    for (int i = 0; i < count; ++i) {
        if (typed[i] >= 0x0D80 && typed[i] <= 0x0DFF) {
            sinhala_unit = true;
        }
    }
    if (!sinhala_unit) {
        return false;
    }
    QueueRender(0, std::wstring(typed, typed + count));
    return true;
}

// Queues a composition step for rendering. Compose replaces what is on screen,
// Commit replaces it and closes the word, app_key is never queued at all.
void QueueStep(const liyanasekara::EditStep& step) {
    if (step.app_key) {
        return;
    }
    QueueRender(step.deletes, step.text);
}

// Drops a composition without touching the screen, for a caret that moved or a
// focus that left. Retyping it would be wrong: the characters it describes are
// no longer at the caret, and the backspaces that would replace them delete
// text in whatever word now has the cursor.
void DropComposition(const wchar_t* reason, bool cancel_shift_tap) {
    if (g_engine == nullptr) {
        return;
    }
    if (!g_composition->Open() && g_jobs.empty()) {
        return;
    }
    g_composition->Drop();
    // Edits still queued describe the old caret; after the caret moves they
    // would delete somewhere else, so they never go out.
    g_jobs.clear();
    if (cancel_shift_tap) {
        g_shift_tap_pending = false;
    }
    if (g_verbose) {
        Log(L"dropped composition: %s", reason);
    }
}

// The window that has the keyboard. Asking for the focused *control* would catch a
// switch between two documents inside one application as well, but that lookup is
// a cross process query on every keystroke, and it is the one thing in this
// callback that can wait on the other application.
HWND FocusedWindow() { return GetForegroundWindow(); }

// Drops a composition left behind by a focus change.
void DropStaleComposition() {
    const HWND focus = FocusedWindow();
    if (focus == g_compose_window) {
        return;
    }
    g_compose_window = focus;
    DropComposition(L"focus moved", false);
}

void FlushComposition() {
    DropStaleComposition();
    if (g_engine == nullptr || !g_composition->Open()) {
        return;
    }
    QueueStep(g_composition->Flush());
}

// The engine's conversion is fixed when it is created, and the composition
// state wraps that engine, so switching modes swaps both. The word in progress
// is committed first: it was typed in the old mode and belongs on screen in it.
void SetEngineMode(int mode) {
    const std::uint32_t wanted =
        mode == liyanasekara::config::kModeLegacy ? SA_MODE_LEGACY_OUTPUT : SA_MODE_PHONETIC;
    if (g_engine != nullptr && g_engine->mode() == wanted) {
        return;
    }
    FlushComposition();
    auto* engine = new (std::nothrow) liyanasekara::Engine(wanted);
    if (engine == nullptr || !engine->valid()) {
        Log(L"engine recreation failed mode=%u", wanted);
        delete engine;
        return;
    }
    auto* composition = new (std::nothrow) liyanasekara::Composition(*engine);
    if (composition == nullptr) {
        Log(L"composition recreation failed mode=%u", wanted);
        delete engine;
        return;
    }
    delete g_composition;
    delete g_engine;
    g_engine = engine;
    g_composition = composition;
    Log(L"engine mode=%u", wanted);
}

// The settings window is its own process: this one is a keyboard hook and must
// never wait on a window. It sits beside the hook in the install folder.
void LaunchSettings() {
    wchar_t module[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, module, MAX_PATH) == 0) {
        return;
    }
    std::wstring path(module);
    const size_t slash = path.find_last_of(L"\/");
    if (slash == std::wstring::npos) {
        return;
    }
    path.resize(slash + 1);
    path += L"liyanasekara-settings.exe";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::wstring command = L"\"" + path + L"\"";
    if (CreateProcessW(path.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                       nullptr, &startup, &process) == 0) {
        Log(L"settings launch failed error=%lu", GetLastError());
        return;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

// What the settings window changed, read back the way the hook reads it at
// startup. The tray follows the theme, the engine follows the mode.
void ReloadConfig() {
    const liyanasekara::config::Config config = liyanasekara::config::Load();
    g_config = config;
    SetEngineMode(config.mode);
    RefreshTray();
    Log(L"config reloaded mode=%d theme=%d", config.mode, config.theme);
}

// `quiet` is used when the change comes from the input language itself: Windows
// already shows the language indicator, so feedback there would only be noise.
void SetEnabled(bool enabled, bool quiet = false) {
    (void)quiet;
    if (g_enabled == enabled) {
        return;
    }
    // Commit before switching off, so the word in progress is not lost.
    FlushComposition();
    g_enabled = enabled;
    RefreshTray();
    Log(L"enabled=%d quiet=%d", enabled ? 1 : 0, quiet ? 1 : 0);
}

// The language of whatever window has the keyboard. This is what the language bar
// switches, and therefore what Win+Space changes.
LANGID ForegroundLanguage() {
    const HWND foreground = GetForegroundWindow();
    if (foreground == nullptr) {
        return 0;
    }
    const DWORD thread = GetWindowThreadProcessId(foreground, nullptr);
    if (thread == 0) {
        return 0;
    }
    return LOWORD(GetKeyboardLayout(thread));
}

// Follows the Windows keyboard: Sinhala turns LiyanaSekara on, anything else leaves
// the typing to the layout. Only acts when the language actually changed, so a
// manual override survives until the next Win+Space.
void FollowLanguage() {
    const LANGID language = ForegroundLanguage();
    if (language == 0) {
        return;
    }
    if (g_have_language && language == g_language) {
        return;
    }
    // The application still reports the layout it had before the switch while
    // it processes the change; the prediction window rides over those stale
    // reads so the first key is not answered in the language just left.
    if (g_language_settles_at != 0 && GetTickCount64() < g_language_settles_at) {
        return;
    }
    g_language_settles_at = 0;
    g_language = language;
    g_have_language = true;
    SetEnabled(language == kSinhalaLang, true);
}

// The character a physical key stands for, in the Singlish layout the engine
// expects. Deliberately not ToUnicode: the active layout may be Sinhala.
wchar_t CharForKey(DWORD vk, bool shift) {
    if (vk >= 'A' && vk <= 'Z') {
        const wchar_t lower = static_cast<wchar_t>(L'a' + (vk - 'A'));
        return shift ? static_cast<wchar_t>(lower - L'a' + L'A') : lower;
    }
    if (vk >= '0' && vk <= '9') {
        static const wchar_t plain[] = L"0123456789";
        static const wchar_t shifted[] = L")!@#$%^&*(";
        return shift ? shifted[vk - '0'] : plain[vk - '0'];
    }
    switch (vk) {
        case VK_SPACE: return L' ';
        case VK_OEM_PERIOD: return shift ? L'>' : L'.';
        case VK_OEM_COMMA: return shift ? L'<' : L',';
        case VK_OEM_1: return shift ? L':' : L';';
        case VK_OEM_2: return shift ? L'?' : L'/';
        case VK_OEM_3: return shift ? L'~' : L'`';
        case VK_OEM_4: return shift ? L'{' : L'[';
        case VK_OEM_5: return shift ? L'|' : L'\\';
        case VK_OEM_6: return shift ? L'}' : L']';
        case VK_OEM_7: return shift ? L'"' : L'\'';
        case VK_OEM_MINUS: return shift ? L'_' : L'-';
        case VK_OEM_PLUS: return shift ? L'+' : L'=';
        default: return 0;
    }
}

// Keys that move the caret or leave the field. The word is committed first so it
// is never left half converted behind the cursor.
bool IsMovementKey(DWORD vk) {
    switch (vk) {
        case VK_RETURN:
        case VK_TAB:
        case VK_ESCAPE:
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_HOME:
        case VK_END:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_DELETE:
        case VK_INSERT:
            return true;
        default:
            return false;
    }
}

bool Down(int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; }

LRESULT CALLBACK KeyboardProc(int code, WPARAM wparam, LPARAM lparam) {
    if (code != HC_ACTION) {
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }
    const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lparam);

    // The text this process types must never be converted again.
    if (info->dwExtraInfo == kOwnEvent) {
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }
    if ((info->flags & LLKHF_INJECTED) != 0 && !g_allow_injected) {
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    LARGE_INTEGER arrived{};
    QueryPerformanceCounter(&arrived);
    g_key_arrived = static_cast<ULONGLONG>(arrived.QuadPart);

    // A key pressed in a different window must not continue the word that was
    // being typed in the previous one.
    DropStaleComposition();

    const DWORD vk = info->vkCode;

    // A Shift released with nothing typed in between may be the first half of a
    // double tap. This has to be seen even while English is selected, or there
    // would be no way back.
    if ((info->flags & LLKHF_UP) != 0) {
        // A Space released with Win held cycled the input language. With two
        // layouts installed the new one is the other of the pair, and it is
        // known here - before the application's thread has caught up, which is
        // what decides the language of the first key after the switch.
        if (vk == VK_SPACE && (Down(VK_LWIN) || Down(VK_RWIN)) && LanguagePairKnown()) {
            const LANGID current = g_have_language ? g_language : ForegroundLanguage();
            if (current != 0) {
                const LANGID next =
                    current == g_layout_pair[0] ? g_layout_pair[1] : g_layout_pair[0];
                g_language = next;
                g_have_language = true;
                g_language_settles_at = GetTickCount64() + 1500;
                SetEnabled(next == kSinhalaLang, true);
            }
        }
        if (vk == VK_LSHIFT || vk == VK_RSHIFT) {
            if (!g_config.double_tap_shift) {
                return CallNextHookEx(g_hook, code, wparam, lparam);
            }
            const ULONGLONG now = GetTickCount64();
            if (g_shift_tap_pending && now - g_last_shift_up <= kDoubleTapMs) {
                g_shift_tap_pending = false;
                SetEnabled(!g_enabled);
            } else {
                g_shift_tap_pending = true;
                g_last_shift_up = now;
            }
        }
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    if (wparam != WM_KEYDOWN && wparam != WM_SYSKEYDOWN) {
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    // The language is read here, on the key itself, and not only from the poll:
    // Win+Space takes effect before the first letter arrives, and a 200 ms poll
    // would still be in the old state - so the first letter of a language switch
    // came out in the language the user just left. The check is cheap
    // (GetKeyboardLayout on the foreground thread) and the poll stays for the
    // tray tooltip when no key is typed.
    FollowLanguage();

    // Any other key cancels a pending Shift tap.
    if (vk != VK_SHIFT && vk != VK_LSHIFT && vk != VK_RSHIFT) {
        g_shift_tap_pending = false;
    }

    const bool ctrl = Down(VK_CONTROL);
    const bool alt = Down(VK_MENU);
    const bool win = Down(VK_LWIN) || Down(VK_RWIN);

    // Ctrl+Alt+L switches the whole input path on or off.
    if (ctrl && alt && vk == 'L') {
        if (!g_config.ctrl_alt_l) {
            FlushComposition();
            return CallNextHookEx(g_hook, code, wparam, lparam);
        }
        SetEnabled(!g_enabled);
        return 1;
    }

    if (!g_enabled || g_engine == nullptr) {
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    // Shortcuts and the Windows key belong to the application; commit first so a
    // word is not stranded.
    if (ctrl || alt || win) {
        FlushComposition();
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    if (vk == VK_BACK) {
        const liyanasekara::EditStep step = g_composition->Backspace();
        if (step.app_key) {
            return CallNextHookEx(g_hook, code, wparam, lparam);
        }
        QueueStep(step);
        return 1;
    }

    if (IsMovementKey(vk)) {
        FlushComposition();
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    // The legacy mode has no composition to keep: every key is translated on
    // its own, and what the Sinhala layout does not claim keeps going to the
    // application untouched.
    if (g_config.mode == liyanasekara::config::kModeLegacy) {
        FlushComposition();
        if (LegacyKey(vk, Down(VK_SHIFT) != Down(VK_CAPITAL))) {
            return 1;
        }
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    const bool shift = Down(VK_SHIFT) != Down(VK_CAPITAL);
    const wchar_t ch = CharForKey(vk, shift);
    if (ch == 0) {
        FlushComposition();
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    // Feed covers both cases: a letter extends the word, anything else commits
    // it and rides along, and with no word open the symbol is typed as itself
    // so ASCII digits and punctuation stay ASCII instead of reaching the
    // Sinhala layout.
    const liyanasekara::EditStep step = g_composition->Feed(ch);
    if (g_verbose) {
        Log(L"key vk=0x%02lX ch=%lc deletes=%zu typed=%zu app=%d shown=%zu", vk, ch,
            step.deletes, step.text.size(), step.app_key ? 1 : 0,
            g_composition->Shown().size());
    }
    QueueStep(step);
    return 1;
}

// Any button press can move the caret - into another word, another field,
// another window - and nothing that follows will tell us where it went. The
// open composition is dropped here, before the application processes the
// click, so no queued delete can land in text that is not ours. The characters
// already typed stay in the document as they are.
LRESULT CALLBACK MouseProc(int code, WPARAM wparam, LPARAM lparam) {
    if (code != HC_ACTION) {
        return CallNextHookEx(g_mouse_hook, code, wparam, lparam);
    }
    switch (wparam) {
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN:
            DropComposition(L"mouse", true);
            break;
        default:
            break;
    }
    return CallNextHookEx(g_mouse_hook, code, wparam, lparam);
}

// The update flow: a check ends in a balloon, the balloon or the menu starts
// the download, and the downloaded installer runs elevated. The installer's
// own script stops this process before it replaces the files.

void RunInstaller(const std::wstring& path) {
    SHELLEXECUTEINFOW exec{};
    exec.cbSize = sizeof(exec);
    exec.lpVerb = L"runas";
    exec.lpFile = path.c_str();
    // /SILENT skips the questions but still shows progress, which is the
    // right amount of ceremony for an update the user just asked for.
    exec.lpParameters = L"/SILENT";
    exec.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&exec)) {
        Log(L"update: launching installer failed error=%lu", GetLastError());
        ShowBalloon(L"LiyanaSekara", L"Could not start the installer.");
    }
}

void AskInstallUpdate() {
    if (!g_update_available || g_update_busy) {
        return;
    }
    const std::wstring current = liyanasekara::updater::CurrentVersion();
    const std::wstring question = L"LiyanaSekara " + g_update_version +
                                   L" is available (you have " + current + L").\n\n"
                                   L"Download and install it now?";
    if (MessageBoxW(nullptr, question.c_str(), L"LiyanaSekara update",
                    MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND) != IDYES) {
        return;
    }
    g_update_busy = true;
    ShowBalloon(L"LiyanaSekara", L"Downloading the update...");
    if (!liyanasekara::updater::StartDownload(g_update_url, g_update_version, g_pump)) {
        g_update_busy = false;
        ShowBalloon(L"LiyanaSekara", L"Could not start the download.");
    }
}

void CheckForUpdates(bool manual) {
    if (g_update_busy) {
        return;
    }
    g_update_busy = true;
    if (!liyanasekara::updater::StartCheck(g_pump, manual)) {
        g_update_busy = false;
    }
}

void OnUpdateChecked(WPARAM wparam, LPARAM lparam) {
    std::unique_ptr<liyanasekara::updater::CheckResult> result(
        reinterpret_cast<liyanasekara::updater::CheckResult*>(lparam));
    g_update_busy = false;
    switch (static_cast<liyanasekara::updater::CheckStatus>(wparam)) {
        case liyanasekara::updater::CheckStatus::Available:
            g_update_available = true;
            g_update_version = result->version;
            g_update_url = result->url;
            Log(L"update: %s available", result->version.c_str());
            ShowBalloon((L"LiyanaSekara " + result->version + L" is available").c_str(),
                        L"Click here to download and install.");
            if (result->manual) {
                AskInstallUpdate();
            }
            break;
        case liyanasekara::updater::CheckStatus::UpToDate:
            Log(L"update: up to date (%s)", result->version.c_str());
            if (result->manual) {
                ShowBalloon(L"LiyanaSekara", L"You are up to date.");
            }
            break;
        default:
            Log(L"update: check failed");
            if (result->manual) {
                ShowBalloon(L"LiyanaSekara", L"Could not reach GitHub. Try again later.");
            }
            break;
    }
}

void OnUpdateDownloaded(WPARAM wparam, LPARAM lparam) {
    std::unique_ptr<liyanasekara::updater::DownloadResult> result(
        reinterpret_cast<liyanasekara::updater::DownloadResult*>(lparam));
    g_update_busy = false;
    if (static_cast<liyanasekara::updater::DownloadStatus>(wparam) ==
            liyanasekara::updater::DownloadStatus::Ok &&
        !result->path.empty()) {
        Log(L"update: installer at %s", result->path.c_str());
        ShowBalloon(L"LiyanaSekara", L"Downloaded. The installer is starting...");
        RunInstaller(result->path);
    } else {
        Log(L"update: download failed");
        ShowBalloon(L"LiyanaSekara", L"Could not download the update.");
    }
}

void ShowTrayMenu() {
    // The menu itself joins the theme; the preference has to be set before it
    // is created. A forced dark overrides a light system, so it forces.
    if (liyanasekara::config::DarkWanted(g_config)) {
        SetMenusDark(g_config.theme == liyanasekara::config::kThemeDark ? 2 : 1);
    }
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    const std::wstring version_line = L"LiyanaSekara " + liyanasekara::updater::CurrentVersion();
    AppendMenuW(menu, MF_STRING | MF_DISABLED, 0, version_line.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_enabled ? MF_CHECKED : 0), kMenuSinhala,
                L"Sinhala\tCtrl+Alt+L");
    AppendMenuW(menu, MF_STRING | (g_enabled ? 0 : MF_CHECKED), kMenuEnglish, L"English");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu,
                MF_STRING | (g_config.mode == liyanasekara::config::kModeLegacy
                                 ? 0
                                 : MF_CHECKED),
                kMenuModePhonetic, L"Phonetic (Singlish)");
    AppendMenuW(menu,
                MF_STRING | (g_config.mode == liyanasekara::config::kModeLegacy
                                 ? MF_CHECKED
                                 : 0),
                kMenuModeLegacy, L"Legacy (FM Abhaya)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuSettings, L"Settings...");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuExit, L"Exit");

    POINT cursor{};
    GetCursorPos(&cursor);
    // Without this the menu does not close when clicking elsewhere.
    SetForegroundWindow(g_pump);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, cursor.x, cursor.y,
                                        0, g_pump, nullptr);
    DestroyMenu(menu);

    switch (command) {
        case kMenuSinhala:
            SetEnabled(true);
            break;
        case kMenuEnglish:
            SetEnabled(false);
            break;
        case kMenuModePhonetic:
        case kMenuModeLegacy: {
            liyanasekara::config::Config config = g_config;
            config.mode = command == kMenuModeLegacy ? liyanasekara::config::kModeLegacy
                                                     : liyanasekara::config::kModePhonetic;
            liyanasekara::host::ApplyConfig(config);
            ShowBalloon(L"LiyanaSekara",
                        config.mode == liyanasekara::config::kModeLegacy
                            ? L"Legacy: the classic Sinhala typewriter layout"
                            : L"Phonetic: type Singlish");
            break;
        }
        case kMenuSettings:
            LaunchSettings();
            break;
        case kMenuExit:
            PostMessageW(g_pump, WM_CLOSE, 0, 0);
            break;
        default:
            break;
    }
}

LRESULT CALLBACK PumpProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case kRenderMessage:
            DrainJobs();
            return 0;
        case WM_TIMER:
            if (wparam == kLanguageTimer) {
                FollowLanguage();
            } else if (wparam == kUpdateTimer) {
                // One check per session, a moment after the hook is up.
                KillTimer(g_pump, kUpdateTimer);
                CheckForUpdates(false);
            }
            return 0;
        case liyanasekara::updater::kMsgChecked:
            OnUpdateChecked(wparam, lparam);
            return 0;
        case liyanasekara::updater::kMsgDownloaded:
            OnUpdateDownloaded(wparam, lparam);
            return 0;
        case kTrayMessage:
            // Both buttons open the menu. Left-click used to flip the mode
            // silently, which is the opposite of what a tray icon promises: a
            // user reaching for "Settings..." got a language swap and no menu,
            // with nothing on screen to say so. The toggle is in the menu, on
            // Ctrl+Alt+L, and on a double tap of Shift.
            if (LOWORD(lparam) == WM_LBUTTONUP || LOWORD(lparam) == WM_RBUTTONUP) {
                ShowTrayMenu();
            } else if (lparam == NIN_BALLOONUSERCLICK) {
                AskInstallUpdate();
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            // The settings window writes the registry and announces it here.
            if (g_reload_config != 0 && message == g_reload_config) {
                ReloadConfig();
                return 0;
            }
            // A second start of the app's own icon asks for its window.
            if (g_open_settings != 0 && message == g_open_settings) {
                LaunchSettings();
                return 0;
            }
            return DefWindowProcW(window, message, wparam, lparam);
    }
}

bool CreatePumpWindow(HINSTANCE instance) {
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = PumpProc;
    window_class.hInstance = instance;
    window_class.lpszClassName = L"LiyanaSekaraHookPump";
    if (RegisterClassW(&window_class) == 0) {
        return false;
    }
    // Hidden but a real top-level window, not message-only: broadcasts like the
    // --settings relay only reach top-level windows. Nothing is ever shown.
    g_pump = CreateWindowExW(0, window_class.lpszClassName, L"", WS_OVERLAPPED, 0, 0, 0,
                             0, nullptr, nullptr, instance, nullptr);
    return g_pump != nullptr;
}

// The mark ships next to the executable, so the tray shows LiyanaSekara's own icon
// both from an installed copy and from a local build. A resource icon would need
// rc.exe, which the local SDK does not carry.
// A stray plain "Sinhala keyboard" can reappear under si after a re-register
// race the installer cannot fully win, so the hook heals the list on start:
// enable-input.ps1 -Normalize checks it and fixes it only when something
// crept in. Nothing is asked of the user; a missing script (a local build) is
// not an error.
void NormalizeInputList() {
    wchar_t module[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return;
    }
    std::wstring dir(module, length);
    const size_t slash = dir.find_last_of(L'\\');
    if (slash == std::wstring::npos) {
        return;
    }
    dir.resize(slash + 1);
    std::wstring command = L"-NoProfile -ExecutionPolicy Bypass -File \"" + dir +
                           L"enable-input.ps1\" -Normalize";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION process{};
    wchar_t* mutable_command = command.data();
    if (CreateProcessW(L"C:\\Windows\\System32\\WindowsPowerShell\\v1.0\\powershell.exe",
                       mutable_command, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                       dir.c_str(), &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        Log(L"input list normalization started");
    } else {
        Log(L"input list normalization not started error=%lu", GetLastError());
    }
}

HICON LoadBrandIcon() {
    wchar_t module[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return nullptr;
    }
    std::wstring file(module, length);
    const size_t slash = file.find_last_of(L'\\');
    if (slash == std::wstring::npos) {
        return nullptr;
    }
    file.resize(slash + 1);
    file += L"liyanasekara.ico";
    return static_cast<HICON>(LoadImageW(nullptr, file.c_str(), IMAGE_ICON,
                                         GetSystemMetrics(SM_CXSMICON),
                                         GetSystemMetrics(SM_CYSMICON), LR_LOADFROMFILE));
}

void AddTrayIcon(HINSTANCE instance) {
    NOTIFYICONDATAW icon{};
    icon.cbSize = sizeof(icon);
    icon.hWnd = g_pump;
    icon.uID = kTrayId;
    icon.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    icon.uCallbackMessage = kTrayMessage;
    icon.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    if (icon.hIcon == nullptr) {
        icon.hIcon = LoadBrandIcon();
    }
    if (icon.hIcon == nullptr) {
        icon.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    }
    wcscpy_s(icon.szTip, TrayTip());
    Shell_NotifyIconW(NIM_ADD, &icon);
}

}  // namespace

namespace liyanasekara::host {

const wchar_t* Version() {
    static std::wstring version;
    if (version.empty()) {
        const char* narrow = liyanasekara::Engine::version();
        if (narrow != nullptr) {
            const int units = MultiByteToWideChar(CP_UTF8, 0, narrow, -1, nullptr, 0);
            if (units > 0) {
                version.resize(static_cast<size_t>(units) - 1);
                MultiByteToWideChar(CP_UTF8, 0, narrow, -1, version.data(), units);
            }
        }
    }
    return version.c_str();
}

config::Config CurrentConfig() {
    return g_config;
}

void ApplyConfig(const config::Config& config) {
    g_config = config;
    config::Save(config);
    ::SetEngineMode(config.mode);
    Log(L"config applied startup_check=%d double_tap=%d ctrl_alt_l=%d sign_in=%d "
        L"mode=%d theme=%d",
        config.startup_check ? 1 : 0, config.double_tap_shift ? 1 : 0,
        config.ctrl_alt_l ? 1 : 0, config.run_at_signin ? 1 : 0, config.mode, config.theme);
}

bool UpdateAvailable() {
    return g_update_available;
}

void CheckForUpdates() {
    // Unqualified names here would find this function again; the hook's own
    // helpers are at the file's global scope behind the anonymous namespace.
    if (g_update_available) {
        ::AskInstallUpdate();
    } else {
        ::CheckForUpdates(true);
    }
}

}  // namespace liyanasekara::host

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR command_line, int) {
    // Per-monitor DPI awareness, or every window this process shows is
    // bitmap-stretched: blurry and half the size it was laid out for. Declared
    // by hand because the headers are pinned to _WIN32_WINNT=0x0601; the call
    // is simply skipped on an older system.
    using SetDpiContextFn = BOOL(WINAPI*)(void*);
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr) {
        const auto set_dpi_context =
            reinterpret_cast<SetDpiContextFn>(GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (set_dpi_context != nullptr) {
            // DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2.
            set_dpi_context(reinterpret_cast<void*>(static_cast<INT_PTR>(-4)));
        }
    }

    // One instance owns the hooks. A second start is the app's own icon being
    // clicked again, so it answers with the settings window: the running host is
    // asked by message to open it, and if there is no running host to ask, this
    // process opens it itself and leaves. --settings stays as a direct request
    // for the shortcut that carries it.
    const bool want_settings =
        command_line != nullptr && wcsstr(command_line, L"--settings") != nullptr;
    g_reload_config = RegisterWindowMessageW(L"LiyanaSekaraReloadConfig");
    g_open_settings = RegisterWindowMessageW(L"LiyanaSekaraOpenSettings");
    HANDLE single = CreateMutexW(nullptr, TRUE, L"LiyanaSekaraHookHost");
    if (single == nullptr || GetLastError() == ERROR_ALREADY_EXISTS) {
        const HWND running = FindWindowW(L"LiyanaSekaraHookPump", nullptr);
        if (running != nullptr && g_open_settings != 0) {
            PostMessageW(running, g_open_settings, 0, 0);
            Log(L"another hook host is running; asked it to open settings");
        } else {
            Log(L"another hook host is running; opening settings here");
            LaunchSettings();
        }
        return 0;
    }

    QueryPerformanceFrequency(&g_clock_frequency);
    // Every keystroke on the machine waits for this thread, so it is kept ahead
    // of ordinary work. The timer resolution keeps the queue handoff to a
    // millisecond instead of the default tick.
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    timeBeginPeriod(1);
    g_allow_injected = GetEnvironmentVariableW(L"LIYANASEKARA_ALLOW_INJECTED", nullptr, 0) != 0;
    g_verbose = GetEnvironmentVariableW(L"LIYANASEKARA_VERBOSE", nullptr, 0) != 0;
    g_config = liyanasekara::config::Load();

    // The mode the config asks for: the phonetic path composes Unicode, the
    // legacy path renders FM Abhaya positions for a document in that font.
    const std::uint32_t engine_mode =
        g_config.mode == liyanasekara::config::kModeLegacy ? SA_MODE_LEGACY_OUTPUT
                                                           : SA_MODE_PHONETIC;
    g_engine = new (std::nothrow) liyanasekara::Engine(engine_mode);
    if (g_engine == nullptr || !g_engine->valid()) {
        Log(L"engine creation failed");
        return 1;
    }
    g_composition = new (std::nothrow) liyanasekara::Composition(*g_engine);
    if (g_composition == nullptr) {
        Log(L"composition state creation failed");
        return 1;
    }

    if (!CreatePumpWindow(instance)) {
        Log(L"pump window creation failed error=%lu", GetLastError());
        return 1;
    }

    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, instance, 0);
    if (g_hook == nullptr) {
        Log(L"SetWindowsHookEx(keyboard) failed error=%lu", GetLastError());
        return 1;
    }

    g_mouse_hook = SetWindowsHookExW(WH_MOUSE_LL, MouseProc, instance, 0);
    if (g_mouse_hook == nullptr) {
        Log(L"SetWindowsHookEx(mouse) failed error=%lu", GetLastError());
        UnhookWindowsHookEx(g_hook);
        return 1;
    }

    AddTrayIcon(instance);

    NormalizeInputList();

    // Start in step with the language that is already selected, then keep up with
    // Win+Space.
    FollowLanguage();
    SetTimer(g_pump, kLanguageTimer, kLanguagePollMs, nullptr);
    if (g_config.startup_check) {
        SetTimer(g_pump, kUpdateTimer, kUpdateCheckDelayMs, nullptr);
    }
    if (want_settings) {
        LaunchSettings();
    }

    Log(L"hook ready abi=%u version=%S allow_injected=%d verbose=%d",
        liyanasekara::Engine::abi_version(), liyanasekara::Engine::version(),
        g_allow_injected ? 1 : 0, g_verbose ? 1 : 0);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    UnhookWindowsHookEx(g_mouse_hook);
    UnhookWindowsHookEx(g_hook);
    timeEndPeriod(1);
    Log(L"hook stopped");
    return 0;
}
