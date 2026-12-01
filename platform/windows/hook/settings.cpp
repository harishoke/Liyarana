#include "settings.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <string>

#include "config.h"
#include "host.h"

namespace liyanasekara::settings {
namespace {

constexpr wchar_t kClassName[] = L"LiyanaSekaraSettings";

// One window at a time; the menu item brings the open one forward.
HWND g_window = nullptr;

// Control ids, only for the ones the window procedure talks to.
constexpr int kIdOk = 1;
constexpr int kIdCancel = 2;
constexpr int kIdCheck = 3;
constexpr int kIdStartupCheck = 4;
constexpr int kIdSounds = 5;
constexpr int kIdDoubleTap = 6;
constexpr int kIdCtrlAltL = 7;
constexpr int kIdRunAtSignIn = 8;
constexpr int kIdStatus = 9;
constexpr int kIdLinkBase = 100;  // + index

struct Link {
    const wchar_t* text;
    const wchar_t* url;
};

constexpr Link kLinks[] = {
    {L"GitHub: github.com/harishoke", L"https://github.com/harishoke"},
    {L"LinkedIn: Ashen Nethsara",
     L"https://lk.linkedin.com/in/ashen-nethsara-a869b3325"},
    {L"Project: github.com/harishoke/liyanasekara",
     L"https://github.com/harishoke/liyanasekara"},
};

// The window is laid out in 96-dpi units and scaled to the screen, so it stays
// readable everywhere without a per-monitor dialog.
double ScaleFactor() {
    const HDC screen = GetDC(nullptr);
    const double dpi = screen == nullptr ? 96.0 : static_cast<double>(GetDeviceCaps(screen, LOGPIXELSX));
    if (screen != nullptr) {
        ReleaseDC(nullptr, screen);
    }
    return dpi / 96.0;
}

int S(int logical) {
    return static_cast<int>(logical * ScaleFactor());
}

HFONT Font(int points, bool bold) {
    return CreateFontW(-S(points), 0, 0, 0, bold ? FW_SEMIBOLD : FW_NORMAL, FALSE, FALSE,
                       FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

void Place(HWND control, int x, int y, int width, int height) {
    MoveWindow(control, S(x), S(y), S(width), S(height), TRUE);
}

HWND AddControl(HWND parent, const wchar_t* klass, const wchar_t* text, DWORD style,
                int id, HFONT font) {
    HWND control = CreateWindowExW(0, klass, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0,
                                   0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return control;
}

// A static that behaves like a web link: blue, underlined, a hand cursor, and
// ShellExecute on click. The URL rides in the control's user data.
LRESULT CALLBACK LinkProc(HWND control, UINT message, WPARAM wparam, LPARAM lparam,
                          UINT_PTR id, DWORD_PTR) {
    switch (message) {
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        case WM_NCDESTROY:
            RemoveWindowSubclass(control, LinkProc, id);
            break;
        default:
            break;
    }
    return DefSubclassProc(control, message, wparam, lparam);
}

void AddLink(HWND parent, int index, HFONT font) {
    HWND link = AddControl(parent, L"STATIC", kLinks[index].text,
                           SS_NOTIFY | SS_LEFTNOWORDWRAP, kIdLinkBase + index, font);
    SetWindowSubclass(link, LinkProc, index + 1, static_cast<DWORD_PTR>(index));
}

void SetStatus(const wchar_t* text) {
    if (g_window == nullptr) {
        return;
    }
    const HWND status = GetDlgItem(g_window, kIdStatus);
    SetWindowTextW(status, text);
    const HWND button = GetDlgItem(g_window, kIdCheck);
    EnableWindow(button, TRUE);
    if (host::UpdateAvailable()) {
        SetWindowTextW(button, L"Download and install");
    } else {
        SetWindowTextW(button, L"Check for updates now");
    }
}

config::Config Collect() {
    config::Config config;
    config.run_at_signin =
        SendMessageW(GetDlgItem(g_window, kIdRunAtSignIn), BM_GETCHECK, 0, 0) == BST_CHECKED;
    config.startup_check =
        SendMessageW(GetDlgItem(g_window, kIdStartupCheck), BM_GETCHECK, 0, 0) == BST_CHECKED;
    config.sounds =
        SendMessageW(GetDlgItem(g_window, kIdSounds), BM_GETCHECK, 0, 0) == BST_CHECKED;
    config.double_tap_shift =
        SendMessageW(GetDlgItem(g_window, kIdDoubleTap), BM_GETCHECK, 0, 0) == BST_CHECKED;
    config.ctrl_alt_l =
        SendMessageW(GetDlgItem(g_window, kIdCtrlAltL), BM_GETCHECK, 0, 0) == BST_CHECKED;
    return config;
}

LRESULT CALLBACK SettingsProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_COMMAND:
            switch (LOWORD(wparam)) {
                case kIdOk:
                    host::ApplyConfig(Collect());
                    DestroyWindow(window);
                    return 0;
                case kIdCancel:
                    DestroyWindow(window);
                    return 0;
                case kIdCheck:
                    EnableWindow(reinterpret_cast<HWND>(lparam), FALSE);
                    if (host::UpdateAvailable()) {
                        SetStatus(L"Downloading the update...");
                        host::CheckForUpdates();
                    } else {
                        SetWindowTextW(GetDlgItem(g_window, kIdStatus), L"Checking...");
                        host::CheckForUpdates();
                    }
                    return 0;
                default:
                    if (LOWORD(wparam) >= kIdLinkBase &&
                        LOWORD(wparam) < kIdLinkBase + 3) {
                        const int index = LOWORD(wparam) - kIdLinkBase;
                        ShellExecuteW(window, L"open", kLinks[index].url, nullptr, nullptr,
                                      SW_SHOWNORMAL);
                    }
                    break;
            }
            break;
        case WM_CTLCOLORSTATIC: {
            // Links are blue; the status text is the window's own colour.
            const HWND control = reinterpret_cast<HWND>(lparam);
            const int id = GetDlgCtrlID(control);
            const HDC dc = reinterpret_cast<HDC>(wparam);
            SetBkMode(dc, TRANSPARENT);
            if (id >= kIdLinkBase && id < kIdLinkBase + 3) {
                SetTextColor(dc, RGB(0, 102, 204));
            }
            return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
        }
        case WM_DESTROY:
            g_window = nullptr;
            return 0;
        default:
            break;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

void BuildWindow(HWND window) {
    const HFONT text = Font(9, false);
    const HFONT heading = Font(9, true);
    const HFONT title = Font(14, true);

    HWND group = AddControl(window, L"BUTTON", L"General", BS_GROUPBOX, 0, heading);
    Place(group, 10, 10, 460, 150);
    HWND box = AddControl(window, L"BUTTON", L"Start LiyanaSekara when I sign in",
                           BS_AUTOCHECKBOX, kIdRunAtSignIn, text);
    Place(box, 25, 35, 420, 22);
    box = AddControl(window, L"BUTTON", L"Play a sound when the language switches",
                     BS_AUTOCHECKBOX, kIdSounds, text);
    Place(box, 25, 62, 420, 22);
    box = AddControl(window, L"BUTTON", L"Shift, Shift switches a single word to English",
                     BS_AUTOCHECKBOX, kIdDoubleTap, text);
    Place(box, 25, 89, 420, 22);
    box = AddControl(window, L"BUTTON", L"Ctrl+Alt+L switches the language",
                     BS_AUTOCHECKBOX, kIdCtrlAltL, text);
    Place(box, 25, 116, 420, 22);

    group = AddControl(window, L"BUTTON", L"Updates", BS_GROUPBOX, 0, heading);
    Place(group, 10, 168, 460, 128);
    box = AddControl(window, L"BUTTON", L"Check for updates when LiyanaSekara starts",
                     BS_AUTOCHECKBOX, kIdStartupCheck, text);
    Place(box, 25, 193, 420, 22);
    HWND button = AddControl(window, L"BUTTON", L"Check for updates now",
                              BS_PUSHBUTTON | WS_TABSTOP, kIdCheck, text);
    Place(button, 25, 222, 170, 28);
    HWND status = AddControl(window, L"STATIC", L"", SS_LEFT, kIdStatus, text);
    Place(status, 25, 258, 420, 32);

    group = AddControl(window, L"BUTTON", L"About", BS_GROUPBOX, 0, heading);
    Place(group, 10, 304, 460, 168);
    HWND label = AddControl(window, L"STATIC", L"LiyanaSekara", SS_LEFT, 0, title);
    Place(label, 92, 328, 300, 30);
    std::wstring version = std::wstring(L"Version ") + host::Version();
    label = AddControl(window, L"STATIC", version.c_str(), SS_LEFT, 0, text);
    Place(label, 92, 360, 300, 20);
    label = AddControl(window, L"STATIC", L"Directed and vibecoded by Ashen Nethsara",
                       SS_LEFT, 0, text);
    Place(label, 92, 384, 360, 20);
    for (int i = 0; i < 3; ++i) {
        AddLink(window, i, text);
        Place(GetDlgItem(window, kIdLinkBase + i), 92, 408 + i * 22, 360, 20);
    }

    button = AddControl(window, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, kIdOk,
                        text);
    Place(button, 282, 484, 90, 28);
    button = AddControl(window, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP,
                        kIdCancel, text);
    Place(button, 380, 484, 90, 28);

    const config::Config config = host::CurrentConfig();
    SendMessageW(GetDlgItem(window, kIdRunAtSignIn), BM_SETCHECK,
                 config.run_at_signin ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(window, kIdSounds), BM_SETCHECK,
                 config.sounds ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(window, kIdDoubleTap), BM_SETCHECK,
                 config.double_tap_shift ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(window, kIdCtrlAltL), BM_SETCHECK,
                 config.ctrl_alt_l ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(GetDlgItem(window, kIdStartupCheck), BM_SETCHECK,
                 config.startup_check ? BST_CHECKED : BST_UNCHECKED, 0);

    if (host::UpdateAvailable()) {
        SetStatus(L"A newer version is available.");
    }
}

}  // namespace

void Show() {
    if (g_window != nullptr) {
        ShowWindow(g_window, SW_RESTORE);
        SetForegroundWindow(g_window);
        return;
    }
    static bool registered = false;
    if (!registered) {
        WNDCLASSW klass{};
        klass.lpfnWndProc = SettingsProc;
        klass.hInstance = GetModuleHandleW(nullptr);
        klass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        klass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        klass.lpszClassName = kClassName;
        if (RegisterClassW(&klass) == 0) {
            return;
        }
        registered = true;
    }
    const int width = S(492);
    const int height = S(562);
    int screen_width = GetSystemMetrics(SM_CXSCREEN);
    int screen_height = GetSystemMetrics(SM_CYSCREEN);
    g_window = CreateWindowExW(WS_EX_APPWINDOW, kClassName, L"LiyanaSekara Settings",
                               WS_OVERLAPPEDWINDOW & ~(WS_MAXIMIZEBOX | WS_THICKFRAME),
                               (screen_width - width) / 2, (screen_height - height) / 2,
                               width, height, nullptr, nullptr, nullptr, nullptr);
    if (g_window == nullptr) {
        return;
    }
    BuildWindow(g_window);
    ShowWindow(g_window, SW_SHOW);
    UpdateWindow(g_window);
}

void OnCheckResult(const wchar_t* status) {
    SetStatus(status);
}

bool Open() {
    return g_window != nullptr;
}

}  // namespace liyanasekara::settings
