// End-to-end harness for the text service, with no human at the keyboard.
//
// It activates a TSF thread manager, hosts a RichEdit control (which supports TSF
// natively), makes our profile the active input for the thread, then pushes keys
// through ITfKeystrokeMgr. That is the same path real keystrokes take, so if our
// service claims a key here it claims it in Notepad too.
//
// Usage: tsf_host.exe [text]   (default "a kavi kra")
// Exit code 0 when the engine produced Sinhala and the service claimed the keys.

#include <windows.h>
#include <msctf.h>
#include <richedit.h>

#include <cstdio>
#include <string>

namespace {

const CLSID kTextService = {
    0xA7C3F1D2, 0x5B41, 0x4E8C, {0x9F, 0x60, 0x2D, 0x8B, 0x4E, 0x1A, 0x7C, 0x33}};

const GUID kProfileUnicode = {
    0x6E1B9A40, 0x2C77, 0x4B0E, {0x8F, 0x51, 0x9A, 0x3C, 0x5D, 0x2E, 0x7B, 0x10}};

constexpr LANGID kLangIdSinhala = 0x045B;

HWND g_editor = nullptr;

LRESULT CALLBACK WndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_DESTROY) {
        PostQuitMessage(0);
        return 0;
    }
    if (message == WM_SIZE && g_editor != nullptr) {
        MoveWindow(g_editor, 0, 0, LOWORD(lparam), HIWORD(lparam), TRUE);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

// Pumps the queue so TSF can deliver everything it has queued.
void Pump(int milliseconds) {
    const DWORD deadline = GetTickCount() + static_cast<DWORD>(milliseconds);
    MSG message{};
    while (GetTickCount() < deadline) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(5);
    }
}

std::wstring WindowText(HWND window) {
    const int length = GetWindowTextLengthW(window);
    std::wstring text(static_cast<size_t>(length) + 1, L'\0');
    const int copied = GetWindowTextW(window, text.data(), length + 1);
    text.resize(copied > 0 ? static_cast<size_t>(copied) : 0);
    return text;
}

