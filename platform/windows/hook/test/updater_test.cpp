// Tests the pure half of the update flow: version comparison and release
// parsing. The network half is exercised by hand against the live API; this
// keeps the logic that decides what counts as an update honest.

#include <cstdio>
#include <string>

#include "../updater.h"

namespace {

int g_failures = 0;

void Expect(bool condition, const char* what) {
    if (!condition) {
        ++g_failures;
        std::printf("  FAIL %s\n", what);
    }
}

void ExpectWide(const std::wstring& actual, const wchar_t* expected, const char* what) {
    if (actual != expected) {
        ++g_failures;
        std::printf("  FAIL %s: expected and actual differ\n", what);
    }
}

}  // namespace

int main() {
    std::printf("updater test\n");

    {
        using liyanasekara::updater::IsNewer;
        Expect(IsNewer(L"0.3.0", L"0.2.1"), "higher patch run counts");
        Expect(IsNewer(L"v0.3.0", L"0.2.1"), "the leading v is ignored");
        Expect(IsNewer(L"1.0.0", L"0.99.99"), "major beats minor");
        Expect(IsNewer(L"0.2.10", L"0.2.9"), "numeric compare, not lexical");
        Expect(!IsNewer(L"0.2.1", L"0.2.1"), "same version is not newer");
        Expect(!IsNewer(L"0.2.0", L"0.2.1"), "older is not newer");
        Expect(!IsNewer(L"", L"0.2.1"), "an empty tag is never newer");
        Expect(!IsNewer(L"unknown", L"0.2.1"), "unparseable is never newer");
        Expect(!IsNewer(L"0.2.1-rc1", L"0.2.1"), "a suffix does not win");
    }

    {
        const std::string json =
            R"({"url":"https://api.github.com/repos/harishoke/liyanasekara/releases/1",)"
            R"("tag_name":"v0.3.0","assets":[{"name":"source.zip","browser_download_url":)"
            R"("https://github.com/harishoke/liyanasekara/releases/download/v0.3.0/source.zip"},)"
            R"({"name":"LiyanaSekara-0.3.0-setup.exe","browser_download_url":)"
            R"("https://github.com/harishoke/liyanasekara/releases/download/v0.3.0/LiyanaSekara-0.3.0-setup.exe"}]})";
        std::wstring version;
        std::wstring url;
        Expect(liyanasekara::updater::ParseLatest(json, "-setup.exe", &version, &url),
               "the release parses");
        ExpectWide(version, L"0.3.0", "tag without the v");
        ExpectWide(
            url,
            L"https://github.com/harishoke/liyanasekara/releases/download/v0.3.0/LiyanaSekara-0.3.0-setup.exe",
            "the setup asset is picked over the source zip");

        std::wstring none;
        std::wstring ignored;
        Expect(!liyanasekara::updater::ParseLatest("{\"tag_name\":\"v1.0\"}", "-setup.exe",
                                                   &none, &ignored),
               "a release without the installer asset is refused");
        Expect(!liyanasekara::updater::ParseLatest("{\"other\":1}", "-setup.exe", &none,
                                                  &ignored),
               "a response without a tag is refused");
    }

    if (g_failures == 0) {
        std::printf("all scenarios passed\n");
        return 0;
    }
    std::printf("%d failures\n", g_failures);
    return 1;
}
