// COM server plumbing: class factory, exports, and TIP registration.
//
// Registration writes under HKLM (COM server plus the CTF text input processor
// identity), so DllRegisterServer needs an elevated caller. The profiles it adds
// are what make the service appear under Settings > Time & language > Language >
// Sinhala > Keyboards.

#include <windows.h>
#include <msctf.h>

#include <string>

#include "liyanasekara.h"

namespace liyanasekara {

const CLSID CLSID_TextService = {
    0xA7C3F1D2,
    0x5B41,
    0x4E8C,
    {0x9F, 0x60, 0x2D, 0x8B, 0x4E, 0x1A, 0x7C, 0x33}};

const GUID GUID_ProfileUnicode = {
    0x6E1B9A40,
    0x2C77,
    0x4B0E,
    {0x8F, 0x51, 0x9A, 0x3C, 0x5D, 0x2E, 0x7B, 0x10}};

const GUID GUID_ProfileFmAbhaya = {
    0x6E1B9A40,
    0x2C77,
    0x4B0E,
    {0x8F, 0x51, 0x9A, 0x3C, 0x5D, 0x2E, 0x7B, 0x11}};

namespace {

HMODULE g_instance = nullptr;
LONG g_object_count = 0;

constexpr wchar_t kClsidKey[] = L"Software\\Classes\\CLSID\\{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}";

class CClassFactory final : public IClassFactory {
  public:
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (ppv == nullptr) {
            return E_INVALIDARG;
        }
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_IClassFactory) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return 2; }
    STDMETHODIMP_(ULONG) Release() override { return 1; }

    STDMETHODIMP CreateInstance(IUnknown* outer, REFIID riid, void** ppv) override {
        if (ppv == nullptr) {
            return E_INVALIDARG;
        }
        *ppv = nullptr;
        if (outer != nullptr) {
            return CLASS_E_NOAGGREGATION;
        }
        IUnknown* service = CreateTextService();
        if (service == nullptr) {
            return E_OUTOFMEMORY;
        }
        HRESULT hr = service->QueryInterface(riid, ppv);
        service->Release();
        return hr;
    }

    STDMETHODIMP LockServer(BOOL lock) override {
        if (lock) {
            InterlockedIncrement(&g_object_count);
        } else {
            InterlockedDecrement(&g_object_count);
        }
        return S_OK;
    }
};

CClassFactory g_class_factory;

std::wstring ModulePath() {
    wchar_t path[MAX_PATH] = {};
    DWORD length = GetModuleFileNameW(g_instance, path, MAX_PATH);
    return std::wstring(path, length);
}

HRESULT SetValue(HKEY root, const wchar_t* subkey, const wchar_t* name, const std::wstring& value) {
    HKEY key = nullptr;
    LONG status = RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &key, nullptr);
    if (status != ERROR_SUCCESS) {
        return HRESULT_FROM_WIN32(status);
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    status = RegSetValueExW(key, name, 0, REG_SZ,
                            reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    return HRESULT_FROM_WIN32(status);
}

void DeleteTree(HKEY root, const wchar_t* subkey) {
    RegDeleteTreeW(root, subkey);
}

HRESULT RegisterComServer(const std::wstring& dll_path) {
    HRESULT hr = SetValue(HKEY_LOCAL_MACHINE, kClsidKey, nullptr, L"LiyanaSekara Sinhala Text Service");
    if (FAILED(hr)) {
        return hr;
    }
    const std::wstring inproc = std::wstring(kClsidKey) + L"\\InprocServer32";
    hr = SetValue(HKEY_LOCAL_MACHINE, inproc.c_str(), nullptr, dll_path);
    if (FAILED(hr)) {
        return hr;
    }
    return SetValue(HKEY_LOCAL_MACHINE, inproc.c_str(), L"ThreadingModel", L"Apartment");
}

HRESULT RegisterProfiles(const std::wstring& icon_path) {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        return hr;
    }

    hr = profiles->Register(CLSID_TextService);
    if (FAILED(hr)) {
        profiles->Release();
        return hr;
    }

    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void**>(&manager));
    if (SUCCEEDED(hr) && manager != nullptr) {
        // One profile: the FM Abhaya mode is not wired yet (P2), so a second
        // profile here would show a second, identical Sinhala keyboard. The
        // legacy profile comes back with the mode that needs it.
        manager->RegisterProfile(CLSID_TextService, kLangIdSinhala, GUID_ProfileUnicode,
                                 kProfileDescUnicode,
                                 static_cast<ULONG>(wcslen(kProfileDescUnicode)),
                                 icon_path.c_str(), static_cast<ULONG>(icon_path.size()), 0,
                                 nullptr, /* hklsubstitute */
                                 0,       /* dwPreferredLayout */
                                 TRUE,    /* enabled by default */
                                 0);      /* dwFlags */
        manager->Release();
    }

    profiles->Release();
    return hr;
}

// Capability categories a Windows 10 IME is expected to declare. msctf.h only
// declares four TFCAT ids, so these are spelled out; a text service that omits
// COMLESS or INPUTMODECOMPARTMENT is not treated as a full input method.
const GUID GUID_TFCAT_TIPCAP_UIELEMENTENABLED = {
    0x49D2F9CF, 0x1F5E, 0x11D7, {0xA6, 0xD3, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C}};
const GUID GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT = {
    0xCCF05DD7, 0x4A87, 0x11D7, {0xA6, 0xE2, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C}};
const GUID GUID_TFCAT_TIPCAP_COMLESS = {
    0x364215D9, 0x75BC, 0x11D7, {0xA6, 0xEF, 0x00, 0x06, 0x5B, 0x84, 0x43, 0x5C}};
