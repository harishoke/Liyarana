#include "log.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>

namespace liyanasekara {
namespace {

HANDLE g_file = INVALID_HANDLE_VALUE;
bool g_opened = false;

// One file per process: a text service is loaded into every application that has
// focus, and interleaving them would be unreadable.
HANDLE LogFile() {
    if (g_opened) {
        return g_file;
    }
    g_opened = true;

    wchar_t directory[MAX_PATH] = {};
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) {
        return INVALID_HANDLE_VALUE;
    }
    wcscat_s(directory, L"\\LiyanaSekara");
    CreateDirectoryW(directory, nullptr);

    wchar_t path[MAX_PATH] = {};
    if (swprintf_s(path, L"%s\\tip-%lu.log", directory, GetCurrentProcessId()) <= 0) {
        return INVALID_HANDLE_VALUE;
    }
    g_file = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return g_file;
}

}  // namespace

void LogLine(const wchar_t* format, ...) {
    HANDLE file = LogFile();
    if (file == INVALID_HANDLE_VALUE) {
        return;
    }

    wchar_t message[512] = {};
    va_list args;
    va_start(args, format);
    const int message_length = _vsnwprintf_s(message, _TRUNCATE, format, args);
    va_end(args);
    if (message_length <= 0) {
        return;
    }

    SYSTEMTIME now{};
    GetLocalTime(&now);
    wchar_t line[640] = {};
    const int line_length = swprintf_s(line, L"%02u:%02u:%02u.%03u %s\r\n", now.wHour, now.wMinute,
                                       now.wSecond, now.wMilliseconds, message);
    if (line_length <= 0) {
        return;
    }

    DWORD written = 0;
    WriteFile(file, line, static_cast<DWORD>(line_length * sizeof(wchar_t)), &written, nullptr);
}

}  // namespace liyanasekara
