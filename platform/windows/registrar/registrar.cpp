// Registration tool with visible results.
//
// regsvr32 reports nothing useful with /s, so this calls the DLL's exports
// directly and prints the HRESULT plus the Win32 text behind it. The 32-bit DLL
// needs a 32-bit host, so that side is handed to the SysWOW64 regsvr32.
//
// Usage:
//   registrar.exe install   build\tip_x64.dll build\tip_x86.dll
//   registrar.exe uninstall build\tip_x64.dll build\tip_x86.dll
//   registrar.exe verify
//
// Must run elevated: the TIP identity lives under HKLM.

#include <windows.h>
#include <msctf.h>

#include <cstdio>
#include <string>

namespace {

using PfnRegister = HRESULT(WINAPI*)();

constexpr wchar_t kClsid[] = L"{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}";

// Same identity as data, for the COM APIs that compare GUIDs.
const CLSID kClsidValue = {
    0xA7C3F1D2, 0x5B41, 0x4E8C, {0x9F, 0x60, 0x2D, 0x8B, 0x4E, 0x1A, 0x7C, 0x33}};

// The two language profiles the text service knows: the one it registers, and
// the one older builds registered before the FM Abhaya mode existed, kept so
// cleanup and the enable check can still name it.
const GUID kProfileUnicode = {
    0x6E1B9A40, 0x2C77, 0x4B0E, {0x8F, 0x51, 0x9A, 0x3C, 0x5D, 0x2E, 0x7B, 0x10}};
const GUID kProfileFmAbhaya = {
    0x6E1B9A40, 0x2C77, 0x4B0E, {0x8F, 0x51, 0x9A, 0x3C, 0x5D, 0x2E, 0x7B, 0x11}};

int Failures = 0;

void Report(const wchar_t* label, HRESULT hr) {
    wchar_t* message = nullptr;
    FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                       FORMAT_MESSAGE_IGNORE_INSERTS,
                   nullptr, static_cast<DWORD>(hr), 0, reinterpret_cast<wchar_t*>(&message), 0,
                   nullptr);
    std::wprintf(L"%-34s hr=0x%08lX %s", label, static_cast<unsigned long>(hr),
                 SUCCEEDED(hr) ? L"ok\n" : L"FAIL\n");
    if (FAILED(hr) && message != nullptr) {
        std::wprintf(L"    %s", message);
        ++Failures;
    }
    if (message != nullptr) {
        LocalFree(message);
    }
}

// Calls an export of our own architecture's DLL in-process.
bool CallExport(const wchar_t* dll_path, const char* export_name) {
    HMODULE module = LoadLibraryW(dll_path);
    if (module == nullptr) {
        std::wprintf(L"%-34s LoadLibrary failed, GetLastError=%lu\n", dll_path, GetLastError());
        ++Failures;
        return false;
    }
    auto fn = reinterpret_cast<PfnRegister>(GetProcAddress(module, export_name));
    if (fn == nullptr) {
        std::wprintf(L"%-34s export %hs missing\n", dll_path, export_name);
        ++Failures;
        FreeLibrary(module);
        return false;
    }
    HRESULT hr = fn();
    Report(dll_path, hr);
    return SUCCEEDED(hr);
}

// The other architecture has to go through its own regsvr32.
bool CallRegsvr32(const wchar_t* regsvr32, const wchar_t* dll_path, bool uninstall) {
    std::wstring command = L"\"";
    command += regsvr32;
    command += L"\" /s ";
    if (uninstall) {
        command += L"/u ";
    }
    command += L"\"";
    command += dll_path;
    command += L"\"";

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::wstring mutable_command = command;
    if (CreateProcessW(nullptr, mutable_command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                       nullptr, &startup, &process) == FALSE) {
        std::wprintf(L"%-34s CreateProcess failed, GetLastError=%lu\n", dll_path, GetLastError());
        ++Failures;
        return false;
    }
    WaitForSingleObject(process.hProcess, 120000);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    std::wprintf(L"%-34s regsvr32 exit=%lu\n", dll_path, exit_code);
    if (exit_code != 0) {
        ++Failures;
    }
    return exit_code == 0;
}

