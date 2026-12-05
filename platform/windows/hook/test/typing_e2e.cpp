// End-to-end typing test: a real EDIT control in a window of our own, driven
// through the real input path. SendInput can send a full-speed burst or fast
// human-like key events; the running hook converts them, and the composition
// rewrites land in the control exactly the way they would in Notepad. The
// corpus carries both halves of
// tests\typing_test.md, so the result is checked against the fixture rather
// than against the engine itself.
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

#include "../../shared/engine_ffi.h"

namespace {

// Phrases a user would actually type, one per line: plain words, conjuncts,
// a sanyaka, and punctuation riding along. Everything stays lowercase so
// the keystrokes are plain key presses.
const wchar_t* kPhrases[] = {
    L"ayubowan ",
    L"kohomada ",
    L"pradhhaana ",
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

struct Phrase {
    std::wstring input;
    std::wstring expected;
    bool ignore_joiners{};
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

// Map text to the physical key and modifier a typist would press.
KeyPress VirtualKeyFor(wchar_t ch) {
    if (ch >= L'a' && ch <= L'z') {
        return {static_cast<WORD>(towupper(ch)), false};
    }
    if (ch >= L'A' && ch <= L'Z') {
        return {static_cast<WORD>(ch), true};
    }
    if (ch >= L'0' && ch <= L'9') {
        return {static_cast<WORD>(ch), false};
    }
    switch (ch) {
        case L' ': return {VK_SPACE, false};
        case L'.': return {VK_OEM_PERIOD, false};
        case L',': return {VK_OEM_COMMA, false};
        case L'<': return {VK_OEM_COMMA, true};
        case L'>': return {VK_OEM_PERIOD, true};
        case L';': return {VK_OEM_1, false};
        case L':': return {VK_OEM_1, true};
        case L'/': return {VK_OEM_2, false};
        case L'?': return {VK_OEM_2, true};
        case L'`': return {VK_OEM_3, false};
        case L'~': return {VK_OEM_3, true};
        case L'[': return {VK_OEM_4, false};
        case L'{': return {VK_OEM_4, true};
        case L'\\': return {VK_OEM_5, false};
        case L'|': return {VK_OEM_5, true};
        case L']': return {VK_OEM_6, false};
        case L'}': return {VK_OEM_6, true};
        case L'\'': return {VK_OEM_7, false};
        case L'"': return {VK_OEM_7, true};
        case L'-': return {VK_OEM_MINUS, false};
        case L'_': return {VK_OEM_MINUS, true};
        case L'=': return {VK_OEM_PLUS, false};
        case L'+': return {VK_OEM_PLUS, true};
        case L'!': return {static_cast<WORD>('1'), true};
        case L'@': return {static_cast<WORD>('2'), true};
        case L'#': return {static_cast<WORD>('3'), true};
        case L'$': return {static_cast<WORD>('4'), true};
        case L'%': return {static_cast<WORD>('5'), true};
        case L'^': return {static_cast<WORD>('6'), true};
        case L'&': return {static_cast<WORD>('7'), true};
        case L'*': return {static_cast<WORD>('8'), true};
        case L'(': return {static_cast<WORD>('9'), true};
        case L')': return {static_cast<WORD>('0'), true};
        default: return {0, false};
    }
}

std::wstring ToWString(const char* text) {
    const int len = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    std::wstring out(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, out.data(), len);
    out.resize(len - 1);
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

INPUT KeyEvent(WORD vk, DWORD flags) {
    INPUT event = {};
    event.type = INPUT_KEYBOARD;
    event.ki.wVk = vk;
    event.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    event.ki.dwFlags = flags;
    return event;
}

void AppendKeyEvents(std::vector<INPUT>& events, KeyPress key) {
    if (key.shift) {
        events.push_back(KeyEvent(VK_SHIFT, 0));
    }
    events.push_back(KeyEvent(key.vk, 0));
    events.push_back(KeyEvent(key.vk, KEYEVENTF_KEYUP));
    if (key.shift) {
        events.push_back(KeyEvent(VK_SHIFT, KEYEVENTF_KEYUP));
    }
}

void SendKey(KeyPress key) {
    std::vector<INPUT> events;
    events.reserve(key.shift ? 4 : 2);
    AppendKeyEvents(events, key);
    SendInput(static_cast<UINT>(events.size()), events.data(), sizeof(INPUT));
}

// The corpus: one input/expected pair per tab-separated line, extracted from
// tests\typing_test.md.
std::vector<Phrase> LoadPhrases(const wchar_t* path) {
    std::vector<Phrase> phrases;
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
                if (current.front() == 0xFEFF) {
                    current.erase(current.begin());
                }
                const size_t separator = current.find(L'\t');
                if (separator == std::wstring::npos) {
                    std::printf("corpus rows must contain input, a tab, and expected text\n");
                    return {};
                }
                phrases.push_back(Phrase{current.substr(0, separator),
                                         current.substr(separator + 1), true});
            }
            current.clear();
        } else if (ch != L'\r') {
            current.push_back(ch);
        }
    }
    if (!current.empty() && current[0] != L'#') {
        if (current.front() == 0xFEFF) {
            current.erase(current.begin());
        }
        const size_t separator = current.find(L'\t');
        if (separator == std::wstring::npos) {
            std::printf("corpus rows must contain input, a tab, and expected text\n");
            return {};
        }
        phrases.push_back(
            Phrase{current.substr(0, separator), current.substr(separator + 1), true});
    }
    return phrases;
}

std::wstring WithoutJoiners(const std::wstring& text) {
    std::wstring result;
    result.reserve(text.size());
    for (wchar_t ch : text) {
        if (ch != 0x200D) {
            result.push_back(ch);
        }
    }
    return result;
}

void Report(const wchar_t* phrase, const std::wstring& expected, const std::wstring& got,
            bool ignore_joiners) {
    const bool ok = ignore_joiners ? WithoutJoiners(expected) == WithoutJoiners(got)
                                   : expected == got;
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

    // --human uses fast human-like pacing with occasional corrected mistakes;
    // path supplies the corpus instead of the built-in phrases. --layout picks
    // the Sinhala KLID to activate; the branded TSF profile is a separate identity.
    bool human = false;
    std::wstring layout_id = L"0000045B";
    std::wstring corpus_path;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--human") == 0) {
            human = true;
        } else if (std::strcmp(argv[i], "--layout") == 0) {
            if (i + 1 >= argc) {
                std::printf("--layout requires a KLID\n");
                return 2;
            }
            layout_id = ToWString(argv[++i]);
        } else {
            corpus_path = ToWString(argv[i]);
        }
    }
    std::vector<Phrase> phrases;
    if (!corpus_path.empty()) {
        phrases = LoadPhrases(corpus_path.c_str());
        std::printf("corpus: %zu phrase(s) from %ls\n", phrases.size(), corpus_path.c_str());
        if (phrases.empty()) {
            std::printf("the corpus is empty or unreadable\n");
            return 1;
        }
    } else {
        for (const wchar_t* phrase : kPhrases) {
            phrases.push_back(Phrase{phrase, EngineText(phrase)});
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

    // The hook sees the selected layout's Sinhala language id and turns itself on.
    HKL sinhala = LoadKeyboardLayoutW(layout_id.c_str(), KLF_SUBSTITUTE_OK);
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
    for (const Phrase& phraseText : phrases) {
        const wchar_t* phrase = phraseText.input.c_str();
        for (const wchar_t* p = phrase; *p != 0; ++p) {
            if (VirtualKeyFor(*p).vk == 0) {
                std::printf("no key for U+%04X in \"%ls\"\n", static_cast<unsigned>(*p),
                            phrase);
                ActivateKeyboardLayout(previous, 0);
                return 1;
            }
        }
    }

    int typed = 0;
    for (const Phrase& phraseText : phrases) {
        const wchar_t* phrase = phraseText.input.c_str();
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
            // Fast human-like typing: short pauses, word breaks, and occasional
            // mistakes that are corrected with backspace.
            int word = 0;
            for (const wchar_t* p = phrase; *p != 0; ++p) {
                if (*p == L' ' && ++word % 7 == 0) {
                    SendKey(KeyPress{static_cast<WORD>(L'K'), false});
                    PauseBetween(15, 35);
                    DrainMessages();
                    SendKey(KeyPress{VK_BACK, false});
                    PauseBetween(15, 35);
                    DrainMessages();
                }
                SendKey(VirtualKeyFor(*p));
                const bool space = *p == L' ';
                PauseBetween(space ? 35 : 12, space ? 85 : 30);
                DrainMessages();
            }
        } else {
            // Every keystroke in one burst: plain key down, key up, nothing
            // between. The layout or the hook decides what they mean.
            std::vector<INPUT> events;
            events.reserve(wcslen(phrase) * 4 + 2);
            for (const wchar_t* p = phrase; *p != 0; ++p) {
                AppendKeyEvents(events, VirtualKeyFor(*p));
            }
            SendInput(static_cast<UINT>(events.size()), events.data(), sizeof(INPUT));
        }
        PumpUntilQuiet();

        const int length = GetWindowTextLengthW(edit);
        std::wstring got(static_cast<size_t>(length) + 1, L'\0');
        GetWindowTextW(edit, got.data(), static_cast<int>(got.size()));
        got.resize(static_cast<size_t>(length));

        Report(phrase, phraseText.expected, got, phraseText.ignore_joiners);
        ++typed;
    }

    ActivateKeyboardLayout(previous, 0);
    DestroyWindow(window);

    std::printf("%d phrase(s), %d failure(s), pacing=%s\n", typed,
                g_failures, human ? "human" : "burst");
    return g_failures == 0 ? 0 : 1;
}
