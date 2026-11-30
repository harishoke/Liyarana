// Asks Uniscribe where the caret may stop in a few Sinhala sequences: the
// char stops (caret positions) of each character, with and without a ZWNJ splitting a dead
// consonant from the next one.
//
// Build like the other test tools, against the system libs.

#define UNICODE
#define _UNICODE
#include <windows.h>
#include <usp10.h>

#include <cstdio>
#include <string>
#include <vector>

#pragma comment(lib, "usp10.lib")

namespace {

void Analyze(const char* label, const std::wstring& text) {
    std::printf("%s\n", label);
    std::printf("  units:");
    for (wchar_t ch : text) {
        std::printf(" U+%04X", static_cast<unsigned>(ch));
    }
    std::printf("\n");

    SCRIPT_CONTROL control{};
    SCRIPT_STATE state{};
    const int max_items = 64;
    SCRIPT_ITEM items[max_items + 1]{};
    int item_count = 0;
    const HRESULT itemized =
        ScriptItemize(text.c_str(), static_cast<int>(text.size()), max_items, &control, &state,
                      items, &item_count);
    if (FAILED(itemized)) {
        std::printf("  ScriptItemize failed hr=0x%08lX\n", static_cast<unsigned long>(itemized));
        return;
    }

    std::vector<SCRIPT_LOGATTR> attrs(text.size());
    for (int i = 0; i < item_count; ++i) {
        const int start = items[i].iCharPos;
        const int length = items[i + 1].iCharPos - start;
        const HRESULT broken =
            ScriptBreak(text.c_str() + start, length, &items[i].a, attrs.data() + start);
        if (FAILED(broken)) {
            std::printf("  ScriptBreak failed hr=0x%08lX\n", static_cast<unsigned long>(broken));
            return;
        }
    }

    std::printf("  caret stops (char stops (caret positions)):");
    for (size_t i = 0; i < text.size(); ++i) {
        if (attrs[i].fCharStop) {
            std::printf(" [%zu]=U+%04X", i, static_cast<unsigned>(text[i]));
        }
    }
    std::printf("\n");
}

}  // namespace

int main() {
    // A dead consonant before another consonant: the pair the user cannot
    // click between.
    Analyze("sathi, plain (sa + hal + thi):", std::wstring(L"\u0DC3\u0DCA\u0DAD\u0DD2"));
    // The same with a zero-width non-joiner between the hal kirima and the
    // next consonant.
    Analyze("sathi, ZWNJ after hal:", std::wstring(L"\u0DC3\u0DCA\u200C\u0DAD\u0DD2"));
    // A vowel sign cluster and a rakaransaya, for contrast.
    Analyze("kaa (ka + vowel sign aa):", std::wstring(L"\u0D9A\u0DCF"));
    Analyze("kraa (rakaransaya + aa):", std::wstring(L"\u0D9A\u0DCA\u200D\u0DBB\u0DCF"));
    // A word typed end to end.
    Analyze("ayubowan:", std::wstring(L"\u0D85\u0DBA\u0DD4\u0DB6\u0DDC\u0DC0\u0DB1\u0DCA"));
    return 0;
}