// Asks TSF which text services it believes exist for a language. This is the
// same enumeration the language settings keyboard list is built from, so a
// profile listed here is one the user can select.
void ListProfiles(LANGID langid) {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        Report(L"CoCreateInstance(profiles)", hr);
        return;
    }

    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void**>(&manager));
    if (FAILED(hr) || manager == nullptr) {
        Report(L"QueryInterface(ProfileMgr)", hr);
        profiles->Release();
        return;
    }

    IEnumTfInputProcessorProfiles* enumerator = nullptr;
    hr = manager->EnumProfiles(langid, &enumerator);
    if (FAILED(hr) || enumerator == nullptr) {
        Report(L"EnumProfiles", hr);
        manager->Release();
        profiles->Release();
        return;
    }

    unsigned total = 0;
    unsigned ours = 0;
    TF_INPUTPROCESSORPROFILE profile{};
    ULONG fetched = 0;
    while (enumerator->Next(1, &profile, &fetched) == S_OK && fetched == 1) {
        ++total;
        const bool is_ours = IsEqualCLSID(profile.clsid, kClsidValue);
        if (is_ours) {
            ++ours;
        }
        BSTR description = nullptr;
        profiles->GetLanguageProfileDescription(profile.clsid, profile.langid, profile.guidProfile,
                                               &description);
        // TF_IPP_FLAG_ACTIVE marks the input method the session is currently
        // using, which is the only way to tell from outside which keyboard has
        // the keystrokes.
        wchar_t flags[64] = {};
        if ((profile.dwFlags & TF_IPP_FLAG_ACTIVE) != 0) {
            wcscat_s(flags, L" ACTIVE");
        }
        if ((profile.dwFlags & TF_IPP_FLAG_ENABLED) != 0) {
            wcscat_s(flags, L" enabled");
        }
        std::wprintf(L"  %s type=%lu langid=0x%04x hkl=0x%08llx flags=0x%lx%s %s\n",
                     is_ours ? L"*" : L"-", profile.dwProfileType, profile.langid,
                     static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(profile.hkl)),
                     profile.dwFlags, flags,
                     description != nullptr ? description : L"(no description)");
        if (description != nullptr) {
            SysFreeString(description);
        }
    }

    std::wprintf(L"0x%04x profiles: %u total, %u from LiyanaSekara (%s)\n", langid, total, ours,
                 ours == 1 ? L"the one registered mode" : L"expected 1");
    if (ours != 1) {
        ++Failures;
    }

    enumerator->Release();
    manager->Release();
    profiles->Release();
}

// Switches the whole session to our profile, the way the language bar does, so
// testing does not depend on the Win+Space shortcut being noticed.
void Activate(bool disable) {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        Report(L"CoCreateInstance(profiles)", hr);
        return;
    }
    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void**>(&manager));
    if (SUCCEEDED(hr) && manager != nullptr) {
        const DWORD flags =
            TF_IPPMF_FORSESSION | (disable ? TF_IPPMF_DISABLEPROFILE : TF_IPPMF_ENABLEPROFILE);
        hr = manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, 0x045B, kClsidValue,
                                      kProfileUnicode, nullptr, flags);
        Report(disable ? L"DisableProfile(FORSESSION)" : L"ActivateProfile(FORSESSION)", hr);

        TF_INPUTPROCESSORPROFILE active{};
        if (SUCCEEDED(manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active))) {
            const bool ours = IsEqualCLSID(active.clsid, kClsidValue);
            std::wprintf(L"active now: %s type=%lu langid=0x%04x\n",
                         ours ? L"LiyanaSekara" : L"something else", active.dwProfileType,
                         active.langid);
            if (!ours) {
                ++Failures;
            }
        }
        manager->Release();
    }
    profiles->Release();
}

