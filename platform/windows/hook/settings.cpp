#include "settings.h"

#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>

#include <string>
#include <vector>

#include "config.h"
#include "host.h"

namespace liyanasekara::settings {
namespace {

constexpr wchar_t kClassName[] = L"LiyanaSekaraSettings";

// The window is laid out in logical 96-dpi units, and everything - spacing and
// fonts together - is multiplied by one factor that fits the window to the
// work area, so it never runs off the screen and never misaligns.
constexpr int kLogicalWidth = 640;
constexpr int kLogicalHeight = 470;
constexpr int kSidebar = 170;   // the navigation column, down the left edge
constexpr int kContentX = 194;  // where page content starts, right of the nav
constexpr int kContentW = 422;  // ...and how wide it runs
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
constexpr int kIdLicenseSummary = 12;
constexpr int kIdLicenseTitle = 13;
constexpr int kIdLicenseEdit = 14;
constexpr int kIdModePhonetic = 15;
constexpr int kIdModeLegacy = 16;
constexpr int kIdTheme = 17;
constexpr int kIdKeymapEdit = 18;
constexpr int kIdLinkBase = 100;  // + index
constexpr int kIdNavBase = 200;   // + pane index

// The owner-drawn check rows, by id: g_checked[id - kIdStartupCheck] holds the
// state of each, and everything between the two constants below is one.
constexpr int kIdCheckRowLast = kIdTheme;
constexpr int kCheckedRows = kIdCheckRowLast - kIdStartupCheck + 1;

// The five pages behind the navigation column.
constexpr int kPaneGeneral = 0;
constexpr int kPaneKeymap = 1;
constexpr int kPaneUpdates = 2;
constexpr int kPaneAbout = 3;
constexpr int kPaneLicense = 4;
constexpr int kPaneCount = 5;
int g_active_pane = kPaneGeneral;

struct Link {
    const wchar_t* text;
    const wchar_t* url;
};

constexpr Link kLinks[] = {
    {L"GitHub: github.com/AshenNethsara", L"https://github.com/AshenNethsara"},
    {L"LinkedIn: Ashen Nethsara", L"https://www.linkedin.com/in/ashennethsara/"},
    {L"Project: github.com/harishoke/liyanasekara",
     L"https://github.com/harishoke/liyanasekara"},
};

constexpr wchar_t kArchitecture[] =
    L"A keyboard hook turns Singlish into Sinhala Unicode through a Rust engine, "
    L"re-rendering the word as you type.";

constexpr wchar_t kLicenseSummary[] =
    L"Free for personal and noncommercial use. Commercial use requires written "
    L"permission from Ashen Nethsara.";

// The full PolyForm Noncommercial 1.0.0 text, embedded so the License page is
// complete even on a machine that never sees the repository's LICENSE file.
// The repository copy is markdown; this is the same text as plain prose, with
// the copyright notice and the section names as ruled headings. ASCII only:
// the compiler reads the source in the system code page, and a Unicode rule
// character here would surface as mojibake on some machines.
constexpr wchar_t kLicenseText[] =
    L"Copyright (c) 2026 Ashen Nethsara\r\n\r\n"
    L"Required Notice: Copyright (c) 2026 Ashen Nethsara "
    L"(https://github.com/AshenNethsara)\r\n\r\n"
    L"PolyForm Noncommercial License 1.0.0\r\n\r\n"
    L"https://polyformproject.org/licenses/noncommercial/1.0.0\r\n\r\n"
    L"ACCEPTANCE\r\n"
    L"---------\r\n\r\n"
    L"In order to get any license under these terms, you must agree to them as both "
    L"strict obligations and conditions to all your licenses.\r\n\r\n"
    L"COPYRIGHT LICENSE\r\n"
    L"----------------\r\n\r\n"
    L"The licensor grants you a copyright license for the software to do everything you "
    L"might do with the software that would otherwise infringe the licensor's copyright "
    L"in it for any permitted purpose.  However, you may only distribute the software "
    L"according to Distribution License and make changes or new works based on the "
    L"software according to Changes and New Works License.\r\n\r\n"
    L"DISTRIBUTION LICENSE\r\n"
    L"--------------------\r\n\r\n"
    L"The licensor grants you an additional copyright license to distribute copies of "
    L"the software.  Your license to distribute covers distributing the software with "
    L"changes and new works permitted by Changes and New Works License.\r\n\r\n"
    L"NOTICES\r\n"
    L"-------\r\n\r\n"
    L"You must ensure that anyone who gets a copy of any part of the software from you "
    L"also gets a copy of these terms or the URL for them above, as well as copies of any "
    L"plain-text lines beginning with Required Notice: that the licensor provided with "
    L"the software.  For example:\r\n\r\n"
    L"    Required Notice: Copyright Yoyodyne, Inc. (http://example.com)\r\n\r\n"
    L"CHANGES AND NEW WORKS LICENSE\r\n"
    L"-----------------------------\r\n\r\n"
    L"The licensor grants you an additional copyright license to make changes and new "
    L"works based on the software for any permitted purpose.\r\n\r\n"
    L"PATENT LICENSE\r\n"
    L"--------------\r\n\r\n"
    L"The licensor grants you a patent license for the software that covers patent claims "
    L"the licensor can license, or becomes able to license, that you would infringe by "
    L"using the software.\r\n\r\n"
    L"NONCOMMERCIAL PURPOSES\r\n"
    L"----------------------\r\n\r\n"
    L"Any noncommercial purpose is a permitted purpose.\r\n\r\n"
    L"PERSONAL USES\r\n"
    L"-------------\r\n\r\n"
    L"Personal use for research, experiment, and testing for the benefit of public "
    L"knowledge, personal study, private entertainment, hobby projects, amateur pursuits, "
    L"or religious observance, without any anticipated commercial application, is use for "
    L"a permitted purpose.\r\n\r\n"
    L"NONCOMMERCIAL ORGANIZATIONS\r\n"
    L"--------------------------\r\n\r\n"
    L"Use by any charitable organization, educational institution, public research "
    L"organization, public safety or health organization, environmental protection "
    L"organization, or government institution is use for a permitted purpose regardless "
    L"of the source of funding or obligations resulting from the funding.\r\n\r\n"
    L"FAIR USE\r\n"
    L"--------\r\n\r\n"
    L"You may have \"fair use\" rights for the software under the law. These terms do not "
    L"limit them.\r\n\r\n"
    L"NO OTHER RIGHTS\r\n"
    L"---------------\r\n\r\n"
    L"These terms do not allow you to sublicense or transfer any of your licenses to "
    L"anyone else, or prevent the licensor from granting licenses to anyone else.  These "
    L"terms do not imply any other licenses.\r\n\r\n"
    L"PATENT DEFENSE\r\n"
    L"--------------\r\n\r\n"
    L"If you make any written claim that the software infringes or contributes to "
    L"infringement of any patent, your patent license for the software granted under these "
    L"terms ends immediately. If your company makes such a claim, your patent license "
    L"ends immediately for work on behalf of your company.\r\n\r\n"
    L"VIOLATIONS\r\n"
    L"----------\r\n\r\n"
    L"The first time you are notified in writing that you have violated any of these "
    L"terms, or done anything with the software not covered by your licenses, your "
    L"licenses can nonetheless continue if you come into full compliance with these "
    L"terms, and take practical steps to correct past violations, within 32 days of "
    L"receiving notice.  Otherwise, all your licenses end immediately.\r\n\r\n"
    L"NO LIABILITY\r\n"
    L"-----------\r\n\r\n"
    L"As far as the law allows, the software comes as is, without any warranty or "
    L"condition, and the licensor will not be liable to you for any damages arising out "
    L"of these terms or the use or nature of the software, under any kind of legal "
    L"claim.\r\n\r\n"
    L"DEFINITIONS\r\n"
    L"-----------\r\n\r\n"
    L"The licensor is the individual or entity offering these terms, and the software is "
    L"the software the licensor makes available under these terms.\r\n\r\n"
    L"You refers to the individual or entity agreeing to these terms.\r\n\r\n"
    L"Your company is any legal entity, sole proprietorship, or other kind of "
    L"organization that you work for, plus all organizations that have control over, are "
    L"under the control of, or are under common control with that organization.  Control "
    L"means ownership of substantially all the assets of an entity, or the power to "
    L"direct its management and policies by vote, contract, or otherwise.  Control can "
    L"be direct or indirect.\r\n\r\n"
    L"Your licenses are all the licenses granted to you for the software under these "
    L"terms.\r\n\r\n"
    L"Use means anything you do with the software requiring one of your licenses.\r\n";

// The phonetic keymap, as the Keymap page shows it. The engine's own tables
// are the source of truth; this is the same scheme written out for a human,
// and the fixture suite in the Rust workspace keeps the mappings honest.
constexpr wchar_t kKeymapText[] =
    L"Type Singlish; the word in progress shows as Sinhala and settles when a\r\n"
    L"space or any punctuation ends it. Backspace takes back one typed key.\r\n"
    L"\r\n"
    L"Vowels - at the start of a word\r\n"
    L"  a = \u0D85    aa = \u0D86    A or ae = \u0D87    Aa, AA or aee = \u0D88\r\n"
    L"  i = \u0D89    ii = \u0D8A     u = \u0D8B      uu = \u0D8C\r\n"
    L"  R = \u0D8D    Ru = \u0D8E\r\n"
    L"  e = \u0D91    ee = \u0D92     ai = \u0D93\r\n"
    L"  o = \u0D94    oo = \u0D95     au or ou = \u0D96\r\n"
    L"\r\n"
    L"Vowel signs - after a consonant (examples with k)\r\n"
    L"  ka = \u0D9A      kaa = \u0D9A\u0DCF\r\n"
    L"  kA or kae = \u0D9A\u0DD0     kAa or kAA = \u0D9A\u0DD1\r\n"
    L"  ki = \u0D9A\u0DD2     kii = \u0D9A\u0DD3     ku = \u0D9A\u0DD4     kuu = \u0D9A\u0DD5\r\n"
    L"  kru = \u0D9A\u0DD8    kruu = \u0D9A\u0DF2\r\n"
    L"  ke = \u0D9A\u0DD9     kee = \u0D9A\u0DDA     kai = \u0D9A\u0DDB\r\n"
    L"  ko = \u0D9A\u0DDC     koo = \u0D9A\u0DDD     kau or kou = \u0D9A\u0DDE\r\n"
    L"\r\n"
    L"Consonants - a bare key is the dead form, e.g. k = \u0D9A\u0DCA\r\n"
    L"  k = \u0D9A      kh = \u0D9B     g = \u0D9C      gh = \u0D9D     X = \u0D9E\r\n"
    L"  ch = \u0DA0     chh = \u0DA1    j = \u0DA2      jh = \u0DA3\r\n"
    L"  t = \u0DA7      T = \u0DA8      d = \u0DA9      D = \u0DAA     N = \u0DAB\r\n"
    L"  th = \u0DAD     thh = \u0DAE    dh = \u0DAF     dhh = \u0DB0    q = \u0DAF\r\n"
    L"  n = \u0DB1      p = \u0DB4      ph = \u0DB5     b = \u0DB6      bh = \u0DB7\r\n"
    L"  m = \u0DB8      y = \u0DBA      r = \u0DBB      l = \u0DBD     L = \u0DC5\r\n"
    L"  v, w = \u0DC0   s = \u0DC3      h = \u0DC4      f = \u0DA6\r\n"
    L"  sh = \u0DC1     Sh, S = \u0DC2   B = \u0DB9\r\n"
    L"\r\n"
    L"Sanyaka (bandi akuru) - add the vowel after\r\n"
    L"  zk = \u0DA4      zg = \u0D9F      zj = \u0DA6      zd = \u0DAC\r\n"
    L"  zdh, zq = \u0DB3\r\n"
    L"  zka = \u0DA4      zga = \u0D9F      zdha = \u0DB3\r\n"
    L"\r\n"
    L"Conjuncts - r or y after a dead consonant\r\n"
    L"  kr = \u0D9A\u0DCA\u200D\u0DBB (rakaransaya)    kri = \u0D9A\u0DCA\u200D\u0DBB\u0DD2\r\n"
    L"  ky = \u0D9A\u0DCA\u200D\u0DBA (yansaya)\r\n"
    L"\r\n"
    L"Marks - after a vowel\r\n"
    L"  x, zn = \u0D82 (anusvara)    kax, kazn = \u0D9A\u0D82\r\n"
    L"  H = \u0D83 (visarga)         kaH = \u0D9A\u0D83\r\n"
    L"\r\n"
    L"Examples\r\n"
    L"  ayubowan = \u0D85\u0DBA\u0DD4\u0DB6\u0DDC\u0DC0\u0DB1\u0DCA\r\n"
    L"  shrii = \u0DC1\u0DCA\u200D\u0DBB\u0DD3    gazga = \u0D9C\u0D9F    aithihaasika = \u0D93\u0DAD\u0DD2\u0DC4\u0DCF\u0DC3\u0DD2\u0D9A";

int Scale(int logical) {
    return static_cast<int>(logical * g_scale + 0.5);
}

// ---------------------------------------------------------------- the palette

// Two full colour schemes; the window picks one when it opens, following the
// system's app mode, and every paint call reads from the active one. That is
// the whole of dark mode: one palette and no second code path.
struct Palette {
    COLORREF page;            // the content background
    COLORREF sidebar;         // the navigation column
    COLORREF ink;             // primary text
    COLORREF grey;            // secondary text
    COLORREF link;            // the underlined links
    COLORREF separator;       // hairlines
    COLORREF nav_active;      // the selected navigation pill fill
    COLORREF nav_active_text; //
    COLORREF nav_hover;       // an idle navigation item under the mouse
    COLORREF btn_fill;        // secondary buttons
    COLORREF btn_hover;
    COLORREF btn_border;
    COLORREF edit_bg;         // the recessed license box
};

constexpr Palette kLight{
    RGB(255, 255, 255), RGB(248, 249, 250), RGB(28, 28, 30), RGB(110, 110, 115),
    RGB(0, 102, 204),   RGB(229, 229, 234), RGB(230, 231, 253), RGB(79, 70, 229),
    RGB(238, 238, 240), RGB(240, 240, 240), RGB(224, 224, 224), RGB(198, 198, 198),
    RGB(248, 249, 250),
};

constexpr Palette kDark{
    RGB(32, 32, 36),   RGB(24, 24, 28),   RGB(240, 240, 245), RGB(159, 159, 164),
    RGB(122, 162, 247), RGB(56, 56, 62),  RGB(48, 48, 56),   RGB(159, 168, 255),
    RGB(40, 40, 46),   RGB(43, 43, 50),   RGB(52, 52, 60),   RGB(74, 74, 82),
    RGB(24, 24, 28),
};

const Palette* g_palette = &kLight;

COLORREF Ink() {
    return g_palette->ink;
}
COLORREF Grey() {
    return g_palette->grey;
}

// The title bar joins the scheme; the attribute id moved from 19 to 20 between
// builds, so try both rather than hard-coding one moment in Windows history.
void DarkTitleBar(HWND window) {
    HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    if (dwm == nullptr) {
        return;
    }
    using Fn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
    const Fn set = reinterpret_cast<Fn>(GetProcAddress(dwm, "DwmSetWindowAttribute"));
    if (set != nullptr) {
        const BOOL yes = TRUE;
        if (FAILED(set(window, 20, &yes, sizeof(yes)))) {
            set(window, 19, &yes, sizeof(yes));
        }
    }
}

// Themed standard controls (checkboxes, the license edit) have a dark variant
// behind "DarkMode_" class themes; uxtheme's entry point for enabling them is
// an ordinal, so it is loaded by number, not name.
void PreferDarkTheming() {
    HMODULE uxtheme = LoadLibraryW(L"uxtheme.dll");
    if (uxtheme == nullptr) {
        return;
    }
    using Fn = void(WINAPI*)(int);
    const Fn prefer = reinterpret_cast<Fn>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    if (prefer != nullptr) {
        prefer(1);  // AllowDark
    }
}

void ThemeControl(HWND control, const wchar_t* class_theme) {
    HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (uxtheme == nullptr) {
        uxtheme = LoadLibraryW(L"uxtheme.dll");
    }
    if (uxtheme == nullptr) {
        return;
    }
    using Fn = HRESULT(WINAPI*)(HWND, LPCWSTR, LPCWSTR);
    const Fn set = reinterpret_cast<Fn>(GetProcAddress(uxtheme, "SetWindowTheme"));
    if (set != nullptr) {
        set(control, class_theme, nullptr);
    }
}

// ------------------------------------------------------------------- plumbing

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

HFONT FontFace(int points, int weight, const wchar_t* face);

HFONT Font(int points, int weight) {
    return FontFace(points, weight, nullptr);
}

HFONT FontFace(int points, int weight, const wchar_t* face) {
    // Points, not pixels: CreateFontW's height is in pixels, and a point is
    // 96/72 of a pixel at 100%. Getting this wrong is why the window read
    // small no matter what size was asked for.
    const int pixels = static_cast<int>(points * 4.0 / 3.0 * g_scale + 0.5);
    // The keymap needs real Sinhala glyphs; the face that carries them ships
    // with Windows, and every other page uses the modern UI face.
    const wchar_t* wanted =
        face != nullptr ? face : ModernFace(L"Segoe UI Variable Text", L"Segoe UI");
    return CreateFontW(-pixels, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, wanted);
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

// ---------------------------------------------------------------- styled chrome

// Owner-drawn buttons in the Windows 11 shape: a filled round-rect, no classic
// 3D frame. The accent ones carry the brand gradient, the plain one sits in
// grey; hover and press are drawn from the same palette.
constexpr COLORREF kPink = RGB(243, 92, 131);
constexpr COLORREF kPurple = RGB(147, 92, 255);
constexpr COLORREF kBlue = RGB(1, 174, 254);
constexpr COLORREF INDIGO = RGB(99, 102, 241);
constexpr COLORREF INDIGO_D = RGB(79, 70, 229);

COLORREF Lerp(COLORREF a, COLORREF b, double t) {
    return RGB(static_cast<int>(GetRValue(a) + (GetRValue(b) - GetRValue(a)) * t),
               static_cast<int>(GetGValue(a) + (GetGValue(b) - GetGValue(a)) * t),
               static_cast<int>(GetBValue(a) + (GetBValue(b) - GetBValue(a)) * t));
}

bool g_hover[kPaneCount] = {};       // navigation items
bool g_hover_ok = false;
bool g_hover_cancel = false;
bool g_hover_check = false;

// BS_OWNERDRAW replaces BS_AUTOCHECKBOX in the style word, so the button stops
// being a checkbox and keeps no check state of its own. The ids are
// kIdStartupCheck..kIdCheckRowLast and this array is that state.
bool g_checked[kCheckedRows] = {};

// One check row flips. The typing-mode pair is a radio: ticking either clears
// the other, so exactly one mode is ever selected.
void FlipCheckRow(int id) {
    if (id == kIdModePhonetic || id == kIdModeLegacy) {
        g_checked[kIdModePhonetic - kIdStartupCheck] = id == kIdModePhonetic;
        g_checked[kIdModeLegacy - kIdStartupCheck] = id == kIdModeLegacy;
        return;
    }
    const int index = id - kIdStartupCheck;
    if (index >= 0 && index < kCheckedRows) {
        g_checked[index] = !g_checked[index];
    }
}

bool* HoverFor(int id) {
    switch (id) {
        case kIdOk: return &g_hover_ok;
        case kIdCancel: return &g_hover_cancel;
        case kIdCheck: return &g_hover_check;
        default:
            if (id >= kIdNavBase && id < kIdNavBase + kPaneCount) {
                return &g_hover[id - kIdNavBase];
            }
            return nullptr;
    }
}

bool IsAccent(int id) {
    return id == kIdOk || id == kIdCheck;
}

bool IsCheckbox(int id) {
    return id >= kIdStartupCheck && id <= kIdCheckRowLast;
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

// A check row answers the mouse the moment the button goes down: the state
// flips and paints right there. The button's own click fires on release, and
// every second rapid press arrives as a double-click message the button may
// treat differently - both reasons a fast toggler saw presses land late or
// not at all. The press is handled here and the button never sees it, so it
// never fires a second toggle; the keyboard keeps its click path.
LRESULT CALLBACK CheckboxProc(HWND box, UINT message, WPARAM wparam, LPARAM lparam,
                               UINT_PTR id, DWORD_PTR) {
    if (message == WM_LBUTTONDOWN || message == WM_LBUTTONDBLCLK) {
        SetFocus(box);
        FlipCheckRow(static_cast<int>(id));
        InvalidateRect(box, nullptr, FALSE);
        UpdateWindow(box);
        return 0;
    }
    if (message == WM_KEYDOWN || message == WM_KEYUP) {
        const LRESULT result = DefSubclassProc(box, message, wparam, lparam);
        UpdateWindow(box);
        return result;
    }
    return DefSubclassProc(box, message, wparam, lparam);
}

// Checkboxes are ours too: the exe has no manifest, so there are no visual
// styles to ask for a dark variant, and a native box would stay white in both
// themes. A rounded square, brand fill when checked, the label to the right.
// Drawn into a bitmap first and copied once: painting straight to the screen
// erases and redraws the whole row on every toggle, which reads as lag.
void PaintCheckbox(const DRAWITEMSTRUCT* item) {
    const int width = item->rcItem.right - item->rcItem.left;
    const int height = item->rcItem.bottom - item->rcItem.top;
    if (width <= 0 || height <= 0) {
        return;
    }
    const int id = item->CtlID;
    const bool checked = IsCheckbox(id) && g_checked[id - kIdStartupCheck];
    const bool pressed = (item->itemState & ODS_SELECTED) != 0;

    HDC screen = item->hDC;
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP buffer = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ previous_buffer = SelectObject(dc, buffer);
    HGDIOBJ previous_font =
        SelectObject(dc, reinterpret_cast<HGDIOBJ>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0)));

    RECT rc{0, 0, width, height};
    HBRUSH bg = CreateSolidBrush(g_palette->page);
    FillRect(dc, &rc, bg);
    DeleteObject(bg);

    const int size = Scale(20);
    const int top = (height - size) / 2;
    RECT box{0, top, size, top + size};

    // Solid brand fill when on, an empty box when off, and a press tints the
    // box the moment the mouse goes down - the click reads as instant, and the
    // state is visible from across the room without a glyph in sight.
    const COLORREF fill_color = checked ? (pressed ? INDIGO_D : INDIGO)
                                         : (pressed ? Lerp(INDIGO, g_palette->page, 0.8)
                                                    : g_palette->page);
    const COLORREF border_color =
        checked ? (pressed ? INDIGO_D : INDIGO) : (pressed ? INDIGO : g_palette->btn_border);
    HBRUSH fill = CreateSolidBrush(fill_color);
    HPEN border = CreatePen(PS_SOLID, Scale(1), border_color);
    HGDIOBJ previous_brush = SelectObject(dc, fill);
    HGDIOBJ previous_pen = SelectObject(dc, border);
    const int radius = Scale(5);
    RoundRect(dc, box.left, box.top, box.right, box.bottom, radius, radius);
    SelectObject(dc, previous_brush);
    SelectObject(dc, previous_pen);
    DeleteObject(fill);
    DeleteObject(border);

    wchar_t text[128] = {};
    GetWindowTextW(item->hwndItem, text, 128);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, g_palette->ink);
    RECT label = rc;
    label.left = size + Scale(12);
    DrawTextW(dc, text, -1, &label, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    BitBlt(screen, item->rcItem.left, item->rcItem.top, width, height, dc, 0, 0, SRCCOPY);
    SelectObject(dc, previous_font);
    SelectObject(dc, previous_buffer);
    DeleteObject(buffer);
    DeleteDC(dc);
}

void PaintButton(const DRAWITEMSTRUCT* item) {
    if (IsCheckbox(item->CtlID)) {
        PaintCheckbox(item);
        return;
    }
    const int id = item->CtlID;
    const int width = item->rcItem.right - item->rcItem.left;
    const int height = item->rcItem.bottom - item->rcItem.top;
    if (width <= 0 || height <= 0) {
        return;
    }
    const bool nav = id >= kIdNavBase && id < kIdNavBase + kPaneCount;
    const int radius = nav ? Scale(6) : height / 2;

    // One buffer, one copy: strips drawn straight to the screen flicker on
    // every hover and press.
    HDC screen = item->hDC;
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP buffer = CreateCompatibleBitmap(screen, width, height);
    HGDIOBJ previous_buffer = SelectObject(dc, buffer);
    HGDIOBJ previous_font =
        SelectObject(dc, reinterpret_cast<HGDIOBJ>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0)));

