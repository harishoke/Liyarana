// What the tray menu and the settings path need from the host process.
// Implemented by hook.cpp. The settings window itself is a separate process
// now and talks to the host through the registry and one broadcast message, so
// what is left here is the tray's own use of the same code.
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
