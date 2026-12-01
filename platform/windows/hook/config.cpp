#include "config.h"

#include <windows.h>

namespace liyanasekara::config {
namespace {

constexpr wchar_t kKey[] = L"Software\\LiyanaSekara";
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValue[] = L"LiyanaSekara";

DWORD ReadDword(HKEY key, const wchar_t* name, DWORD fallback) {
    DWORD value = 0;
    DWORD size = sizeof(value);
    if (RegQueryValueExW(key, name, nullptr, nullptr,
                         reinterpret_cast<LPBYTE>(&value), &size) != ERROR_SUCCESS) {
        return fallback;
    }
    return value;
}

}  // namespace

Config Load() {
    Config config;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kKey, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        // Nothing saved yet: the defaults stand, and the Run key decides the
        // sign-in entry on its own.
        config.run_at_signin = RunAtSignInEnabled();
        return config;
    }
    config.startup_check = ReadDword(key, L"StartupCheck", 1) != 0;
    config.double_tap_shift = ReadDword(key, L"DoubleTapShift", 1) != 0;
    config.ctrl_alt_l = ReadDword(key, L"CtrlAltL", 1) != 0;
    config.mode = static_cast<int>(ReadDword(key, L"Mode", 0));
    if (config.mode != config::kModePhonetic && config.mode != config::kModeLegacy) {
        config.mode = config::kModePhonetic;
    }
    config.theme = static_cast<int>(ReadDword(key, L"Theme", 0));
    if (config.theme < config::kThemeSystem || config.theme > config::kThemeDark) {
        config.theme = config::kThemeSystem;
    }
    RegCloseKey(key);
    config.run_at_signin = RunAtSignInEnabled();
    return config;
}

void Save(const Config& config) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr,
                        &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    const DWORD startup = config.startup_check ? 1 : 0;
    const DWORD shift = config.double_tap_shift ? 1 : 0;
    const DWORD hotkey = config.ctrl_alt_l ? 1 : 0;
    const DWORD mode = static_cast<DWORD>(config.mode);
    const DWORD theme = static_cast<DWORD>(config.theme);
    RegSetValueExW(key, L"StartupCheck", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&startup), sizeof(startup));
    RegSetValueExW(key, L"DoubleTapShift", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&shift), sizeof(shift));
    RegSetValueExW(key, L"CtrlAltL", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&hotkey), sizeof(hotkey));
    RegSetValueExW(key, L"Mode", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&mode), sizeof(mode));
    RegSetValueExW(key, L"Theme", 0, REG_DWORD,
                   reinterpret_cast<const BYTE*>(&theme), sizeof(theme));
    RegCloseKey(key);
    SetRunAtSignIn(config.run_at_signin);
}

bool DarkWanted(const Config& config) {
    if (config.theme == kThemeDark) {
        return true;
    }
    if (config.theme == kThemeLight) {
        return false;
    }
    // The system's own preference, the one every modern app follows.
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER,
                      L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                      0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 1;
    DWORD size = sizeof(value);
    const LSTATUS result = RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, nullptr,
                                           reinterpret_cast<LPBYTE>(&value), &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && value == 0;
}

bool RunAtSignInEnabled() {
    wchar_t value[MAX_PATH] = {};
    DWORD size = sizeof(value);
    const LSTATUS status = RegGetValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, RRF_RT_REG_SZ,
                                        nullptr, value, &size);
    return status == ERROR_SUCCESS && value[0] != L'\0';
}

void SetRunAtSignIn(bool enable) {
    if (enable) {
        wchar_t module[MAX_PATH] = {};
        if (GetModuleFileNameW(nullptr, module, MAX_PATH) == 0) {
            return;
        }
        const size_t bytes = (wcslen(module) + 1) * sizeof(wchar_t);
        RegSetKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue, REG_SZ,
                        reinterpret_cast<const BYTE*>(module),
                        static_cast<DWORD>(bytes));
        return;
    }
    RegDeleteKeyValueW(HKEY_CURRENT_USER, kRunKey, kRunValue);
}

}  // namespace liyanasekara::config