    // Whatever shows through the rounded corners is the surface beneath.
    RECT rc{0, 0, width, height};
    HBRUSH beneath = CreateSolidBrush(nav ? g_palette->sidebar : g_palette->page);
    FillRect(dc, &rc, beneath);
    DeleteObject(beneath);

    HRGN shape = CreateRoundRectRgn(0, 0, width, height, radius, radius);
    SelectClipRgn(dc, shape);

    const bool pressed = (item->itemState & ODS_SELECTED) != 0;
    const bool disabled = (item->itemState & ODS_DISABLED) != 0;
    const bool hovered = HoverFor(id) != nullptr && *HoverFor(id);

    if (nav) {
        // A navigation item: quiet by default, a tinted pill when selected.
        const bool active = id - kIdNavBase == g_active_pane;
        HBRUSH brush = CreateSolidBrush(active ? g_palette->nav_active
                                               : (hovered ? g_palette->nav_hover
                                                          : g_palette->sidebar));
        FillRect(dc, &rc, brush);
        DeleteObject(brush);
        wchar_t text[32] = {};
        GetWindowTextW(item->hwndItem, text, 32);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, active ? g_palette->nav_active_text : g_palette->ink);
        HFONT semibold = nullptr;
        HFONT inherited =
            reinterpret_cast<HFONT>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0));
        if (inherited != nullptr) {
            LOGFONTW metrics{};
            GetObjectW(inherited, sizeof(metrics), &metrics);
            metrics.lfWeight = active ? FW_SEMIBOLD : FW_NORMAL;
            semibold = CreateFontIndirectW(&metrics);
            SelectObject(dc, semibold);
        }
        rc.left = Scale(16);
        DrawTextW(dc, text, -1, &rc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (semibold != nullptr) {
            DeleteObject(SelectObject(dc, inherited));
        }
    } else {
        for (int x = 0; x < width; ++x) {
            COLORREF color;
            if (disabled) {
                color = Lerp(g_palette->btn_fill, g_palette->page, 0.5);
            } else if (IsAccent(id)) {
                const double t = static_cast<double>(x) / static_cast<double>(width - 1);
                color = t < 0.5 ? Lerp(kPink, kPurple, t * 2)
                                : Lerp(kPurple, kBlue, (t - 0.5) * 2);
                if (hovered != pressed) {
                    color = Lerp(color, RGB(255, 255, 255), pressed ? 0.28 : 0.12);
                }
            } else {
                color = hovered ? g_palette->btn_hover : g_palette->btn_fill;
            }
            HBRUSH strip_brush = CreateSolidBrush(color);
            RECT strip{x, 0, x + 1, height};
            FillRect(dc, &strip, strip_brush);
            DeleteObject(strip_brush);
        }

        wchar_t text[64] = {};
        GetWindowTextW(item->hwndItem, text, 64);
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, disabled ? g_palette->grey
                                  : (IsAccent(id) ? RGB(255, 255, 255) : g_palette->ink));
        // A grey button needs an outline to exist against the page; the accent
        // ones are their own shape.
        if (!IsAccent(id)) {
            HPEN pen = CreatePen(PS_SOLID, Scale(1),
                                 disabled ? g_palette->separator : g_palette->btn_border);
            HGDIOBJ previous_pen = SelectObject(dc, pen);
            HGDIOBJ previous_brush = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, 0, 0, width, height, radius, radius);
            SelectObject(dc, previous_brush);
            SelectObject(dc, previous_pen);
            DeleteObject(pen);
        }
        RECT text_rect = rc;
        if (pressed) {
            text_rect.top += Scale(1);
            text_rect.left += Scale(1);
        }
        HFONT semibold = nullptr;
        HFONT inherited =
            reinterpret_cast<HFONT>(SendMessageW(item->hwndItem, WM_GETFONT, 0, 0));
        if (inherited != nullptr) {
            LOGFONTW metrics{};
            GetObjectW(inherited, sizeof(metrics), &metrics);
            metrics.lfWeight = FW_SEMIBOLD;
            semibold = CreateFontIndirectW(&metrics);
            SelectObject(dc, semibold);
        }
        DrawTextW(dc, text, -1, &text_rect,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (semibold != nullptr) {
            DeleteObject(SelectObject(dc, inherited));
        }
    }

    SelectClipRgn(dc, nullptr);
    DeleteObject(shape);
    BitBlt(screen, item->rcItem.left, item->rcItem.top, width, height, dc, 0, 0, SRCCOPY);
    SelectObject(dc, previous_font);
    SelectObject(dc, previous_buffer);
    DeleteObject(buffer);
    DeleteDC(dc);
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
    config.run_at_signin = g_checked[kIdRunAtSignIn - kIdStartupCheck];
    config.startup_check = g_checked[kIdStartupCheck - kIdStartupCheck];
    config.double_tap_shift = g_checked[kIdDoubleTap - kIdStartupCheck];
    config.ctrl_alt_l = g_checked[kIdCtrlAltL - kIdStartupCheck];
    config.mode =
        g_checked[kIdModeLegacy - kIdStartupCheck] ? config::kModeLegacy : config::kModePhonetic;
    config.theme =
        g_checked[kIdTheme - kIdStartupCheck] ? config::kThemeDark : config::kThemeSystem;
    return config;
}

