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

// The window is laid out in logical 96-dpi units, and everything - spacing and
// fonts together - is multiplied by one factor that fits the window to the
// work area, so it never runs off the screen and never misaligns.
constexpr int kLogicalWidth = 560;
constexpr int kLogicalHeight = 952;
double g_scale = 1.0;

// One window at a time; the menu item brings the open one forward.
HWND g_window = nullptr;

// Control ids, only for the ones the window procedure talks to.
constexpr int kIdOk = 1;
constexpr int kIdCancel = 2;
constexpr int kIdCheck = 3;
constexpr int kIdStartupCheck = 4;
constexpr int kIdDoubleTap = 5;
constexpr int kIdCtrlAltL = 6;
constexpr int kIdRunAtSignIn = 7;
constexpr int kIdStatus = 8;
constexpr int kIdVersion = 9;
constexpr int kIdCredits = 10;
constexpr int kIdArch = 11;
constexpr int kIdLicense = 12;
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

constexpr wchar_t kArchitecture[] =
    L"A keyboard hook turns Singlish into Sinhala Unicode through a Rust engine, "
    L"re-rendering the word as you type.";
constexpr wchar_t kLicenseLine[] =
    L"Noncommercial use under the PolyForm Noncommercial License; commercial use "
    L"requires permission from Ashen Nethsara.";

int Scale(int logical) {
    return static_cast<int>(logical * g_scale + 0.5);
}

// Segoe UI Variable is the modern face; it ships with Windows 11, and the
// older systems fall back to Segoe UI, which the same layout tolerates.
const wchar_t* ModernFace(const wchar_t* wanted, const wchar_t* fallback) {
    static std::wstring available;
    if (available.empty()) {
        HDC dc = GetDC(nullptr);
        if (dc != nullptr) {
            LOGFONTW probe{};
            probe.lfCharSet = DEFAULT_CHARSET;
            struct Callback {
                static int CALLBACK Enum(const LOGFONTW* logfont, const TEXTMETRICW*, DWORD,
                                         LPARAM param) {
                    if (wcscmp(logfont->lfFaceName, L"Segoe UI Variable Text") == 0 ||
                        wcscmp(logfont->lfFaceName, L"Segoe UI Variable Display") == 0) {
                        *reinterpret_cast<bool*>(param) = true;
                    }
                    return 1;
                }
            };
            bool found = false;
            EnumFontFamiliesExW(dc, &probe, Callback::Enum, reinterpret_cast<LPARAM>(&found), 0);
            ReleaseDC(nullptr, dc);
            available = found ? L"yes" : L"no";
        } else {
            available = L"no";
        }
    }
    return available == L"yes" ? wanted : fallback;
}

HFONT Font(int points, int weight) {
    // Points, not pixels: CreateFontW's height is in pixels, and a point is
    // 96/72 of a pixel at 100%. Getting this wrong is why the window read
    // small no matter what size was asked for.
    const int pixels = static_cast<int>(points * 4.0 / 3.0 * g_scale + 0.5);
    return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE,
                       ModernFace(L"Segoe UI Variable Text", L"Segoe UI"));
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

// ---------------------------------------------------------------- styled buttons

// Owner-drawn buttons in the Windows 11 shape: a filled round-rect, no classic
// 3D frame. The accent ones carry the brand gradient, the plain one sits in
// grey; hover and press are drawn from the same palette.
constexpr COLORREF kPink = RGB(243, 92, 131);
constexpr COLORREF kPurple = RGB(147, 92, 255);
constexpr COLORREF kBlue = RGB(1, 174, 254);

COLORREF Lerp(COLORREF a, COLORREF b, double t) {
    return RGB(static_cast<int>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t),
               static_cast<int>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
               static_cast<int>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}

bool g_hover_ok = false;
bool g_hover_cancel = false;
bool g_hover_check = false;

bool* HoverFor(int id) {
    switch (id) {
        case kIdOk: return &g_hover_ok;
        case kIdCancel: return &g_hover_cancel;
        case kIdCheck: return &g_hover_check;
        default: return nullptr;
    }
}

bool IsAccent(int id) {
    return id == kIdOk || id == kIdCheck;
}

