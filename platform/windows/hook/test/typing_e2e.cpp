// End-to-end typing test: a real EDIT control in a window of our own, driven
// through the real input path. The keystrokes go in with SendInput at full
// speed - no delays between keys, faster than any human - the running hook
// converts them, and the composition rewrites land in the control exactly
// the way they would in Notepad. The expected text comes from the engine
// directly, so the test proves the whole chain: layout -> hook -> injection
// -> editor, on the machine the user types on.
//
// The Sinhala layout is activated for this thread so the hook turns itself
// on the way it does for any Sinhala window; the previous layout is put back
// before the test ends.

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <string>
#include <vector>

#include "engine_ffi.h"

namespace {

// Phrases a user would actually type, one per line: plain words, conjuncts,
// a sanyaka, and punctuation riding along. Everything stays lowercase so
// the keystrokes are plain key presses.
const wchar_t* kPhrases[] = {
    L"ayubowan ",
    L"kohomada ",
    L"istuti ",
    L"mage namaga ",
    L"nivasaka ",
    L"saaxskruthika ",
    L"ka; ",
    L"yanne kohomada, ",
};

struct KeyPress {
    WORD vk;
    bool shift;
};

std::wstring EngineText(const wchar_t* phrase) {
    liyanasekara::Engine engine(SA_MODE_PHONETIC);
    std::wstring doc;
    for (const wchar_t* p = phrase; *p != 0; ++p) {
        if (*p >= L'a' && *p <= L'z' || *p >= L'A' && *p <= L'Z') {
            engine.feed(*p);
        } else {
            const SinhalaResult flushed = engine.flush();
            doc.append(reinterpret_cast<const wchar_t*>(flushed.utf16), flushed.len);
            doc.push_back(*p);
        }
    }
    const SinhalaResult flushed = engine.flush();
    doc.append(reinterpret_cast<const wchar_t*>(flushed.utf16), flushed.len);
    return doc;
}

// The virtual-key code a physical key carries - the inverse of the hook's
// CharForKey, which is what the host reads to decide the character. Letters and
// digits are their own uppercase codes; punctuation lives on the OEM keys and
// not on its ASCII value. A packet carrying 0x3B for ';' is dropped by the
// system before any window or hook sees it, so a phrase with punctuation in it
// would silently come up one character short.
WORD VirtualKeyFor(wchar_t ch) {
    if (ch >= L'a' && ch <= L'z') {
        return static_cast<WORD>(towupper(ch));
    }
    if (ch >= L'A' && ch <= L'Z') {
        return static_cast<WORD>(ch);
    }
    if (ch >= L'0' && ch <= L'9') {
        return static_cast<WORD>(ch);
    }
    switch (ch) {
        case L' ': return VK_SPACE;
        case L'.': return VK_OEM_PERIOD;
        case L',': return VK_OEM_COMMA;
        case L';': return VK_OEM_1;
        case L'/': return VK_OEM_2;
        case L'`': return VK_OEM_3;
        case L'[': return VK_OEM_4;
        case L'\\': return VK_OEM_5;
        case L']': return VK_OEM_6;
        case L'\'': return VK_OEM_7;
        case L'-': return VK_OEM_MINUS;
        case L'=': return VK_OEM_PLUS;
        default: return 0;
    }
}

std::wstring ToWString(const char* text) {
    const int len = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring out(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), len);
    return out;
}

void PumpUntilQuiet() {
    const ULONGLONG start = GetTickCount64();
    ULONGLONG last = start;
    MSG msg = {};
    while (GetTickCount64() - last < 800 && GetTickCount64() - start < 10000) {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                return;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            last = GetTickCount64();
        }
        Sleep(50);
    }
}

int g_failures = 0;

// Takes the foreground for real: attaching to the foreground thread's input
// queue is what makes SetForegroundWindow stick, even from a background
// process. The ALT nudge alone is not enough on a busy desktop.
bool TakeForeground(HWND window) {
    for (int attempt = 0; attempt < 20 && GetForegroundWindow() != window; ++attempt) {
        const HWND foreground = GetForegroundWindow();
        const DWORD foreground_thread =
            foreground != nullptr ? GetWindowThreadProcessId(foreground, nullptr) : 0;
        const DWORD this_thread = GetCurrentThreadId();
        if (foreground_thread != 0 && foreground_thread != this_thread) {
            AttachThreadInput(foreground_thread, this_thread, TRUE);
        }
        BringWindowToTop(window);
        SetForegroundWindow(window);
        if (foreground_thread != 0 && foreground_thread != this_thread) {
            AttachThreadInput(foreground_thread, this_thread, FALSE);
        }
        Sleep(50);
    }
    return GetForegroundWindow() == window;
}

