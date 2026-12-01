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
constexpr int kIdVersion = 10;
constexpr int kIdCredits = 11;
constexpr int kIdLinkBase = 100;  // + index

struct Link {
    const wchar_t* text;
    const wchar_t* url;
};

constexpr Link kLinks[] = {
    {L"GitHub: github.com/harishoke", L"https://github.com/harishoke"},
    {L"LinkedIn: Ashen Nethsara", L"https://www.linkedin.com/in/ashennethsara/"},
    {L"Project: github.com/harishoke/liyanasekara",
     L"https://github.com/harishoke/liyanasekara"},
};

// The window is laid out in 96-dpi units and scaled to the screen: the host is
// per-monitor DPI aware, so this reads the real DPI and the sizes come out
// as intended rather than bitmap-stretched.
int Scale(int logical) {
    const HDC screen = GetDC(nullptr);
    if (screen == nullptr) {
        return logical;
    }
    const int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    return logical * dpi / 96;
}

HFONT Font(int points, int weight) {
    return CreateFontW(-Scale(points), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
}

void Place(HWND control, int x, int y, int width, int height) {
    MoveWindow(control, Scale(x), Scale(y), Scale(width), Scale(height), TRUE);
}

HWND AddControl(HWND parent, const wchar_t* klass, const wchar_t* text, DWORD style,
                int id, HFONT font) {
    HWND control = CreateWindowExW(0, klass, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0,
                                   0, parent, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   nullptr, nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return control;
}

// The brand mark ships next to the executable; that file is the icon source for
// the whole app, since the build has no rc.exe to embed one.
std::wstring IconPath() {
    wchar_t module[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, module, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return {};
    }
    std::wstring file(module, length);
    const size_t slash = file.find_last_of(L'\\');
    if (slash == std::wstring::npos) {
        return {};
    }
    return file.substr(0, slash + 1) + L"liyanasekara.ico";
}

HICON BrandIcon(int size) {
    const std::wstring file = IconPath();
    if (file.empty()) {
        return nullptr;
    }
    return static_cast<HICON>(LoadImageW(nullptr, file.c_str(), IMAGE_ICON, Scale(size),
                                          Scale(size), LR_LOADFROMFILE));
}

// A static that behaves like a web link: blue, a hand cursor, and ShellExecute
// on click. The link's index rides in the subclass id.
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

void SetStatus(const wchar_t* text) {
    if (g_window == nullptr) {
        return;
    }
    SetWindowTextW(GetDlgItem(g_window, kIdStatus), text);
    const HWND button = GetDlgItem(g_window, kIdCheck);
    EnableWindow(button, TRUE);
    SetWindowTextW(button, host::UpdateAvailable() ? L"Download and install"
                                                    : L"Check for updates now");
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
                    EnableWindow(GetDlgItem(window, kIdCheck), FALSE);
                    SetWindowTextW(GetDlgItem(window, kIdStatus),
                                    host::UpdateAvailable()
                                        ? L"Downloading the update..."
                                        : L"Checking...");
                    host::CheckForUpdates();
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
            // Links are blue, the quieter lines are grey, everything sits on the
            // plain window colour.
            const HWND control = reinterpret_cast<HWND>(lparam);
            const int id = GetDlgCtrlID(control);
            const HDC dc = reinterpret_cast<HDC>(wparam);
            SetBkMode(dc, TRANSPARENT);
            if (id >= kIdLinkBase && id < kIdLinkBase + 3) {
                SetTextColor(dc, RGB(0, 102, 204));
            } else if (id == kIdVersion || id == kIdCredits || id == kIdStatus) {
                SetTextColor(dc, GetSysColor(COLOR_GRAYTEXT));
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
    const HFONT body = Font(12, FW_NORMAL);
    const HFONT heading = Font(12, FW_SEMIBOLD);
    const HFONT title = Font(20, FW_SEMIBOLD);

    // The title bar and the About half both wear the brand.
    const HICON big = BrandIcon(32);
    const HICON small = BrandIcon(16);
    SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
    SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(small));

    HWND group = AddControl(window, L"BUTTON", L"General", BS_GROUPBOX, 0, heading);
    Place(group, 24, 20, 552, 260);
    HWND box = AddControl(window, L"BUTTON", L"Start LiyanaSekara when I sign in",
                          BS_AUTOCHECKBOX, kIdRunAtSignIn, body);
    Place(box, 48, 60, 500, 40);
    box = AddControl(window, L"BUTTON", L"Play a sound when the language switches",
                     BS_AUTOCHECKBOX, kIdSounds, body);
    Place(box, 48, 116, 500, 40);
    box = AddControl(window, L"BUTTON", L"Shift, Shift switches a single word to English",
                     BS_AUTOCHECKBOX, kIdDoubleTap, body);
    Place(box, 48, 172, 500, 40);
    box = AddControl(window, L"BUTTON", L"Ctrl+Alt+L switches the language",
                     BS_AUTOCHECKBOX, kIdCtrlAltL, body);
    Place(box, 48, 228, 500, 40);

    group = AddControl(window, L"BUTTON", L"Updates", BS_GROUPBOX, 0, heading);
    Place(group, 24, 296, 552, 220);
    box = AddControl(window, L"BUTTON", L"Check for updates when LiyanaSekara starts",
                     BS_AUTOCHECKBOX, kIdStartupCheck, body);
    Place(box, 48, 336, 500, 40);
    HWND button = AddControl(window, L"BUTTON", L"Check for updates now",
                             BS_PUSHBUTTON | WS_TABSTOP, kIdCheck, body);
    Place(button, 48, 392, 240, 38);
    HWND status = AddControl(window, L"STATIC", L"", SS_LEFT, kIdStatus, body);
    Place(status, 48, 444, 500, 52);

    group = AddControl(window, L"BUTTON", L"About", BS_GROUPBOX, 0, heading);
    Place(group, 24, 532, 552, 272);
    // The mark itself, at the size the tray icon only dreams of.
    const HICON mark = BrandIcon(64);
    if (mark != nullptr) {
        HWND icon = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ICON, 0,
                                    0, 0, 0, window, nullptr, nullptr, nullptr);
        SendMessageW(icon, STM_SETICON, reinterpret_cast<WPARAM>(mark), 0);
        Place(icon, 48, 576, 64, 64);
    }
    HWND label = AddControl(window, L"STATIC", L"LiyanaSekara", SS_LEFT, 0, title);
    Place(label, 132, 572, 400, 46);
    std::wstring version = std::wstring(L"Version ") + host::Version();
    label = AddControl(window, L"STATIC", version.c_str(), SS_LEFT, kIdVersion, body);
    Place(label, 132, 626, 400, 28);
    label = AddControl(window, L"STATIC", L"Directed and vibecoded by Ashen Nethsara",
                       SS_LEFT, kIdCredits, body);
    Place(label, 132, 662, 400, 28);
    for (int i = 0; i < 3; ++i) {
        HWND link = AddControl(window, L"STATIC", kLinks[i].text, SS_NOTIFY | SS_LEFT,
                               kIdLinkBase + i, body);
        SetWindowSubclass(link, LinkProc, i + 1, 0);
        Place(link, 132, 700 + i * 32, 400, 28);
    }

    button = AddControl(window, L"BUTTON", L"OK", BS_DEFPUSHBUTTON | WS_TABSTOP, kIdOk,
                        body);
    Place(button, 372, 820, 100, 38);
    button = AddControl(window, L"BUTTON", L"Cancel", BS_PUSHBUTTON | WS_TABSTOP, kIdCancel,
                        body);
    Place(button, 484, 820, 100, 38);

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
        klass.hIcon = BrandIcon(32);
        klass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
        klass.lpszClassName = kClassName;
        if (RegisterClassW(&klass) == 0) {
            return;
        }
        registered = true;
    }
    const int width = Scale(600);
    const int height = Scale(878);
    const int screen_width = GetSystemMetrics(SM_CXSCREEN);
    const int screen_height = GetSystemMetrics(SM_CYSCREEN);
    g_window = CreateWindowExW(
        WS_EX_APPWINDOW, kClassName, L"LiyanaSekara Settings",
        WS_OVERLAPPEDWINDOW & ~(WS_MAXIMIZEBOX | WS_THICKFRAME),
        (screen_width - width) / 2, (screen_height - height) / 3, width, height, nullptr,
        nullptr, nullptr, nullptr);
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
