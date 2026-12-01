// User settings, stored per user in HKCU\Software\LiyanaSekara.
//
// The hook reads them at startup and the settings window writes them; both live
// in the same process, so a change applies the moment the window says so. The
// registry rather than a file: nothing here is worth shipping, and per-user
// state belongs to the user's hive anyway.
#pragma once

namespace liyanasekara::config {

// The typing mode: Singlish in, Sinhala out - or the classic typewriter
// layout, where each key means what it means on the Sinhala keyboard.
constexpr int kModePhonetic = 0;
constexpr int kModeLegacy = 1;

// The theme: follow the system, or force one of the two.
constexpr int kThemeSystem = 0;
constexpr int kThemeLight = 1;
constexpr int kThemeDark = 2;

struct Config {
    // The one check per session, a moment after the hook starts.
    bool startup_check = true;
    // Shift, Shift to switch a single word.
    bool double_tap_shift = true;
    // Ctrl+Alt+L to toggle the whole input path.
    bool ctrl_alt_l = true;
    // The hook in the user's Run key, independent of the installer's
    // all-users shortcut.
    bool run_at_signin = false;
    // Which keystrokes become Sinhala: kModePhonetic or kModeLegacy.
    int mode = kModePhonetic;
    // The tray menu and the settings window follow this unless it is
    // kThemeSystem, where they follow the system's app mode.
    int theme = kThemeSystem;
};

Config Load();
void Save(const Config& config);

// True when the user wants dark surfaces under the given config: forced on,
// or the system's own app mode when the config says to follow it.
bool DarkWanted(const Config& config);

// True when the hook has an entry in the user's Run key.
bool RunAtSignInEnabled();
// Adds or removes that entry; the path is this executable.
void SetRunAtSignIn(bool enable);

}  // namespace liyanasekara::config
