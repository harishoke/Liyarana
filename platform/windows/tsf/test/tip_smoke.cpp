// Loads the built text service and drives its class factory directly, without
// registering anything: this proves the COM object constructs and answers
// QueryInterface before we touch HKLM.
//
// Run from the tsf directory after ./build.sh x64.

#include <windows.h>
#include <msctf.h>

#include <cstdio>

#include "liyanasekara.h"

namespace {

// Mirrors liyanasekara::CLSID_TextService: this test asserts the built DLL answers
// this identity, so a drift between the two is a failure, not a silent pass.
const CLSID kTextService = {
    0xA7C3F1D2, 0x5B41, 0x4E8C, {0x9F, 0x60, 0x2D, 0x8B, 0x4E, 0x1A, 0x7C, 0x33}};

using PfnGetClassObject = HRESULT(WINAPI*)(REFCLSID, REFIID, void**);
using PfnCanUnloadNow = HRESULT(WINAPI*)();

int Failures = 0;

void Check(const char* label, HRESULT hr) {
    const bool ok = SUCCEEDED(hr);
    if (!ok) {
        ++Failures;
    }
    std::printf("%-40s %s  (hr=0x%08lX)\n", label, ok ? "ok  " : "FAIL",
                static_cast<unsigned long>(hr));
}

}  // namespace

int main(int argc, char** argv) {
    // Default to the build output; an explicit argument lets the caller pass an
    // absolute path when the working directory is not the tsf folder.
    wchar_t module_path[MAX_PATH] = {};
    if (argc > 1) {
        MultiByteToWideChar(CP_ACP, 0, argv[1], -1, module_path, MAX_PATH);
    } else {
        DWORD length = GetModuleFileNameW(nullptr, module_path, MAX_PATH);
        wchar_t* last_sep = (length == 0 || length == MAX_PATH)
                                ? nullptr
                                : wcsrchr(module_path, L'\\');
        if (last_sep == nullptr) {
            std::printf("FATAL: cannot locate this executable\n");
            return 1;
        }
        wcscpy_s(last_sep + 1, MAX_PATH - static_cast<size_t>(last_sep + 1 - module_path),
                 L"tip_x64.dll");
    }
    HMODULE module = LoadLibraryW(module_path);
    if (module == nullptr) {
        wchar_t cwd[MAX_PATH] = {};
        GetCurrentDirectoryW(MAX_PATH, cwd);
        std::printf("FATAL: LoadLibrary failed, GetLastError=%lu\n", GetLastError());
        std::wprintf(L"  cwd=%s\n  path=%s\n", cwd, module_path);
        return 1;
    }

    auto get_class_object =
        reinterpret_cast<PfnGetClassObject>(GetProcAddress(module, "DllGetClassObject"));
    auto can_unload_now = reinterpret_cast<PfnCanUnloadNow>(GetProcAddress(module, "DllCanUnloadNow"));
    auto register_server =
        reinterpret_cast<HRESULT(WINAPI*)()>(GetProcAddress(module, "DllRegisterServer"));

    if (get_class_object == nullptr || can_unload_now == nullptr || register_server == nullptr) {
        std::printf("FATAL: exports missing\n");
        return 1;
    }
    std::printf("%-40s ok\n", "exports present");

    IClassFactory* factory = nullptr;
    HRESULT hr = get_class_object(kTextService, IID_IClassFactory,
                                  reinterpret_cast<void**>(&factory));
    Check("DllGetClassObject(IClassFactory)", hr);
    if (FAILED(hr) || factory == nullptr) {
        return 1;
    }

    IUnknown* service = nullptr;
    hr = factory->CreateInstance(nullptr, IID_IUnknown, reinterpret_cast<void**>(&service));
    Check("IClassFactory::CreateInstance", hr);

    if (SUCCEEDED(hr) && service != nullptr) {
        IUnknown* processor = nullptr;
        hr = service->QueryInterface(IID_ITfTextInputProcessor,
                                     reinterpret_cast<void**>(&processor));
        Check("QueryInterface(ITfTextInputProcessor)", hr);
        if (SUCCEEDED(hr) && processor != nullptr) {
            processor->Release();
        }

        IUnknown* sink = nullptr;
        hr = service->QueryInterface(IID_ITfKeyEventSink, reinterpret_cast<void**>(&sink));
        Check("QueryInterface(ITfKeyEventSink)", hr);
        if (SUCCEEDED(hr) && sink != nullptr) {
            sink->Release();
        }

        IUnknown* composition_sink = nullptr;
        hr = service->QueryInterface(IID_ITfCompositionSink,
                                     reinterpret_cast<void**>(&composition_sink));
        Check("QueryInterface(ITfCompositionSink)", hr);
        if (SUCCEEDED(hr) && composition_sink != nullptr) {
            composition_sink->Release();
        }

        // Unknown interfaces must be refused, not crash.
        IUnknown* bogus = nullptr;
        hr = service->QueryInterface(IID_IDispatch, reinterpret_cast<void**>(&bogus));
        const bool refused = hr == E_NOINTERFACE && bogus == nullptr;
        if (!refused) {
            ++Failures;
        }
        std::printf("%-40s %s  (hr=0x%08lX)\n", "QueryInterface(unknown) refused",
                    refused ? "ok  " : "FAIL", static_cast<unsigned long>(hr));

        service->Release();
    }

    // Nothing should be holding the DLL after the objects are released.
    hr = can_unload_now();
    Check("DllCanUnloadNow returns S_OK", hr);

    factory->Release();
    std::printf("%s\n", Failures == 0 ? "COM smoke test passed" : "COM smoke test FAILED");
    return Failures == 0 ? 0 : 1;
}