LRESULT CALLBACK ButtonProc(HWND button, UINT message, WPARAM wparam, LPARAM lparam,
                             UINT_PTR id, DWORD_PTR) {
    switch (message) {
        case WM_MOUSEMOVE: {
            bool* hover = HoverFor(static_cast<int>(id));
            if (hover == nullptr) {
                break;
            }
            if (!*hover) {
                *hover = true;
                TRACKMOUSEEVENT track{};
                track.cbSize = sizeof(track);
                track.dwFlags = TME_LEAVE;
                track.hwndTrack = button;
                TrackMouseEvent(&track);
                InvalidateRect(button, nullptr, FALSE);
            }
            break;
        }
        case WM_MOUSELEAVE: {
            bool* hover = HoverFor(static_cast<int>(id));
            if (hover != nullptr && *hover) {
                *hover = false;
                InvalidateRect(button, nullptr, FALSE);
            }
            break;
        }
        case WM_NCDESTROY:
            RemoveWindowSubclass(button, ButtonProc, id);
            break;
        default:
            break;
    }
    return DefSubclassProc(button, message, wparam, lparam);
}

// Fills a rounded rectangle with a horizontal gradient. The middle stop keeps
// the brand mark's pink -> purple -> blue run instead of a flat mix.
void PaintButton(const DRAWITEMSTRUCT* item) {
    const int id = item->CtlID;
    const int width = item->rcItem.right - item->rcItem.left;
    const int height = item->rcItem.bottom - item->rcItem.top;
    if (width <= 0 || height <= 0) {
        return;
    }
    const int radius = height / 2;
    HDC dc = item->hDC;

    // Clip to the rounded shape, then paint the background strip by strip.
    HRGN shape = CreateRoundRectRgn(item->rcItem.left, item->rcItem.top, item->rcItem.right,
                                    item->rcItem.bottom, radius, radius);
    SelectClipRgn(dc, shape);

    const bool pressed = (item->itemState & ODS_SELECTED) != 0;
    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
    const bool hovered = HoverFor(id) != nullptr && *HoverFor(id);

    for (int x = 0; x < width; ++x) {
        COLORREF color;
        if (disabled) {
            color = RGB(204, 204, 204);
        } else if (IsAccent(id)) {
            const double t = static_cast<double>(x) / static_cast<double>(width - 1);
            color = t < 0.5 ? Lerp(kPink, kPurple, t * 2) : Lerp(kPurple, kBlue, (t - 0.5) * 2);
            if (hovered != pressed) {
                color = Lerp(color, RGB(255, 255, 255), pressed ? 0.28 : 0.12);
            }
        } else {
            color = hovered ? RGB(224, 224, 224) : RGB(240, 240, 240);
        }
        HBRUSH brush = CreateSolidBrush(color);
        RECT strip{item->rcItem.left + x, item->rcItem.top, item->rcItem.left + x + 1,
                   item->rcItem.bottom};
        FillRect(dc, &strip, brush);
        DeleteObject(brush);
    }

    wchar_t text[64] = {};
    GetWindowTextW(item->hwndItem, text, 64);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, disabled ? RGB(130, 130, 130)
                              : (IsAccent(id) ? RGB(255, 255, 255) : RGB(28, 28, 30)));
    // A grey button needs an outline to exist against the white page; the
    // accent ones are their own shape.
    if (!IsAccent(id)) {
        HPEN pen = CreatePen(PS_SOLID, Scale(1),
                             disabled ? RGB(225, 225, 225) : RGB(198, 198, 198));
        HGDIOBJ previous_pen = SelectObject(dc, pen);
        HGDIOBJ previous_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        RoundRect(dc, item->rcItem.left, item->rcItem.top, item->rcItem.right,
                  item->rcItem.bottom, radius, radius);
        SelectObject(dc, previous_brush);
        SelectObject(dc, previous_pen);
        DeleteObject(pen);
    }
    RECT text_rect = item->rcItem;
    if (pressed) {
        text_rect.top += Scale(1);
        text_rect.left += Scale(1);
    }
    HFONT font = nullptr;
    HFONT inherited = reinterpret_cast<HFONT>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0));
    if (inherited != nullptr) {
        LOGFONTW metrics{};
        GetObjectW(inherited, sizeof(metrics), &metrics);
        metrics.lfWeight = FW_SEMIBOLD;
        font = CreateFontIndirectW(&metrics);
        SelectObject(dc, font);
    }
    DrawTextW(dc, text, -1, &text_rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    if (font != nullptr) {
        DeleteObject(SelectObject(dc, inherited));
    }

    SelectClipRgn(dc, nullptr);
    DeleteObject(shape);
}