// A person does not type in one burst. Keys land tens of milliseconds apart,
// every word starts after a breath, and a wrong key is taken back with
// backspace. The composition bookkeeping has to survive all three, so the human
// run does exactly that - and the text it ends up with must be the same.
unsigned NextRandom() {
    static unsigned state = GetTickCount() | 1u;
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

void PauseBetween(int low_ms, int high_ms) {
    const int span = high_ms - low_ms;
    Sleep(low_ms + (span > 0 ? static_cast<int>(NextRandom() % static_cast<unsigned>(span)) : 0));
}

void DrainMessages() {
    MSG msg = {};
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
}

void SendKey(WORD vk) {
    INPUT events[2] = {};
    events[0].type = INPUT_KEYBOARD;
    events[0].ki.wVk = vk;
    events[0].ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    events[1] = events[0];
    events[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, events, sizeof(INPUT));
}

// The corpus: one phrase per line, blank lines and '#' comments skipped. It is
// the Singlish half of tests\typing_test.md, extracted by the harness that runs
// this, so the words being typed are the ones the project already keeps as its
// typing test.
std::vector<std::wstring> LoadPhrases(const wchar_t* path) {
    std::vector<std::wstring> phrases;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::printf("cannot open %ls (error %lu)\n", path, GetLastError());
        return phrases;
    }
    LARGE_INTEGER size{};
    GetFileSizeEx(file, &size);
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr);
    CloseHandle(file);
    bytes.resize(read);

    const std::wstring text = ToWString(bytes.c_str());
    std::wstring current;
    for (const wchar_t ch : text) {
        if (ch == L'\n') {
            if (!current.empty() && current[0] != L'#') {
                phrases.push_back(current);
            }
            current.clear();
        } else if (ch != L'\r') {
            current.push_back(ch);
        }
    }
    if (!current.empty() && current[0] != L'#') {
        phrases.push_back(current);
    }
    return phrases;
}