// Enables or disables a raw keyboard-layout profile for this user, the way the
// language list does when a keyboard is added or removed. A layout left enabled
// here keeps showing in Win+Space even after every registry entry for it is
// gone, and only TSF knows where it keeps the flag.
void SetLayout(bool enable, LANGID langid, HKL hkl) {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        Report(L"CoCreateInstance(profiles)", hr);
        return;
    }
    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void**>(&manager));
    if (SUCCEEDED(hr) && manager != nullptr) {
        hr = manager->ActivateProfile(TF_PROFILETYPE_KEYBOARDLAYOUT, langid, CLSID_NULL,
                                      GUID_NULL, hkl,
                                      enable ? TF_IPPMF_ENABLEPROFILE : TF_IPPMF_DISABLEPROFILE);
        Report(enable ? L"EnableProfile(layout)" : L"DisableProfile(layout)", hr);
        manager->Release();
    } else {
        Report(L"QueryInterface(ProfileMgr)", hr);
    }
    profiles->Release();
}

// Enables the language profile for the current user and makes it the language
// default. ctfmon only hands keystrokes to a profile it has enabled here: the
// HKLM registration alone is enough for the profile to be enumerated and
// activated, but not for key events to be routed to it.
void EnableProfiles() {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        Report(L"CoCreateInstance(profiles)", hr);
        return;
    }

    const struct {
        const wchar_t* label;
        const GUID* guid;
    } entries[] = {
        {L"EnableLanguageProfile(Unicode)", &kProfileUnicode},
    };
    for (const auto& entry : entries) {
        hr = profiles->EnableLanguageProfile(kClsidValue, 0x045B, *entry.guid, TRUE);
        Report(entry.label, hr);

        BOOL enabled = FALSE;
        if (SUCCEEDED(profiles->IsEnabledLanguageProfile(kClsidValue, 0x045B, *entry.guid,
                                                         &enabled))) {
            std::wprintf(L"%-34s %s\n", L"  now enabled", enabled ? L"yes" : L"NO");
            if (!enabled) {
                ++Failures;
            }
        }
    }

    // A profile registered by an older build and since dropped would still be
    // enumerated, so it is explicitly disabled here.
    profiles->EnableLanguageProfile(kClsidValue, 0x045B, kProfileFmAbhaya, FALSE);

    hr = profiles->SetDefaultLanguageProfile(0x045B, kClsidValue, kProfileUnicode);
    Report(L"SetDefaultLanguageProfile", hr);

    // Makes the profile the language's active input method, which is what makes
    // ctfmon route keystrokes to the service rather than to a plain layout.
    hr = profiles->ActivateLanguageProfile(kClsidValue, 0x045B, kProfileUnicode);
    Report(L"ActivateLanguageProfile", hr);

    // Read the default back, which is what ctfmon consults when a window with
    // the Sinhala language takes focus.
    CLSID default_clsid{};
    GUID default_guid{};
    hr = profiles->GetDefaultLanguageProfile(0x045B, GUID_TFCAT_TIP_KEYBOARD, &default_clsid,
                                             &default_guid);
    if (SUCCEEDED(hr)) {
        const bool unicode_default = IsEqualCLSID(default_clsid, kClsidValue) &&
                                     IsEqualGUID(default_guid, kProfileUnicode);
        std::wprintf(L"%-34s %s\n", L"default profile for si-LK",
                     unicode_default ? L"LiyanaSekara" : L"not ours");
        if (!unicode_default) {
            ++Failures;
        }
    } else {
        Report(L"GetDefaultLanguageProfile", hr);
    }

    profiles->Release();
}