// ------------------------------------------------------------------ the window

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
        case WM_DRAWITEM:
            PaintButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lparam));
            return TRUE;
        case WM_CTLCOLORSTATIC: {
            // Links are blue, the quieter lines are grey, everything sits on the
            // plain window colour.
            const HWND control = reinterpret_cast<HWND>(lparam);
            const int id = GetDlgCtrlID(control);
            const HDC dc = reinterpret_cast<HDC>(wparam);
            SetBkMode(dc, TRANSPARENT);
            if (id >= kIdLinkBase && id < kIdLinkBase + 3) {
                SetTextColor(dc, RGB(0, 102, 204));
            } else if (id == kIdVersion || id == kIdCredits || id == kIdStatus ||
                       id == kIdArch || id == kIdLicense) {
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

HWND StyledButton(HWND parent, const wchar_t* text, int id, bool accent) {
    HWND button = AddControl(parent, L"BUTTON", text,
                             BS_PUSHBUTTON | BS_OWNERDRAW | (accent ? BS_DEFPUSHBUTTON : 0),
                             id, Font(12, FW_NORMAL));
    SetWindowSubclass(button, ButtonProc, static_cast<UINT_PTR>(id), 0);
    return button;
}

void BuildWindow(HWND window) {
    const HFONT body = Font(12, FW_NORMAL);
    const HFONT heading = Font(12, FW_SEMIBOLD);
    const HFONT title = Font(20, FW_SEMIBOLD);

    // The title bar and the About half both wear the brand.
    SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(BrandIcon(32)));
    SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(BrandIcon(16)));

    HWND group = AddControl(window, L"BUTTON", L"General", BS_GROUPBOX, 0, heading);
    Place(group, 24, 20, 512, 204);
    HWND box = AddControl(window, L"BUTTON", L"Start LiyanaSekara when I sign in",
                          BS_AUTOCHECKBOX, kIdRunAtSignIn, body);
    Place(box, 48, 58, 464, 40);
    box = AddControl(window, L"BUTTON", L"Shift, Shift switches a single word to English",
                     BS_AUTOCHECKBOX, kIdDoubleTap, body);
    Place(box, 48, 104, 464, 40);
    box = AddControl(window, L"BUTTON", L"Ctrl+Alt+L switches the language",
                     BS_AUTOCHECKBOX, kIdCtrlAltL, body);
    Place(box, 48, 150, 464, 40);

    group = AddControl(window, L"BUTTON", L"Updates", BS_GROUPBOX, 0, heading);
    Place(group, 24, 240, 512, 208);
    box = AddControl(window, L"BUTTON", L"Check for updates when LiyanaSekara starts",
                     BS_AUTOCHECKBOX, kIdStartupCheck, body);
    Place(box, 48, 278, 464, 40);
    HWND button = StyledButton(window, L"Check for updates now", kIdCheck, true);
    Place(button, 48, 326, 260, 42);
    HWND status = AddControl(window, L"STATIC", L"", SS_LEFT, kIdStatus, body);
    Place(status, 48, 380, 464, 48);

    group = AddControl(window, L"BUTTON", L"About", BS_GROUPBOX, 0, heading);
    Place(group, 24, 464, 512, 398);
    // The mark itself, at the size the tray icon only dreams of.
    const HICON mark = BrandIcon(64);
    if (mark != nullptr) {
        HWND icon = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ICON, 0,
                                    0, 0, 0, window, nullptr, nullptr, nullptr);
        SendMessageW(icon, STM_SETICON, reinterpret_cast<WPARAM>(mark), 0);
        Place(icon, 48, 494, 64, 64);
    }
    // One text column, one left edge: everything under the mark starts at 128.
    HWND label = AddControl(window, L"STATIC", L"LiyanaSekara", SS_LEFT, 0, title);
    Place(label, 128, 492, 400, 36);
    std::wstring version = std::wstring(L"Version ") + host::Version();
    label = AddControl(window, L"STATIC", version.c_str(), SS_LEFT, kIdVersion, body);
    Place(label, 128, 534, 400, 26);
    label = AddControl(window, L"STATIC", L"Directed and vibecoded by Ashen Nethsara",
                       SS_LEFT, kIdCredits, body);
    Place(label, 128, 564, 400, 26);
    for (int i = 0; i < 3; ++i) {
        HWND link = AddControl(window, L"STATIC", kLinks[i].text, SS_NOTIFY | SS_LEFT,
                               kIdLinkBase + i, body);
        SetWindowSubclass(link, LinkProc, static_cast<UINT_PTR>(i + 1), 0);
        Place(link, 128, 598 + i * 28, 400, 26);
    }
    // Two paragraphs that wrap to three lines at 12pt; 72 logical pixels each.
    label = AddControl(window, L"STATIC", kArchitecture, SS_LEFT, kIdArch, body);
    Place(label, 48, 690, 464, 72);
    label = AddControl(window, L"STATIC", kLicenseLine, SS_LEFT, kIdLicense, body);
    Place(label, 48, 772, 464, 72);

    button = StyledButton(window, L"OK", kIdOk, true);
    Place(button, 316, 884, 108, 42);
    button = StyledButton(window, L"Cancel", kIdCancel, false);
    Place(button, 432, 884, 108, 42);

    const config::Config config = host::CurrentConfig();
    SendMessageW(GetDlgItem(window, kIdRunAtSignIn), BM_SETCHECK,
                 config.run_at_signin ? BST_CHECKED : BST_UNCHECKED, 0);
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

    // One scale for fonts and layout: the DPI, but never so large that the
    // window stops fitting the work area. Everything on screen is a multiple
    // of it, so the margins stay aligned at every size.
    const HDC screen = GetDC(nullptr);
    const int dpi = screen != nullptr ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen != nullptr) {
        ReleaseDC(nullptr, screen);
    }
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const double dpi_scale = static_cast<double>(dpi) / 96.0;
    const double fit_width = static_cast<double>(work.right - work.left - 48) / kLogicalWidth;
    const double fit_height = static_cast<double>(work.bottom - work.top - 48) / kLogicalHeight;
    double fit = dpi_scale;
    if (fit_width < fit) {
        fit = fit_width;
    }
    if (fit_height < fit) {
        fit = fit_height;
    }
    if (fit < 0.75) {
        fit = 0.75;  // below this the window stops reading; it still mostly fits
    }
    g_scale = fit;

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
    // kLogical sizes are client-area sizes; the frame and title bar are
    // added on top so the bottom button row is never clipped off screen.
    RECT frame{0, 0, Scale(kLogicalWidth), Scale(kLogicalHeight)};
    AdjustWindowRect(&frame, WS_OVERLAPPEDWINDOW & ~(WS_MAXIMIZEBOX | WS_THICKFRAME),
                     FALSE);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;
    const int x = work.left + (work.right - work.left - width) / 2;
    const int y = work.top + (work.bottom - work.top - height) / 3;
    g_window = CreateWindowExW(
        WS_EX_APPWINDOW, kClassName, L"LiyanaSekara Settings",
        WS_OVERLAPPEDWINDOW & ~(WS_MAXIMIZEBOX | WS_THICKFRAME), x, y, width, height,
        nullptr, nullptr, nullptr, nullptr);
    if (g_window == nullptr) {
        return;
    }
    BuildWindow(g_window);
    ShowWindow(g_window, SW_SHOW);
    UpdateWindow(g_window);
}

bool HandleMessage(MSG* message) {
    // IsDialogMessage gives the window its Tab order, Enter on the default
    // button, and Escape to cancel, none of which a plain window gets.
    return g_window != nullptr && IsDialogMessageW(g_window, message);
}

void OnCheckResult(const wchar_t* status) {
    SetStatus(status);
}

bool Open() {
    return g_window != nullptr;
}

}  // namespace liyanasekara::settings