// The brushes WM_CTLCOLOR hands back and WM_ERASEBKGND paints with; one pair
// per window lifetime, following the palette that was active when it opened.
HBRUSH g_page_brush = nullptr;
HBRUSH g_sidebar_brush = nullptr;
HBRUSH g_edit_brush = nullptr;

void EnsureBrushes() {
    if (g_page_brush == nullptr) {
        g_page_brush = CreateSolidBrush(g_palette->page);
        g_sidebar_brush = CreateSolidBrush(g_palette->sidebar);
        g_edit_brush = CreateSolidBrush(g_palette->edit_bg);
    }
}

// Shows one page of the content and hides the rest; the navigation pill
// follows g_active_pane.
std::vector<HWND> g_panes[kPaneCount];

void SwitchPane(int pane) {
    g_active_pane = pane;
    for (int i = 0; i < kPaneCount; ++i) {
        const int show = i == pane ? SW_SHOW : SW_HIDE;
        for (HWND control : g_panes[i]) {
            ShowWindow(control, show);
        }
    }
    for (int i = 0; i < kPaneCount; ++i) {
        InvalidateRect(GetDlgItem(g_window, kIdNavBase + i), nullptr, FALSE);
        UpdateWindow(GetDlgItem(g_window, kIdNavBase + i));
    }
    UpdateWindow(g_window);
}

