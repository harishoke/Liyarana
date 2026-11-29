// Links the Rust staticlib through the plain C ABI and prints what it produces.
//
// This exists to retire the one risk that does not need TSF headers: that a C
// caller, with no Rust types and no allocator agreement, can drive the engine.

#include <cstdio>
#include <cstring>
#include <string>

#include "engine_ffi.h"

namespace {

std::string AsUtf8(const SinhalaResult& result) {
    std::string out;
    const std::uint16_t* units = result.utf16;
    for (std::size_t i = 0; i < result.len; ++i) {
        std::uint32_t code_point = units[i];
        if (code_point >= 0xD800 && code_point < 0xDC00 && i + 1 < result.len) {
            code_point = 0x10000 + ((code_point - 0xD800) << 10) + (units[i + 1] - 0xDC00);
            ++i;
        }
        if (code_point < 0x80) {
            out.push_back(static_cast<char>(code_point));
        } else if (code_point < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (code_point >> 6)));
            out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (code_point >> 12)));
            out.push_back(static_cast<char>(0x80 | ((code_point >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code_point & 0x3F)));
        }
    }
    return out;
}

int Failures = 0;

void Expect(const char* label, const char* actual, const char* wanted) {
    const bool ok = std::strcmp(actual, wanted) == 0;
    if (!ok) {
        ++Failures;
    }
    std::printf("%-28s %s  got %s\n", label, ok ? "ok  " : "FAIL", actual);
}

}  // namespace

int main() {
    std::printf("abi version: %u\n", sa_abi_version());
    if (sa_abi_version() != SA_ABI_VERSION) {
        std::printf("FATAL: header and library ABI versions differ\n");
        return 1;
    }

    void* engine = sa_engine_new(SA_MODE_PHONETIC);
    if (engine == nullptr) {
        std::printf("FATAL: sa_engine_new returned null\n");
        return 1;
    }

    // "kavi" commits on the space; "kra" is still open and flushes at the end.
    std::string committed;
    const char* keys = "kavi kra";
    for (const char* p = keys; *p != '\0'; ++p) {
        SinhalaResult result = sa_engine_feed_cp(engine, static_cast<std::uint32_t>(*p));
        std::printf("  key '%c' -> kind %u, %zu units\n", *p, result.kind, result.len);
        if (result.kind == SA_COMMIT) {
            committed += AsUtf8(result);
        }
    }

    SinhalaResult flushed = sa_engine_flush(engine);
    committed += AsUtf8(flushed);
    Expect("phrase through the ABI", committed.c_str(), "කවි ක්‍ර");

    SinhalaResult empty = sa_engine_backspace(engine);
    Expect("backspace on empty passes", empty.kind == SA_PASSTHROUGH ? "passthrough" : "other",
           "passthrough");

    sa_engine_free(engine);
    std::printf("%s\n", Failures == 0 ? "ABI smoke test passed" : "ABI smoke test FAILED");
    return Failures == 0 ? 0 : 1;
}
