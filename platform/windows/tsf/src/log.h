// Minimal diagnostic log. Lives in the DLL so a text service can report what it
// did from inside somebody else's process, where there is no console.
#pragma once

namespace liyanasekara {

// Appends one timestamped line to %LOCALAPPDATA%\LiyanaSekara\tip-<pid>.log.
// Best effort: failing to log must never disturb typing.
void LogLine(const wchar_t* format, ...);

}  // namespace liyanasekara