LRESULT CALLBACK SettingsProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
        case WM_COMMAND:
            if (HIWORD(wparam) == BN_CLICKED || HIWORD(wparam) == STN_CLICKED) {
                const int id = LOWORD(wparam);
                // STN_CLICKED is 0, the same value as BN_CLICKED, so a static
                // link arrives here too - this branch is the only click path.
                if (id >= kIdLinkBase && id < kIdLinkBase + 3) {
                    const int index = id - kIdLinkBase;
                    ShellExecuteW(window, L"open", kLinks[index].url, nullptr, nullptr,
                                  SW_SHOWNORMAL);
                    return 0;
                }
                if (id >= kIdNavBase && id < kIdNavBase + kPaneCount) {
                    SwitchPane(id - kIdNavBase);
                    return 0;
                }
                if (id >= kIdStartupCheck && id <= kIdCheckRowLast) {
                    // The owner-drawn check row owns its own state. The two
                    // typing-mode rows are a radio pair: ticking one unticks
                    // the other.
                    FlipCheckRow(id);
                    InvalidateRect(window, nullptr, FALSE);
                    return 0;
                }
                switch (id) {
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
                        break;
                }
            }
            break;
        case WM_DRAWITEM:
            PaintButton(reinterpret_cast<const DRAWITEMSTRUCT*>(lparam));
            return TRUE;
        case WM_ERASEBKGND: {
            // The sidebar and the page are the window's own two surfaces.
            EnsureBrushes();
            RECT client{};
            GetClientRect(window, &client);
            RECT sidebar_rect = client;
            sidebar_rect.right = Scale(kSidebar);
            FillRect(reinterpret_cast<HDC>(wparam), &sidebar_rect, g_sidebar_brush);
            RECT page_rect = client;
            page_rect.left = Scale(kSidebar);
            FillRect(reinterpret_cast<HDC>(wparam), &page_rect, g_page_brush);
            return 1;
        }
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            HDC dc = BeginPaint(window, &paint);
            EnsureBrushes();
            HPEN pen = CreatePen(PS_SOLID, 1, g_palette->separator);
            HGDIOBJ previous = SelectObject(dc, pen);
            // under the brand, inside the sidebar
            MoveToEx(dc, 0, Scale(130), nullptr);
            LineTo(dc, Scale(kSidebar), Scale(130));
            // above the OK / Cancel row, across the page
            MoveToEx(dc, Scale(kSidebar), Scale(406), nullptr);
            LineTo(dc, paint.rcPaint.right, Scale(406));
            SelectObject(dc, previous);
            DeleteObject(pen);
            EndPaint(window, &paint);
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            const HWND control = reinterpret_cast<HWND>(lparam);
            const int id = GetDlgCtrlID(control);
            const HDC dc = reinterpret_cast<HDC>(wparam);
            EnsureBrushes();
            // An edit must erase with its background as it scrolls; transparent
            // mode there smears every line it draws. Statics are fine with it.
            if (id == kIdLicenseEdit || id == kIdKeymapEdit) {
                SetBkColor(dc, g_palette->edit_bg);
                SetTextColor(dc, g_palette->ink);
                return reinterpret_cast<LRESULT>(g_edit_brush);
            }
            SetBkMode(dc, TRANSPARENT);
            if (id >= kIdLinkBase && id < kIdLinkBase + 3) {
                SetTextColor(dc, g_palette->link);
            } else if (id == kIdVersion || id == kIdStatus || id == kIdArch ||
                       id == kIdLicenseSummary || id == kIdLicenseTitle) {
                SetTextColor(dc, Grey());
            } else {
                SetTextColor(dc, Ink());
            }
            // The version line sits in the sidebar, everything else on the page.
            const HBRUSH brush = id == kIdVersion ? g_sidebar_brush : g_page_brush;
            if (id == kIdVersion) {
                SetBkColor(dc, g_palette->sidebar);
            } else {
                SetBkColor(dc, g_palette->page);
            }
            return reinterpret_cast<LRESULT>(brush);
        }
        case WM_CTLCOLOREDIT: {
            EnsureBrushes();
            const HDC dc = reinterpret_cast<HDC>(wparam);
            SetBkColor(dc, g_palette->edit_bg);
            SetTextColor(dc, g_palette->ink);
            return reinterpret_cast<LRESULT>(g_edit_brush);
        }
        case WM_DESTROY:
            // The brushes belong to the palette this window opened with; the
            // next window re-reads the theme and builds its own.
            if (g_page_brush != nullptr) {
                DeleteObject(g_page_brush);
                g_page_brush = nullptr;
            }
            if (g_sidebar_brush != nullptr) {
                DeleteObject(g_sidebar_brush);
                g_sidebar_brush = nullptr;
            }
            if (g_edit_brush != nullptr) {
                DeleteObject(g_edit_brush);
                g_edit_brush = nullptr;
            }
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
    const config::Config config = host::CurrentConfig();
    const bool dark = config::DarkWanted(config);
    g_palette = dark ? &kDark : &kLight;
    if (dark) {
        PreferDarkTheming();
        DarkTitleBar(window);
    }
    EnsureBrushes();

    const HFONT body = Font(12, FW_NORMAL);
    const HFONT title = Font(20, FW_SEMIBOLD);

    // The title bar and the sidebar both wear the brand.
    SendMessageW(window, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(BrandIcon(32)));
    SendMessageW(window, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(BrandIcon(16)));

    // ------------------------------------------------------------- sidebar
    const HICON mark = BrandIcon(44);
    if (mark != nullptr) {
        HWND icon = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ICON, 0,
                                    0, 0, 0, window, nullptr, nullptr, nullptr);
        SendMessageW(icon, STM_SETICON, reinterpret_cast<WPARAM>(mark), 0);
        Place(icon, 20, 46, 44, 44);
    }
    // The name gets its own full-width line: beside the mark there is no room
    // for it, and it clipped.
    HWND label = AddControl(window, L"STATIC", L"LiyanaSekara", SS_LEFT, 0,
                            Font(12, FW_SEMIBOLD));
    Place(label, 20, 96, 150, 22);

    constexpr const wchar_t* kNavNames[kPaneCount] = {L"General", L"Keymap", L"Updates",
                                                      L"About", L"License"};
    for (int i = 0; i < kPaneCount; ++i) {
        HWND nav = StyledButton(window, kNavNames[i], kIdNavBase + i, false);
        Place(nav, 12, 146 + i * 46, 146, 38);
    }

    std::wstring version = std::wstring(L"Version ") + host::Version();
    label = AddControl(window, L"STATIC", version.c_str(), SS_LEFT, kIdVersion, body);
    Place(label, 20, 434, 140, 22);

    // ------------------------------------------------------------- General
    std::vector<HWND>& general = g_panes[kPaneGeneral];
    label = AddControl(window, L"STATIC", L"General", SS_LEFT, 0, title);
    Place(label, kContentX, 60, kContentW, 40);
    general.push_back(label);
    struct Row {
        const wchar_t* text;
        int id;
    };
    constexpr Row kRows[] = {
        {L"Start LiyanaSekara when I sign in", kIdRunAtSignIn},
        {L"Shift, Shift switches a single word to English", kIdDoubleTap},
        {L"Ctrl+Alt+L switches the language", kIdCtrlAltL},
        {L"Check for updates when LiyanaSekara starts", kIdStartupCheck},
    };
    for (int i = 0; i < 4; ++i) {
        HWND box = AddControl(window, L"BUTTON", kRows[i].text,
                              BS_AUTOCHECKBOX | BS_OWNERDRAW, kRows[i].id, body);
        SetWindowSubclass(box, CheckboxProc, static_cast<UINT_PTR>(kRows[i].id), 0);
        Place(box, kContentX, 124 + i * 36, kContentW, 30);
        general.push_back(box);
    }

    label = AddControl(window, L"STATIC", L"Typing", SS_LEFT, 0, Font(12, FW_SEMIBOLD));
    Place(label, kContentX, 272, kContentW, 26);
    general.push_back(label);
    constexpr Row kModeRows[] = {
        {L"Phonetic: type Singlish (ayubowan becomes \u0D85\u0DBA\u0DD4\u0DB6\u0DDC\u0DC0\u0DB1\u0DCA)",
         kIdModePhonetic},
        {L"Legacy: FM Abhaya positions, for documents in that ASCII font", kIdModeLegacy},
        {L"Dark mode (overrides the system theme)", kIdTheme},
    };
    for (int i = 0; i < 3; ++i) {
        HWND box = AddControl(window, L"BUTTON", kModeRows[i].text,
                              BS_AUTOCHECKBOX | BS_OWNERDRAW, kModeRows[i].id, body);
        SetWindowSubclass(box, CheckboxProc, static_cast<UINT_PTR>(kModeRows[i].id), 0);
        Place(box, kContentX, 300 + i * 34, kContentW, 30);
        general.push_back(box);
    }

    // ------------------------------------------------------------- Keymap
    std::vector<HWND>& keymap = g_panes[kPaneKeymap];
    label = AddControl(window, L"STATIC", L"Keymap", SS_LEFT, 0, title);
    Place(label, kContentX, 60, kContentW, 40);
    keymap.push_back(label);
    label = AddControl(window, L"STATIC",
                       L"Type Singlish; every key below shows what it becomes.",
                       SS_LEFT, 0, body);
    Place(label, kContentX, 104, kContentW, 24);
    keymap.push_back(label);
    HWND map = CreateWindowExW(
        0, L"EDIT", kKeymapText,
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
        0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdKeymapEdit)),
        nullptr, nullptr);
    SendMessageW(map, WM_SETFONT,
                 reinterpret_cast<WPARAM>(FontFace(12, FW_NORMAL, L"Nirmala UI")), TRUE);
    if (dark) {
        ThemeControl(map, L"DarkMode_CFD");
    }
    Place(map, kContentX, 136, kContentW, 268);
    keymap.push_back(map);

    // ------------------------------------------------------------- Updates
    std::vector<HWND>& updates = g_panes[kPaneUpdates];
    label = AddControl(window, L"STATIC", L"Updates", SS_LEFT, 0, title);
    Place(label, kContentX, 60, kContentW, 40);
    updates.push_back(label);
    HWND button = StyledButton(window, L"Check for updates now", kIdCheck, true);
    Place(button, kContentX, 128, 230, 42);
    updates.push_back(button);
    HWND status = AddControl(window, L"STATIC", L"", SS_LEFT, kIdStatus, body);
    Place(status, kContentX, 186, kContentW, 60);
    updates.push_back(status);

    // ------------------------------------------------------------- About
    std::vector<HWND>& about = g_panes[kPaneAbout];
    const HICON big = BrandIcon(64);
    if (big != nullptr) {
        HWND icon = CreateWindowExW(0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_ICON, 0,
                                    0, 0, 0, window, nullptr, nullptr, nullptr);
        SendMessageW(icon, STM_SETICON, reinterpret_cast<WPARAM>(big), 0);
        Place(icon, kContentX, 72, 64, 64);
        about.push_back(icon);
    }
    label = AddControl(window, L"STATIC", L"LiyanaSekara", SS_LEFT, 0, title);
    Place(label, kContentX + 80, 70, 340, 36);
    about.push_back(label);
    label = AddControl(window, L"STATIC", L"Designed and developed by Ashen Nethsara",
                       SS_LEFT, kIdCredits, body);
    Place(label, kContentX + 80, 114, 340, 26);
    about.push_back(label);
    for (int i = 0; i < 3; ++i) {
        HWND link = AddControl(window, L"STATIC", kLinks[i].text, SS_NOTIFY | SS_LEFT,
                               kIdLinkBase + i, body);
        SetWindowSubclass(link, LinkProc, static_cast<UINT_PTR>(i + 1), 0);
        Place(link, kContentX + 80, 148 + i * 28, 340, 26);
        about.push_back(link);
    }
    label = AddControl(window, L"STATIC", kArchitecture, SS_LEFT, kIdArch, body);
    Place(label, kContentX, 246, kContentW, 66);
    about.push_back(label);

    // ------------------------------------------------------------- License
    std::vector<HWND>& license = g_panes[kPaneLicense];
    label = AddControl(window, L"STATIC", L"License", SS_LEFT, 0, title);
    Place(label, kContentX, 60, kContentW, 40);
    license.push_back(label);
    label = AddControl(window, L"STATIC", L"PolyForm Noncommercial License 1.0.0", SS_LEFT,
                       kIdLicenseTitle, Font(12, FW_SEMIBOLD));
    Place(label, kContentX, 116, kContentW, 26);
    license.push_back(label);
    label = AddControl(window, L"STATIC", kLicenseSummary, SS_LEFT, kIdLicenseSummary, body);
    Place(label, kContentX, 144, kContentW, 44);
    license.push_back(label);
    HWND edit = CreateWindowExW(
        0, L"EDIT", kLicenseText,
        WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
        0, 0, 0, 0, window, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdLicenseEdit)),
        nullptr, nullptr);
    SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(Font(12, FW_NORMAL)), TRUE);
    if (dark) {
        ThemeControl(edit, L"DarkMode_CFD");
    }
    Place(edit, kContentX, 198, kContentW, 206);
    license.push_back(edit);

    // ------------------------------------------------------------- buttons
    button = StyledButton(window, L"OK", kIdOk, true);
    Place(button, kLogicalWidth - 260, 418, 110, 38);
    button = StyledButton(window, L"Cancel", kIdCancel, false);
    Place(button, kLogicalWidth - 136, 418, 110, 38);

    g_checked[kIdRunAtSignIn - kIdStartupCheck] = config.run_at_signin;
    g_checked[kIdStartupCheck - kIdStartupCheck] = config.startup_check;
    g_checked[kIdDoubleTap - kIdStartupCheck] = config.double_tap_shift;
    g_checked[kIdCtrlAltL - kIdStartupCheck] = config.ctrl_alt_l;
    g_checked[kIdModePhonetic - kIdStartupCheck] = config.mode != config::kModeLegacy;
    g_checked[kIdModeLegacy - kIdStartupCheck] = config.mode == config::kModeLegacy;
    g_checked[kIdTheme - kIdStartupCheck] = config.theme == config::kThemeDark;

    SwitchPane(kPaneGeneral);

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
        klass.hbrBackground = nullptr;  // the window paints its own two surfaces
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
