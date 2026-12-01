// User settings, stored per user in HKCU\Software\LiyanaSekara.
//
// The hook reads them at startup and the settings window writes them; both live
// in the same process, so a change applies the moment the window says so. The
// registry rather than a file: nothing here is worth shipping, and per-user
// state belongs to the user's hive anyway.
#pragma once

namespace liyanasekara::config {

struct Config {
    // The one check per session, a moment after the hook starts.
    bool startup_check = true;
    // Shift, Shift to switch a single word.
    bool double_tap_shift = true;
    // Ctrl+Alt+L to toggle the whole input path.
    bool ctrl_alt_l = true;
    // The two-tone beep when the language is switched by hand.
    bool sounds = true;
    // The hook in the user's Run key, independent of the installer's
    // all-users shortcut.
    bool run_at_signin = false;
};

Config Load();
void Save(const Config& config);

// True when the hook has an entry in the user's Run key.
bool RunAtSignInEnabled();
// Adds or removes that entry; the path is this executable.
void SetRunAtSignIn(bool enable);

}  // namespace liyanasekara::config
