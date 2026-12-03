// C ABI exported by the sinhala-engine crate. Keep in sync with
// core/crates/sinhala-engine/src/ffi.rs and bump SA_ABI_VERSION on any change.
#pragma once

#include <cstddef>
#include <cstdint>

#define SA_ABI_VERSION 2

// Mirrors StepKind in ffi.rs.
enum SaStep : std::uint32_t {
    SA_COMPOSE = 0,
    SA_COMMIT = 1,
    SA_PASSTHROUGH = 2,
    SA_CONSUME = 3,
    SA_ERROR = 4,
};

// Mirrors Mode in lib.rs.
enum SaMode : std::uint32_t {
    SA_MODE_PHONETIC = 0,
    SA_MODE_LEGACY_KEYMAP = 1,
    SA_MODE_LEGACY_OUTPUT = 2,
    SA_MODE_TRANSCODE = 3,
};

struct SinhalaResult {
    std::uint32_t kind;
    // UTF-16, NUL terminated, owned by the engine and valid until the next call
    // on the same handle.
    const std::uint16_t* utf16;
    std::size_t len;
    // Compose results only: a further keystroke could rewrite this render, so
    // the host may hold the step instead of typing it out. Zero for every
    // other kind.
    std::uint32_t unstable;
};

extern "C" {
void* sa_engine_new(std::uint32_t mode);
void sa_engine_free(void* handle);
SinhalaResult sa_engine_feed_cp(void* handle, std::uint32_t code_point);
SinhalaResult sa_engine_backspace(void* handle);
SinhalaResult sa_engine_flush(void* handle);
void sa_engine_reset(void* handle);
std::uint32_t sa_engine_has_composition(void* handle);
std::uint32_t sa_engine_mode(void* handle);
std::uint32_t sa_abi_version(void);
const char* sa_engine_version(void);
}

namespace liyanasekara {

// Owns the Rust engine handle. Non-copyable, freed on destruction.
class Engine {
  public:
    explicit Engine(std::uint32_t mode) : handle_(sa_engine_new(mode)) {}
    ~Engine() {
        if (handle_ != nullptr) {
            sa_engine_free(handle_);
        }
    }
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    bool valid() const { return handle_ != nullptr; }
    bool has_composition() const { return sa_engine_has_composition(handle_) != 0; }
    std::uint32_t mode() const { return sa_engine_mode(handle_); }

    SinhalaResult feed(std::uint32_t code_point) { return sa_engine_feed_cp(handle_, code_point); }
    SinhalaResult backspace() { return sa_engine_backspace(handle_); }
    SinhalaResult flush() { return sa_engine_flush(handle_); }
    void reset() { sa_engine_reset(handle_); }

    static std::uint32_t abi_version() { return sa_abi_version(); }

    // Crate version of the engine, so the host can compare itself against a
    // release tag. Always valid for the process lifetime.
    static const char* version() { return sa_engine_version(); }

  private:
    void* handle_;
};

}  // namespace liyanasekara