void Report(const wchar_t* phrase, const std::wstring& expected, const std::wstring& got) {
    const bool ok = expected == got;
    std::printf("[%s] \"", ok ? "ok" : "FAIL");
    // A paragraph is the corpus now, not a word: the name in the log is the
    // opening of it, and the full text only appears when it fails.
    size_t shown = 0;
    for (const wchar_t* p = phrase; *p != 0 && shown < 48; ++p, ++shown) {
        std::putwchar(*p);
    }
    std::printf("%s\"\n", phrase[shown] != 0 ? "..." : "");
    if (ok) {
        return;
    }
    ++g_failures;
    std::printf("  expected %zu units:", expected.size());
    for (wchar_t ch : expected) {
        std::printf(" U+%04X", static_cast<unsigned>(ch));
    }
    std::printf("\n  got      %zu units:", got.size());
    for (wchar_t ch : got) {
        std::printf(" U+%04X", static_cast<unsigned>(ch));
    }
    std::printf("\n  expected text: ");
    for (wchar_t ch : expected) {
        std::putwchar(ch);
    }
    std::printf("\n  got text:      ");
    for (wchar_t ch : got) {
        std::putwchar(ch);
    }
    std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);

    // --human types at human pace with word pauses and taken-back mistakes; a
    // path supplies the corpus instead of the built-in phrases.
    bool human = false;
    std::wstring corpus_path;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--human") == 0) {
            human = true;
        } else {
            corpus_path = ToWString(argv[i]);
        }
    }
    std::vector<std::wstring> phrases;
    if (!corpus_path.empty()) {
        phrases = LoadPhrases(corpus_path.c_str());
        std::printf("corpus: %zu phrase(s) from %ls\n", phrases.size(), corpus_path.c_str());
        if (phrases.empty()) {
            std::printf("the corpus is empty or unreadable\n");
            return 1;
        }
    } else {
        for (const wchar_t* phrase : kPhrases) {
            phrases.push_back(phrase);
        }
    }

    const wchar_t kClass[] = L"LiyanaE2E";
    WNDCLASSW wc = {};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = kClass;
    RegisterClassW(&wc);

    HWND window = CreateWindowExW(0, kClass, L"LiyanaSekara typing test", WS_OVERLAPPEDWINDOW,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 640, 480, nullptr, nullptr,
                                  wc.hInstance, nullptr);
    HWND edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_MULTILINE,
                                0, 0, 640, 480, window, nullptr, wc.hInstance, nullptr);
    ShowWindow(window, SW_SHOW);

    // Take the foreground the way an editor does when the user clicks it;
    // the hook converts only for a Sinhala foreground.
    if (!TakeForeground(window)) {
        std::printf("cannot take the foreground; the test needs a real focused window\n");
        return 1;
    }
    SetFocus(edit);

    // The Sinhala keyboard, the one LiyanaSekara leaves in the language list -
    // Windows' own layout, KLID 0000045b, not the private id older versions
    // invented; the hook sees the foreground language turn Sinhala and turns
    // itself on.
    HKL sinhala = LoadKeyboardLayoutW(L"0000045B", KLF_SUBSTITUTE_OK);
    if (sinhala == nullptr) {
        std::printf("cannot load the Sinhala layout\n");
        return 1;
    }
    const HKL previous = ActivateKeyboardLayout(sinhala, 0);
    std::printf("active layout: 0x%p (langid 0x%04X)\n", sinhala,
                static_cast<unsigned>(LOWORD(sinhala)));
    if (LOWORD(sinhala) != 0x045B) {
        std::printf("the loaded layout does not answer Sinhala\n");
        ActivateKeyboardLayout(previous, 0);
        return 1;
    }

    // A phrase with a character this harness has no key for would type one
    // character short and read as a product failure; say what it is instead.
    for (const std::wstring& phraseText : phrases) {
        const wchar_t* phrase = phraseText.c_str();
        for (const wchar_t* p = phrase; *p != 0; ++p) {
            if (VirtualKeyFor(*p) == 0) {
                std::printf("no key for U+%04X in \"%ls\"\n", static_cast<unsigned>(*p),
                            phrase);
                ActivateKeyboardLayout(previous, 0);
                return 1;
            }
        }
    }

    int typed = 0;
    for (const std::wstring& phraseText : phrases) {
        const wchar_t* phrase = phraseText.c_str();
        // Something in the environment can pull the foreground away between
        // phrases; the hook only converts for a Sinhala foreground window, so
        // it is taken again before every phrase.
        if (!TakeForeground(window)) {
            std::printf("[skip] %ls: the foreground was taken away\n", phrase);
            ++g_failures;
            continue;
        }
        SetFocus(edit);
        SendMessageW(edit, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(L""));
        PumpUntilQuiet();

        if (human) {
            // Keys a person would press: a pause between keys, a longer one
            // after each word, and now and then a wrong key taken back. The
            // composition has to land on the same text either way.
            int word = 0;
            for (const wchar_t* p = phrase; *p != 0; ++p) {
                if (*p == L' ' && ++word % 7 == 0) {
                    SendKey(static_cast<WORD>(L'K'));
                    PauseBetween(60, 150);
                    DrainMessages();
                    SendKey(VK_BACK);
                    PauseBetween(70, 160);
                    DrainMessages();
                }
                SendKey(VirtualKeyFor(*p));
                const bool space = *p == L' ';
                PauseBetween(space ? 170 : 45, space ? 520 : 140);
                DrainMessages();
            }
        } else {
        // Every keystroke in one burst, the way a real keyboard reports
        // them: plain key down, key up, nothing between. The layout or the
        // hook decides what they mean.
        std::vector<INPUT> events;
        events.reserve(wcslen(phrase) * 2 + 2);
        for (const wchar_t* p = phrase; *p != 0; ++p) {
            const WORD vk = VirtualKeyFor(*p);
            const WORD scan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
            INPUT down = {};
            down.type = INPUT_KEYBOARD;
            down.ki.wVk = vk;
            down.ki.wScan = scan;
            events.push_back(down);
            INPUT up = {};
            up.type = INPUT_KEYBOARD;
            up.ki.wVk = vk;
            up.ki.wScan = scan;
            up.ki.dwFlags = KEYEVENTF_KEYUP;
            events.push_back(up);
        }
            SendInput(static_cast<UINT>(events.size()), events.data(), sizeof(INPUT));
        }
        PumpUntilQuiet();

        const int length = GetWindowTextLengthW(edit);
        std::wstring got(length, L'\0');
        GetWindowTextW(edit, got.data(), length + 1);

        Report(phrase, EngineText(phrase), got);
        ++typed;
    }

    ActivateKeyboardLayout(previous, 0);
    DestroyWindow(window);

    std::printf("%d phrase(s), %d failure(s), pacing=%s\n", typed,
                g_failures, human ? "human" : "burst");
    return g_failures == 0 ? 0 : 1;
}