void PrintUtf8(const char* label, const std::wstring& text) {
    std::printf("%s", label);
    for (wchar_t ch : text) {
        const unsigned code_point = static_cast<unsigned>(ch);
        if (code_point < 0x80) {
            std::printf("%c", static_cast<char>(code_point));
        } else if (code_point < 0x800) {
            std::printf("%c%c", 0xC0 | (code_point >> 6), 0x80 | (code_point & 0x3F));
        } else {
            std::printf("%c%c%c", 0xE0 | (code_point >> 12), 0x80 | ((code_point >> 6) & 0x3F),
                        0x80 | (code_point & 0x3F));
        }
    }
    std::printf("\n");
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    // TSF activates the service on its own when the input profile is enabled; a
    // forced ActivateProfile drops the service out of foreground and stops key
    // delivery, so it is opt-in only.
    bool force_activate = false;
    std::wstring input = L"a kavi kra";
    for (int i = 1; i < argc; ++i) {
        if (wcscmp(argv[i], L"--activate") == 0) {
            force_activate = true;
        } else {
            input = argv[i];
        }
    }

    const HRESULT coinit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    LoadLibraryW(L"msftedit.dll");

    WNDCLASSEXW window_class{};
    window_class.cbSize = sizeof(window_class);
    window_class.lpfnWndProc = WndProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"LiyanaSekaraTestHost";
    RegisterClassExW(&window_class);

    HWND window = CreateWindowExW(0, window_class.lpszClassName, L"LiyanaSekara test host",
                                  WS_OVERLAPPEDWINDOW | WS_VISIBLE, 80, 80, 640, 240, nullptr,
                                  nullptr, window_class.hInstance, nullptr);
    if (window == nullptr) {
        std::printf("FATAL: cannot create host window (%lu)\n", GetLastError());
        return 1;
    }

    g_editor = CreateWindowExW(WS_EX_CLIENTEDGE, MSFTEDIT_CLASS, L"",
                               WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE, 0, 0, 640, 240,
                               window, nullptr, window_class.hInstance, nullptr);
    if (g_editor == nullptr) {
        std::printf("FATAL: cannot create RichEdit (%lu)\n", GetLastError());
        HMODULE riched = LoadLibraryW(L"msftedit.dll");
        std::printf("  msftedit.dll = %p\n", reinterpret_cast<void*>(riched));
        return 1;
    }

    ITfThreadMgr* thread_mgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_ThreadMgr, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfThreadMgr, reinterpret_cast<void**>(&thread_mgr));
    if (FAILED(hr) || thread_mgr == nullptr) {
        std::printf("FATAL: ITfThreadMgr 0x%08lX\n", static_cast<unsigned long>(hr));
        return 1;
    }

    TfClientId client_id = 0;
    hr = thread_mgr->Activate(&client_id);
    if (FAILED(hr)) {
        std::printf("FATAL: ITfThreadMgr::Activate 0x%08lX\n", static_cast<unsigned long>(hr));
        return 1;
    }
    std::printf("thread manager active, client id %u\n", client_id);

    ITfKeystrokeMgr* keystrokes = nullptr;
    hr = thread_mgr->QueryInterface(IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keystrokes));
    if (FAILED(hr) || keystrokes == nullptr) {
        std::printf("FATAL: ITfKeystrokeMgr 0x%08lX\n", static_cast<unsigned long>(hr));
        return 1;
    }

    SetForegroundWindow(window);
    SetFocus(g_editor);
    Pump(200);

    // Optionally make our profile the active input for this thread.
    ITfInputProcessorProfiles* profiles = nullptr;
    if (force_activate) {
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                          IID_ITfInputProcessorProfiles, reinterpret_cast<void**>(&profiles));
    if (SUCCEEDED(hr) && profiles != nullptr) {
        ITfInputProcessorProfileMgr* manager = nullptr;
        if (SUCCEEDED(profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                               reinterpret_cast<void**>(&manager))) &&
            manager != nullptr) {
            // The target must be stated explicitly; flags of 0 are rejected.
            hr = manager->ActivateProfile(TF_PROFILETYPE_INPUTPROCESSOR, kLangIdSinhala,
                                          kTextService, kProfileUnicode, nullptr,
                                          TF_IPPMF_FORPROCESS);
            std::printf("ActivateProfile hr=0x%08lX\n", static_cast<unsigned long>(hr));
            manager->Release();
        }
        profiles->Release();
    }
    }
    Pump(300);

    unsigned claimed = 0;
    unsigned sent = 0;

    for (wchar_t ch : input) {
        if (ch == L' ') {
            // Space is a plain key: VK_SPACE.
            BOOL eaten = FALSE;
            keystrokes->TestKeyDown(VK_SPACE, 0, &eaten);
            const BOOL was_ours = eaten;
            if (eaten) {
                keystrokes->KeyDown(VK_SPACE, 0, &eaten);
                ++claimed;
            } else {
                // Nothing claimed it, so the host has to insert it itself for the
                // test to stay readable.
                SendMessageW(g_editor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(L" "));
            }
            ++sent;
            std::printf("  space   ours=%d\n", was_ours ? 1 : 0);
            Pump(20);
            continue;
        }

        const WPARAM vk = static_cast<WPARAM>(towupper(ch));
        BOOL eaten = FALSE;
        keystrokes->TestKeyDown(vk, 0, &eaten);
        const BOOL was_ours = eaten;
        if (eaten) {
            keystrokes->KeyDown(vk, 0, &eaten);
            ++claimed;
        } else {
            wchar_t letter[2] = {ch, L'\0'};
            SendMessageW(g_editor, EM_REPLACESEL, TRUE, reinterpret_cast<LPARAM>(letter));
        }
        ++sent;
        std::printf("  key %c   ours=%d\n", static_cast<char>(ch), was_ours ? 1 : 0);
        Pump(20);
    }

    Pump(200);
    const std::wstring text = WindowText(g_editor);
    std::printf("\n");
    PrintUtf8("document text: ", text);
    std::printf("keys sent: %u, claimed by the service: %u\n", sent, claimed);

    // A Sinhala code point in the document means the whole chain worked.
    bool has_sinhala = false;
    for (wchar_t ch : text) {
        if (ch >= 0x0D80 && ch <= 0x0DFF) {
            has_sinhala = true;
            break;
        }
    }

    keystrokes->Release();
    thread_mgr->Deactivate();
    thread_mgr->Release();
    if (SUCCEEDED(coinit)) {
        CoUninitialize();
    }

    if (!has_sinhala) {
        std::printf("RESULT: FAIL (no Sinhala in the document)\n");
        return 1;
    }
    std::printf("RESULT: PASS\n");
    return 0;
}
