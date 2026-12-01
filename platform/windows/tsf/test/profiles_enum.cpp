// Dumps every input profile TSF knows about, the same list the Win+Space
// switcher and the Settings keyboard list are built from: one line per
// profile with its type (text service or keyboard layout), language, ids,
// and the layout handle. A language with two entries here is the "extra
// keyboard" the switcher shows.

#include <initguid.h>
#include <windows.h>
#include <msctf.h>

#include <cstdio>
#include <objbase.h>

int main() {
    const HRESULT coinit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(coinit)) {
        std::printf("CoInitializeEx failed: 0x%08lx\n", coinit);
        return 1;
    }

    ITfInputProcessorProfileMgr* manager = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                  CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void**>(&manager));
    if (FAILED(hr) || manager == nullptr) {
        std::printf("CoCreateInstance failed: 0x%08lx\n", hr);
        CoUninitialize();
        return 1;
    }

    IEnumTfInputProcessorProfiles* enumerator = nullptr;
    hr = manager->EnumProfiles(0, &enumerator);
    if (FAILED(hr) || enumerator == nullptr) {
        std::printf("EnumProfiles failed: 0x%08lx\n", hr);
        manager->Release();
        CoUninitialize();
        return 1;
    }

    std::printf("profiles TSF would offer:\n");
    TF_INPUTPROCESSORPROFILE profiles[16] = {};
    ULONG fetched = 0;
    while (enumerator->Next(16, profiles, &fetched) == S_OK && fetched > 0) {
        for (ULONG i = 0; i < fetched; ++i) {
            const TF_INPUTPROCESSORPROFILE& p = profiles[i];
            const char* type = p.dwProfileType == TF_PROFILETYPE_KEYBOARDLAYOUT ? "layout"
                             : p.dwProfileType == TF_PROFILETYPE_INPUTPROCESSOR ? "TIP    "
                             : "other  ";
            std::printf("  %s langid=0x%04X clsid=0x%08X profile=0x%08X hkl=0x%p "
                        "hklSub=0x%p flags=0x%lx caps=0x%lx\n",
                        type, p.langid, p.clsid.Data1, p.guidProfile.Data1, p.hkl,
                        p.hklSubstitute, p.dwFlags, p.dwCaps);
        }
    }

    enumerator->Release();
    manager->Release();
    CoUninitialize();
    return 0;
}