void Verify() {    const std::wstring clsid_path = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsid;
    const std::wstring inproc = clsid_path + L"\\InprocServer32";
    const std::wstring wow_inproc =
        std::wstring(L"SOFTWARE\\Classes\\Wow6432Node\\CLSID\\") + kClsid + L"\\InprocServer32";
    const std::wstring tip =
        std::wstring(L"SOFTWARE\\Microsoft\\CTF\\TIP\\") + kClsid + L"\\LanguageProfile\\0x0000045b";

    struct Check {
        const wchar_t* label;
        HKEY root;
        const std::wstring* path;
    };
    const Check checks[] = {
        {L"64-bit InprocServer32", HKEY_LOCAL_MACHINE, &inproc},
        {L"32-bit InprocServer32", HKEY_LOCAL_MACHINE, &wow_inproc},
        {L"CTF TIP language profile", HKEY_LOCAL_MACHINE, &tip},
    };
    for (const auto& check : checks) {
        HKEY key = nullptr;
        LONG status = RegOpenKeyExW(check.root, check.path->c_str(), 0, KEY_READ, &key);
        const bool ok = status == ERROR_SUCCESS;
        std::wprintf(L"%-34s %s\n", check.label, ok ? L"present" : L"MISSING");
        if (!ok) {
            ++Failures;
        }
        if (ok) {
            RegCloseKey(key);
        }
    }
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        std::wprintf(L"usage: registrar.exe install|uninstall <x64 dll> <x86 dll>\n"
                     L"       registrar.exe enable|verify|profiles|activate|deactivate\n");
        return 2;
    }

    const std::wstring action = argv[1];

    const HRESULT coinit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(coinit);

    if (action == L"enable") {
        EnableProfiles();
        if (uninit) {
            CoUninitialize();
        }
        return Failures == 0 ? 0 : 1;
    }

    if (action == L"deactivate") {
        Activate(true);
        if (uninit) {
            CoUninitialize();
        }
        return Failures == 0 ? 0 : 1;
    }

    if (action == L"activate") {
        Activate(false);
        if (uninit) {
            CoUninitialize();
        }
        return Failures == 0 ? 0 : 1;
    }

    if (action == L"layout") {
        // registrar.exe layout <langid-hex> <hkl-hex> on|off
        if (argc < 5) {
            std::wprintf(L"usage: registrar.exe layout <langid-hex> <hkl-hex> on|off\n");
            return 2;
        }
        const LANGID langid = static_cast<LANGID>(wcstoul(argv[2], nullptr, 16));
        const HKL hkl = reinterpret_cast<HKL>(static_cast<uintptr_t>(wcstoul(argv[3], nullptr, 16)));
        SetLayout(wcscmp(argv[4], L"on") == 0, langid, hkl);
        if (uninit) {
            CoUninitialize();
        }
        return Failures == 0 ? 0 : 1;
    }

    if (action == L"profiles") {
        LANGID langid = 0x045B;
        if (argc > 2) {
            langid = static_cast<LANGID>(wcstoul(argv[2], nullptr, 16));
        }
        ListProfiles(langid);
        if (uninit) {
            CoUninitialize();
        }
        return Failures == 0 ? 0 : 1;
    }

    if (action == L"verify") {
        Verify();
        std::wprintf(L"%s\n", Failures == 0 ? L"verify passed" : L"verify FAILED");
        return Failures == 0 ? 0 : 1;
    }

    if (argc < 4) {
        std::wprintf(L"install/uninstall need both DLL paths\n");
        return 2;
    }

    const bool uninstall = action == L"uninstall";
    const char* export_name = uninstall ? "DllUnregisterServer" : "DllRegisterServer";

    wchar_t system_root[MAX_PATH] = {};
    GetWindowsDirectoryW(system_root, MAX_PATH);
    const std::wstring regsvr32_32 = std::wstring(system_root) + L"\\SysWOW64\\regsvr32.exe";

    // x64 DLL in-process, x86 DLL through its own regsvr32 host.
    CallExport(argv[2], export_name);
    CallRegsvr32(regsvr32_32.c_str(), argv[3], uninstall);

    std::wprintf(L"\n");
    Verify();
    std::wprintf(L"%s\n", Failures == 0 ? L"registration succeeded" : L"registration FAILED");
    return Failures == 0 ? 0 : 1;
}
