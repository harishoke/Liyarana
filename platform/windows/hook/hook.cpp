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
// A composition belongs to the window it was typed into. When the focus moves the
// pending word is dropped, because the characters it describes are in the window
// the user left and replacing them would edit the one they moved to.
//
// Switching between Sinhala and plain English follows the Windows keyboard, the
// way the language bar works: selecting the Sinhala language with Win+Space turns
// Liyarana on, selecting English turns it off. The host watches the foreground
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
#include <string>
#include <vector>

#include "../tsf/src/engine_ffi.h"

namespace {

constexpr UINT kRenderMessage = WM_APP + 1;
constexpr UINT kTrayMessage = WM_APP + 2;
constexpr UINT kTrayId = 1;
constexpr UINT kMenuSinhala = 1;
constexpr UINT kMenuEnglish = 2;
constexpr UINT kMenuFast = 3;
constexpr UINT kMenuExit = 4;

// Two Shift taps closer than this switch the input language.
constexpr ULONGLONG kDoubleTapMs = 400;

// How often the foreground input language is checked. Short enough to feel
// immediate after Win+Space, long enough to stay invisible.
constexpr UINT kLanguagePollMs = 200;
constexpr UINT_PTR kLanguageTimer = 1;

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
    std::wstring full = std::wstring(path) + L"\\Liyarana";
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

liyarana::Engine* g_engine = nullptr;
HHOOK g_hook = nullptr;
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

// What the open composition reads as in the document right now. Keeping the text
// rather than a count lets a keystroke touch only the part that changed.
std::wstring g_shown;

// Fast typing keeps the plain letters in the document and converts the word once,
// when it ends. An application then sees one insertion per keystroke and a single
// replacement per word, instead of the growing word being rewritten each time.
bool g_fast = true;
std::wstring g_word;

// The window the open composition was typed into. Its characters are in that
// window's text, so once the focus moves they are no longer ours to rewrite.
HWND g_compose_window = nullptr;

// Last language seen on the foreground thread, so a change is acted on once and
// a manual override is not undone on every poll.
LANGID g_language = 0;
bool g_have_language = false;

const wchar_t* TrayTip() {
    return g_enabled ? L"Liyarana: Sinhala (Win+Space for English)"
                     : L"Liyarana: English (Win+Space for Sinhala)";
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

void TypeText(const std::wstring& text) {
    if (text.empty()) {
        return;
    }
    std::vector<INPUT> events;
    events.reserve(text.size() * 2);
    for (wchar_t unit : text) {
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
    }
    const UINT sent = SendInput(static_cast<UINT>(events.size()), events.data(), sizeof(INPUT));
    if (sent != events.size()) {
        Log(L"type: SendInput %u of %zu, error=%lu", sent, events.size(), GetLastError());
    }
}

// Deletes and the text that replaces them go out together, so the application
// sees one batch instead of a burst of separate calls.
void Render(size_t deletes, const std::wstring& text) {
    if (deletes == 0 && text.empty()) {
        return;
    }
    std::vector<INPUT> events;
    events.reserve(deletes * 2 + text.size() * 2);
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
    for (wchar_t unit : text) {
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

// Queues the engine's answer for rendering. Compose replaces what is on screen,
// Commit replaces it and closes the word, Consume and PassThrough change nothing.
void ApplyStep(SinhalaResult result) {
    if (result.kind != SA_COMPOSE && result.kind != SA_COMMIT) {
        return;
    }
    const std::wstring text(reinterpret_cast<const wchar_t*>(result.utf16), result.len);

    if (g_fast) {
        // The letters are already in the document; only the end of the word has to
        // replace them with the conversion.
        if (result.kind == SA_COMMIT) {
            const size_t letters = g_word.size();
            g_word.clear();
            QueueRender(letters, text);
        }
        return;
    }

    // Typing mostly grows the word, and then nothing has to be removed: only the
    // new tail is typed, which is a single continuity for the application and the
    // difference between a smooth word and a burst of backspaces. When an earlier
    // character changes instead, the whole word is cleared and retyped, the one
    // shape that behaves the same in every editor.
    const bool grows = text.size() >= g_shown.size() && text.compare(0, g_shown.size(), g_shown) == 0;
    // Chrome, Notepad and our own test window all remove one UTF-16 unit per
    // backspace, so the count is the text's length, not its cluster count.
    const size_t deletes = grows ? 0 : g_shown.size();
    const std::wstring typed = text.substr(grows ? g_shown.size() : 0);

    g_shown = result.kind == SA_COMMIT ? std::wstring() : text;
    QueueRender(deletes, typed);
}

// The window that has the keyboard. Asking for the focused *control* would catch a
// switch between two documents inside one application as well, but that lookup is
// a cross process query on every keystroke, and it is the one thing in this
// callback that can wait on the other application.
HWND FocusedWindow() { return GetForegroundWindow(); }

// Drops a composition left behind by a focus change, without touching the screen.
// Retyping it would be wrong: the characters it describes are in the window the
// user left, and the backspaces that would replace them delete text in whatever
// window has the keyboard now.
void DropStaleComposition() {
    const HWND focus = FocusedWindow();
    if (focus == g_compose_window) {
        return;
    }
    g_compose_window = focus;
    if (g_engine == nullptr) {
        return;
    }
    if (!g_engine->has_composition() && g_shown.empty() && g_jobs.empty()) {
        return;
    }
    g_engine->reset();
    g_shown.clear();
    g_word.clear();
    g_jobs.clear();
    if (g_verbose) {
        Log(L"dropped composition: focus moved");
    }
}

void FlushComposition() {
    DropStaleComposition();
    if (g_engine == nullptr || !g_engine->has_composition()) {
        return;
    }
    ApplyStep(g_engine->flush());
}

// `quiet` is used when the change comes from the input language itself: Windows
// already shows the language indicator, so a beep there would only be noise.
void SetEnabled(bool enabled, bool quiet = false) {
    if (g_enabled == enabled) {
        return;
    }
    // Commit before switching off, so the word in progress is not lost.
    FlushComposition();
    g_enabled = enabled;
    if (!quiet) {
        if (enabled) {
            Beep(880, 70);
            Beep(1180, 70);
        } else {
            Beep(440, 120);
        }
    }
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

// Follows the Windows keyboard: Sinhala turns Liyarana on, anything else leaves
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
        if (vk == VK_LSHIFT || vk == VK_RSHIFT) {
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

    // Any other key cancels a pending Shift tap.
    if (vk != VK_SHIFT && vk != VK_LSHIFT && vk != VK_RSHIFT) {
        g_shift_tap_pending = false;
    }

    const bool ctrl = Down(VK_CONTROL);
    const bool alt = Down(VK_MENU);
    const bool win = Down(VK_LWIN) || Down(VK_RWIN);

    // Ctrl+Alt+L switches the whole input path on or off.
    if (ctrl && alt && vk == 'L') {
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
        if (g_fast && !g_word.empty()) {
            // One backspace removes the letter that is on screen; the engine is
            // rebuilt from what is left, so the conversion at the end of the word
            // matches the letters that survived.
            g_word.pop_back();
            g_engine->reset();
            for (wchar_t kept : g_word) {
                g_engine->feed(static_cast<std::uint32_t>(kept));
            }
            QueueRender(1, std::wstring());
            return 1;
        }
        SinhalaResult result = g_engine->backspace();
        if (result.kind == SA_PASSTHROUGH) {
            return CallNextHookEx(g_hook, code, wparam, lparam);
        }
        ApplyStep(result);
        return 1;
    }

    if (IsMovementKey(vk)) {
        FlushComposition();
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    const bool shift = Down(VK_SHIFT) != Down(VK_CAPITAL);
    const wchar_t ch = CharForKey(vk, shift);
    if (ch == 0) {
        FlushComposition();
        return CallNextHookEx(g_hook, code, wparam, lparam);
    }

    SinhalaResult result = g_engine->feed(static_cast<std::uint32_t>(ch));
    if (g_verbose) {
        Log(L"key vk=0x%02lX ch=%lc step=%lu len=%zu typed=%zu", vk, ch, result.kind,
            result.len, g_shown.size());
    }
    if (result.kind == SA_PASSTHROUGH) {
        // Nothing is composed, but the key is still ours: type the ASCII symbol
        // ourselves instead of handing it to the layout. Otherwise a period alone
        // would come out as Sinhala punctuation and digits as Sinhala numerals.
        TypeText(std::wstring(1, ch));
        return 1;
    }
    if (g_fast) {
        if (result.kind == SA_COMPOSE) {
            g_word.push_back(ch);
            QueueRender(0, std::wstring(1, ch));
        }
        ApplyStep(result);
        return 1;
    }
    ApplyStep(result);
    return 1;
}

void ShowTrayMenu() {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }
    AppendMenuW(menu, MF_STRING | (g_enabled ? MF_CHECKED : 0), kMenuSinhala,
                L"Sinhala\tCtrl+Alt+L");
    AppendMenuW(menu, MF_STRING | (g_enabled ? 0 : MF_CHECKED), kMenuEnglish, L"English");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (g_fast ? MF_CHECKED : 0), kMenuFast,
                L"Fast typing (letters, Sinhala on space)");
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
        case kMenuFast:
            // Committing first keeps the half-typed word from being lost.
            FlushComposition();
            g_fast = !g_fast;
            g_shown.clear();
            g_word.clear();
            g_engine->reset();
            Log(L"fast typing=%d", g_fast ? 1 : 0);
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
            }
            return 0;
        case kTrayMessage:
            if (LOWORD(lparam) == WM_LBUTTONUP) {
                SetEnabled(!g_enabled);
            } else if (LOWORD(lparam) == WM_RBUTTONUP) {
                ShowTrayMenu();
            }
            return 0;
        case WM_CLOSE:
            DestroyWindow(window);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(window, message, wparam, lparam);
    }
}

bool CreatePumpWindow(HINSTANCE instance) {
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = PumpProc;
    window_class.hInstance = instance;
    window_class.lpszClassName = L"LiyaranaHookPump";
    if (RegisterClassW(&window_class) == 0) {
        return false;
    }
    // Message-only: nothing to show, but it gives the queue and the tray icon a
    // home.
    g_pump = CreateWindowExW(0, window_class.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE,
                             nullptr, instance, nullptr);
    return g_pump != nullptr;
}

// The mark ships next to the executable, so the tray shows Liyarana's own icon
// both from an installed copy and from a local build. A resource icon would need
// rc.exe, which the local SDK does not carry.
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
    file += L"liyarana.ico";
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

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int) {
    HANDLE single = CreateMutexW(nullptr, TRUE, L"LiyaranaHookHost");
    if (single == nullptr || GetLastError() == ERROR_ALREADY_EXISTS) {
        Log(L"another hook host is already running");
        return 1;
    }

    QueryPerformanceFrequency(&g_clock_frequency);
    // Every keystroke on the machine waits for this thread, so it is kept ahead
    // of ordinary work. The timer resolution keeps the queue handoff to a
    // millisecond instead of the default tick.
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    timeBeginPeriod(1);
    g_allow_injected = GetEnvironmentVariableW(L"LIYARANA_ALLOW_INJECTED", nullptr, 0) != 0;
    g_verbose = GetEnvironmentVariableW(L"LIYARANA_VERBOSE", nullptr, 0) != 0;

    g_engine = new (std::nothrow) liyarana::Engine(SA_MODE_PHONETIC);
    if (g_engine == nullptr || !g_engine->valid()) {
        Log(L"engine creation failed");
        return 1;
    }

    if (!CreatePumpWindow(instance)) {
        Log(L"pump window creation failed error=%lu", GetLastError());
        return 1;
    }

    g_hook = SetWindowsHookExW(WH_KEYBOARD_LL, KeyboardProc, instance, 0);
    if (g_hook == nullptr) {
        Log(L"SetWindowsHookEx failed error=%lu", GetLastError());
        return 1;
    }

    AddTrayIcon(instance);

    // Start in step with the language that is already selected, then keep up with
    // Win+Space.
    FollowLanguage();
    SetTimer(g_pump, kLanguageTimer, kLanguagePollMs, nullptr);

    Log(L"hook ready abi=%u allow_injected=%d verbose=%d", liyarana::Engine::abi_version(),
        g_allow_injected ? 1 : 0, g_verbose ? 1 : 0);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    UnhookWindowsHookEx(g_hook);
    timeEndPeriod(1);
    Log(L"hook stopped");
    return 0;
}