const GUID GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT = {
    0x13A016DF, 0x560B, 0x46CD, {0x94, 0x7A, 0x4C, 0x3A, 0xF1, 0xE0, 0xE3, 0x5D}};
const GUID GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT = {
    0x25504FB4, 0x7BAB, 0x4BC1, {0x9C, 0x69, 0xCF, 0x81, 0x89, 0x0F, 0x0E, 0xF5}};
const GUID GUID_TFCAT_TIPCAP_WOW16 = {
    0xC7FAB38C, 0x1D0A, 0x4096, {0xAE, 0xFF, 0xA8, 0xCE, 0x77, 0xA3, 0x96, 0xDE}};
const GUID GUID_TFCAT_TIPCAP_SECUREMODE = {
    0x75CD8B38, 0x7B15, 0x4F8A, {0x99, 0x53, 0xF5, 0xED, 0x3C, 0x4F, 0x1C, 0x2D}};

HRESULT RegisterCategory() {
    ITfCategoryMgr* categories = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfCategoryMgr, reinterpret_cast<void**>(&categories));
    if (FAILED(hr) || categories == nullptr) {
        return hr;
    }
    const GUID* const category_ids[] = {
        &GUID_TFCAT_TIP_KEYBOARD,
        &GUID_TFCAT_TIPCAP_UIELEMENTENABLED,
        &GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
        &GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
        &GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
        &GUID_TFCAT_TIPCAP_COMLESS,
        &GUID_TFCAT_TIPCAP_WOW16,
        &GUID_TFCAT_TIPCAP_SECUREMODE,
    };
    for (const GUID* category : category_ids) {
        categories->RegisterCategory(CLSID_TextService, *category, CLSID_TextService);
    }
    categories->Release();
    return S_OK;
}

HRESULT RevokeCategory() {
    ITfCategoryMgr* categories = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfCategoryMgr, reinterpret_cast<void**>(&categories));
    if (FAILED(hr) || categories == nullptr) {
        return hr;
    }
    const GUID* const category_ids[] = {
        &GUID_TFCAT_TIP_KEYBOARD,
        &GUID_TFCAT_TIPCAP_UIELEMENTENABLED,
        &GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
        &GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
        &GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
        &GUID_TFCAT_TIPCAP_COMLESS,
        &GUID_TFCAT_TIPCAP_WOW16,
        &GUID_TFCAT_TIPCAP_SECUREMODE,
    };
    for (const GUID* category : category_ids) {
        categories->UnregisterCategory(CLSID_TextService, *category, CLSID_TextService);
    }
    categories->Release();
    return S_OK;
}

HRESULT RevokeProfiles() {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        return hr;
    }
    ITfInputProcessorProfileMgr* manager = nullptr;
    if (SUCCEEDED(profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                           reinterpret_cast<void**>(&manager))) &&
        manager != nullptr) {
        // The FM Abhaya profile is still revoked: builds before it was dropped
        // from registration may have left it behind.
        manager->UnregisterProfile(CLSID_TextService, kLangIdSinhala, GUID_ProfileUnicode, 0);
        manager->UnregisterProfile(CLSID_TextService, kLangIdSinhala, GUID_ProfileFmAbhaya, 0);
        manager->Release();
    }
    profiles->Unregister(CLSID_TextService);
    profiles->Release();
    return S_OK;
}

}  // namespace

void TrackObjectCreated() { InterlockedIncrement(&g_object_count); }

void TrackObjectDestroyed() { InterlockedDecrement(&g_object_count); }

// The language bar draws a profile's icon from an icon file with an index. The DLL
// has no resource section here (the local SDK carries no rc.exe), so the brand icon
// that ships beside it is used instead, and the DLL is only a fallback.
std::wstring ProfileIconPath(const std::wstring& dll_path) {
    const size_t slash = dll_path.find_last_of(L'\\');
    if (slash == std::wstring::npos) {
        return dll_path;
    }
    const std::wstring icon = dll_path.substr(0, slash + 1) + L"liyanasekara.ico";
    return GetFileAttributesW(icon.c_str()) == INVALID_FILE_ATTRIBUTES ? dll_path : icon;
}

HRESULT RegisterServer(bool install) {
    const HRESULT coinit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(coinit);

    HRESULT hr = S_OK;
    const std::wstring dll_path = ModulePath();

    if (install) {
        hr = RegisterComServer(dll_path);
        if (SUCCEEDED(hr)) {
            hr = RegisterProfiles(ProfileIconPath(dll_path));
        }
        if (SUCCEEDED(hr)) {
            hr = RegisterCategory();
        }
    } else {
        RevokeCategory();
        RevokeProfiles();
        // The profiles must be gone before the CLSID key, or the language list
        // keeps a dangling entry.
        DeleteTree(HKEY_LOCAL_MACHINE, kClsidKey);
        hr = S_OK;
    }

    if (uninit) {
        CoUninitialize();
    }
    return hr;
}

}  // namespace liyanasekara

extern "C" {

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        liyanasekara::g_instance = instance;
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

HRESULT WINAPI DllGetClassObject(REFCLSID clsid, REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_INVALIDARG;
    }
    *ppv = nullptr;
    if (!IsEqualCLSID(clsid, liyanasekara::CLSID_TextService)) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }
    return liyanasekara::g_class_factory.QueryInterface(riid, ppv);
}

HRESULT WINAPI DllCanUnloadNow() {
    return liyanasekara::g_object_count == 0 ? S_OK : S_FALSE;
}

HRESULT WINAPI DllRegisterServer() {
    return liyanasekara::RegisterServer(true);
}

HRESULT WINAPI DllUnregisterServer() {
    return liyanasekara::RegisterServer(false);
}

}  // extern "C"
