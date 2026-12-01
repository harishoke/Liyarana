// The settings window: the one real window this app has.
//
// The tray menu opens it and the update check reports into it. It is not a
// dialog resource - the build has no rc.exe - so the controls are created in
// code and laid out once, in dialog units converted to pixels, so the window
// stays readable at any DPI.
//
// The window runs on the hook's message loop. That is safe: the loop keeps
// pumping while the window is open, so the low-level keyboard hook keeps
// receiving its callbacks.
#pragma once

#include <windows.h>

namespace liyanasekara::settings {

// Creates the window once per process; brings it to the front if it is open.
// Returns silently when the window class cannot be registered.
void Show();

// Called by the host when a check the user asked for finishes, or when the
// startup check finds something. Status strings already read as a sentence;
// the window only shows them.
void OnCheckResult(const wchar_t* status);

// True while the window is open, so the host knows its update state has a
// listener.
bool Open();

}  // namespace liyanasekara::settings
