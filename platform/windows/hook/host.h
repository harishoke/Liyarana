// What the settings window needs from its host process. Implemented by
// hook.cpp; the settings window is the only caller, and both live in the same
// process, so these are plain functions rather than a window message protocol.
#pragma once

#include "config.h"

namespace liyanasekara::host {

// The engine's crate version, as a process-wide constant string.
const wchar_t* Version();

// The live settings, read for the initial checkbox state.
liyanasekara::config::Config CurrentConfig();

// Applies and saves the settings; takes effect on the next keystroke.
void ApplyConfig(const liyanasekara::config::Config& config);

// Whether a newer release is already known from the last check.
bool UpdateAvailable();

// Starts a check the user asked for, or - when an update is already known -
// offers the download and install.
void CheckForUpdates();

}  // namespace liyanasekara::host
