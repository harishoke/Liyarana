// TSF text service: owns the composition range and forwards keystrokes to the
// Rust engine. No candidate window and no display attributes yet, so composition
// text looks like committed text; the engine commits on every separator, so in
// practice the difference is invisible.

#include <windows.h>
#include <msctf.h>

#include <string>
#include <utility>

#include "engine_ffi.h"
#include "liyanasekara.h"
#include "log.h"

// MinGW's msctf.h predates a few SDK constants. Guarding keeps one source file
// building against either header with identical behaviour.
#ifndef TF_CLIENTID_NULL
constexpr TfClientId TF_CLIENTID_NULL = 0;
#endif

namespace liyanasekara {
namespace {

constexpr ULONG kKeyEventSinkAdvise = 0;

class CTextService;

// What the session should do with the composition text.
enum class EditKind { Update, Commit };

class CEditSession final : public ITfEditSession {
  public:
    CEditSession(CTextService* service, EditKind kind, std::wstring text)
        : service_(service), kind_(kind), text_(std::move(text)), refs_(1) {}

    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override;
    STDMETHODIMP_(ULONG) AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }

    STDMETHODIMP_(ULONG) Release() override {
        LONG remaining = InterlockedDecrement(&refs_);
        if (remaining == 0) {
            delete this;
        }
        return static_cast<ULONG>(remaining);
    }

    STDMETHODIMP DoEditSession(TfEditCookie ec) override;

  private:
    ~CEditSession() = default;

    CTextService* service_;
    EditKind kind_;
    std::wstring text_;
    LONG refs_;
};

class CTextService final : public ITfTextInputProcessorEx,
                           public ITfThreadMgrEventSink,
                           public ITfKeyEventSink,
                           public ITfThreadFocusSink,
                           public ITfCompositionSink {
  public:
    CTextService() { TrackObjectCreated(); }

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void** ppv) override {
        if (ppv == nullptr) {
            return E_INVALIDARG;
        }
        *ppv = nullptr;
        if (riid == IID_IUnknown || riid == IID_ITfTextInputProcessor ||
            riid == IID_ITfTextInputProcessorEx) {
            *ppv = static_cast<ITfTextInputProcessorEx*>(this);
        } else if (riid == IID_ITfThreadMgrEventSink) {
            *ppv = static_cast<ITfThreadMgrEventSink*>(this);
        } else if (riid == IID_ITfKeyEventSink) {
            *ppv = static_cast<ITfKeyEventSink*>(this);
        } else if (riid == IID_ITfThreadFocusSink) {
            *ppv = static_cast<ITfThreadFocusSink*>(this);
        } else if (riid == IID_ITfCompositionSink) {
            *ppv = static_cast<ITfCompositionSink*>(this);
        } else {
            // TSF asks a text service for many optional interfaces. Recording the
            // ones this build refuses is the only way to see what it wanted.
            wchar_t text[64] = {};
            StringFromGUID2(riid, text, 64);
            LogLine(L"qi refused %s", text);
            return E_NOINTERFACE;
        }
        AddRef();
        return S_OK;
    }

    STDMETHODIMP_(ULONG) AddRef() override { return static_cast<ULONG>(InterlockedIncrement(&refs_)); }

    STDMETHODIMP_(ULONG) Release() override {
        LONG remaining = InterlockedDecrement(&refs_);
        if (remaining == 0) {
            delete this;
        }
        return static_cast<ULONG>(remaining);
    }

    // ITfTextInputProcessor / ITfTextInputProcessorEx
    STDMETHODIMP Activate(ITfThreadMgr* thread_mgr, TfClientId client_id) override;
    STDMETHODIMP ActivateEx(ITfThreadMgr* thread_mgr, TfClientId client_id, DWORD flags) override;
    STDMETHODIMP Deactivate() override;

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr* /*doc_mgr*/) override { return S_OK; }
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr* /*doc_mgr*/) override { return S_OK; }
    STDMETHODIMP OnSetFocus(ITfDocumentMgr* doc_mgr_focus,
                            ITfDocumentMgr* /*doc_mgr_prev*/) override {
        if (doc_mgr_focus == nullptr) {
            LogLine(L"threadmgr focus lost");
            CloseComposition();
            SetContext(nullptr);
            return S_OK;
        }
        ITfContext* context = nullptr;
        if (FAILED(doc_mgr_focus->GetTop(&context)) || context == nullptr) {
            SetContext(nullptr);
            return S_OK;
        }
        SetContext(context);
        context->Release();
        LogLine(L"threadmgr focus gained context=yes");
        return S_OK;
    }
    STDMETHODIMP OnPushContext(ITfContext* context) override {
        if (context != nullptr) {
            context->AddRef();
            SetContext(context);
            context->Release();
        }
        return S_OK;
    }
    STDMETHODIMP OnPopContext(ITfContext* /*context*/) override { return S_OK; }

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL foreground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext* context, WPARAM wparam, LPARAM /*lparam*/,
                               BOOL* eaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext* /*context*/, WPARAM /*wparam*/, LPARAM /*lparam*/,
                             BOOL* eaten) override {
        if (eaten != nullptr) {
            *eaten = FALSE;
        }
        return S_OK;
    }
    STDMETHODIMP OnKeyDown(ITfContext* context, WPARAM wparam, LPARAM /*lparam*/,
                           BOOL* eaten) override;
    STDMETHODIMP OnKeyUp(ITfContext* /*context*/, WPARAM /*wparam*/, LPARAM /*lparam*/,
                         BOOL* eaten) override {
        if (eaten != nullptr) {
            *eaten = FALSE;
        }
        return S_OK;
    }
    STDMETHODIMP OnPreservedKey(ITfContext* /*context*/, REFGUID /*guid*/, BOOL* eaten) override {
        if (eaten != nullptr) {
            *eaten = FALSE;
        }
        return S_OK;
    }

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie /*ec*/,
                                         ITfComposition* /*composition*/) override;

    // ITfThreadFocusSink. A text service only sees keystrokes while its thread
    // has the input focus, so this is the state worth having in the log.
    STDMETHODIMP OnSetThreadFocus() override {
        LogLine(L"thread focus gained this=%p tid=%lu", static_cast<void*>(this),
                GetCurrentThreadId());
        SelfTestRouting();
        return S_OK;
    }
    STDMETHODIMP OnKillThreadFocus() override {
        LogLine(L"thread focus lost this=%p tid=%lu", static_cast<void*>(this),
                GetCurrentThreadId());
        CloseComposition();
        return S_OK;
    }

    // Applies an engine step to the composition. Called from an edit session.
    void ApplyEdit(TfEditCookie ec, EditKind kind, const std::wstring& text);

  private:
    ~CTextService() { TrackObjectDestroyed(); }

    void SetContext(ITfContext* context);
    void CloseComposition();
    void RunEdit(EditKind kind, const std::wstring& text);
    void ApplyResult(SinhalaResult result, BOOL* eaten);
    void CheckKeyboardOpen(TfClientId client_id);
    void SelfTestRouting();
    bool HasComposition() const { return engine_.has_composition(); }

    LONG refs_ = 1;
    ITfThreadMgr* thread_mgr_ = nullptr;
    ITfSource* thread_mgr_source_ = nullptr;
    TfClientId client_id_ = TF_CLIENTID_NULL;
    ITfKeystrokeMgr* keystroke_mgr_ = nullptr;
    ITfContext* context_ = nullptr;
    ITfComposition* composition_ = nullptr;
    ITfRange* composition_range_ = nullptr;
    DWORD thread_mgr_cookie_ = TF_INVALID_COOKIE;
    DWORD thread_focus_cookie_ = TF_INVALID_COOKIE;
    bool key_sink_advised_ = false;
    Engine engine_{SA_MODE_PHONETIC};
};

STDMETHODIMP CEditSession::QueryInterface(REFIID riid, void** ppv) {
    if (ppv == nullptr) {
        return E_INVALIDARG;
    }
    if (riid == IID_IUnknown || riid == IID_ITfEditSession) {
        *ppv = static_cast<ITfEditSession*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

STDMETHODIMP CEditSession::DoEditSession(TfEditCookie ec) {
    service_->ApplyEdit(ec, kind_, text_);
    return S_OK;
}

// Case to use for a letter key, honouring shift and caps lock.
wchar_t LetterFromKey(WPARAM vk, bool upper) {
    if (vk < 'A' || vk > 'Z') {
        return 0;
    }
    wchar_t lower = static_cast<wchar_t>('a' + (vk - 'A'));
    return upper ? static_cast<wchar_t>(lower - 'a' + 'A') : lower;
}

// Printable characters that end a word. Everything else besides letters is left
// to the application.
wchar_t SeparatorFromKey(WPARAM vk) {
    switch (vk) {
        case VK_SPACE:
            return L' ';
        case VK_OEM_PERIOD:
            return L'.';
        case VK_OEM_COMMA:
            return L',';
        case VK_OEM_1:
            return L';';
        case VK_OEM_2:
            return L'/';
        case VK_OEM_7:
            return L'\'';
        case VK_OEM_4:
            return L'[';
        case VK_OEM_6:
            return L']';
        case VK_OEM_MINUS:
            return L'-';
        default:
            return 0;
    }
}

bool DigitFromKey(WPARAM vk, wchar_t* out) {
    if (vk >= '0' && vk <= '9') {
        *out = static_cast<wchar_t>(vk);
        return true;
    }
    return false;
}

bool IsShiftDown() { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }
bool IsCapsLockOn() { return (GetKeyState(VK_CAPITAL) & 0x0001) != 0; }
bool IsControlDown() { return (GetKeyState(VK_CONTROL) & 0x8000) != 0; }
bool IsAltDown() { return (GetKeyState(VK_MENU) & 0x8000) != 0; }

// Keys that end the composition but stay with the application, so the caret still
// moves and the app still gets its Enter, Tab or Escape.
bool IsPassthroughTerminator(WPARAM vk) {
    switch (vk) {
        case VK_RETURN:
        case VK_TAB:
        case VK_ESCAPE:
        case VK_LEFT:
        case VK_RIGHT:
        case VK_UP:
        case VK_DOWN:
        case VK_HOME:
        case VK_END:
        case VK_PRIOR:
        case VK_NEXT:
        case VK_DELETE:
            return true;
        default:
            return false;
    }
}

STDMETHODIMP CTextService::Activate(ITfThreadMgr* thread_mgr, TfClientId client_id) {
    return ActivateEx(thread_mgr, client_id, 0);
}

// Windows 8 and later prefer ActivateEx, which also reports whether the host is a
// store-style application.
STDMETHODIMP CTextService::ActivateEx(ITfThreadMgr* thread_mgr, TfClientId client_id,
                                    DWORD flags) {
    if (thread_mgr == nullptr) {
        return E_INVALIDARG;
    }
    thread_mgr_ = thread_mgr;
    thread_mgr_->AddRef();
    client_id_ = client_id;

    if (!engine_.valid()) {
        return E_FAIL;
    }

    if (SUCCEEDED(thread_mgr_->QueryInterface(
            IID_ITfKeystrokeMgr, reinterpret_cast<void**>(&keystroke_mgr_))) &&
        keystroke_mgr_ != nullptr) {
        const HRESULT advised = keystroke_mgr_->AdviseKeyEventSink(
            client_id_, static_cast<ITfKeyEventSink*>(this), TRUE);
        key_sink_advised_ = SUCCEEDED(advised);
        LogLine(L"AdviseKeyEventSink hr=0x%08lX", advised);
    }

    // ITfThreadMgr has no AdviseSink of its own; the advice goes through ITfSource.
    if (SUCCEEDED(thread_mgr_->QueryInterface(IID_ITfSource,
                                              reinterpret_cast<void**>(&thread_mgr_source_))) &&
        thread_mgr_source_ != nullptr) {
        thread_mgr_source_->AdviseSink(IID_ITfThreadMgrEventSink,
                                       static_cast<ITfThreadMgrEventSink*>(this),
                                       &thread_mgr_cookie_);
        const HRESULT focused = thread_mgr_source_->AdviseSink(
            IID_ITfThreadFocusSink, static_cast<ITfThreadFocusSink*>(this),
            &thread_focus_cookie_);
        LogLine(L"AdviseSink(thread focus) hr=0x%08lX", static_cast<unsigned long>(focused));
    }

    CheckKeyboardOpen(client_id);

    ITfDocumentMgr* doc_mgr = nullptr;
    if (SUCCEEDED(thread_mgr_->GetFocus(&doc_mgr)) && doc_mgr != nullptr) {
        ITfContext* context = nullptr;
        if (SUCCEEDED(doc_mgr->GetTop(&context)) && context != nullptr) {
            SetContext(context);
            context->Release();
        }
        doc_mgr->Release();
    }
    LogLine(L"activate tid=%u keysink=%d context=%s flags=0x%lx ex=%d this=%p thread=%lu",
            client_id_, key_sink_advised_ ? 1 : 0, context_ != nullptr ? L"yes" : L"null", flags, 1,
            static_cast<void*>(this), GetCurrentThreadId());
    return S_OK;
}

// Logs the keyboard open/close compartment and opens it if the session started
// out closed. A closed compartment means the language is in "keyboard layout"
// mode and the text service is bypassed, which is indistinguishable from an
// unregistered key sink in every other log line.
// Asks TSF's own router whether this service would receive a key, from inside
// the application thread and while that thread has focus. A TRUE result proves
// the sink is reachable and that any remaining gap is in the application's key
// loop; a FALSE result proves TSF does not consider this service the active
// keyboard, whatever GetActiveProfile says.
void CTextService::SelfTestRouting() {
    if (keystroke_mgr_ == nullptr) {
        return;
    }
    BOOL eaten = FALSE;
    const HRESULT tested = keystroke_mgr_->TestKeyDown('A', 0, &eaten);
    LogLine(L"routing self test hr=0x%08lX eaten=%d", static_cast<unsigned long>(tested),
            eaten ? 1 : 0);
}

void CTextService::CheckKeyboardOpen(TfClientId client_id) {
    ITfCompartmentMgr* manager = nullptr;
    if (thread_mgr_ == nullptr ||
        FAILED(thread_mgr_->QueryInterface(IID_ITfCompartmentMgr,
                                           reinterpret_cast<void**>(&manager))) ||
        manager == nullptr) {
        LogLine(L"compartment manager unavailable");
        return;
    }

    // KEYBOARD_DISABLED is the flag that hands input to the plain keyboard
    // layout instead of the text service; KEYBOARD_OPENCLOSE is the input mode
    // the language starts in. Both are reported so the state is never guessed.
    const struct {
        const wchar_t* label;
        const GUID* guid;
        LONG wanted;
    } probes[] = {
        {L"keyboard disabled", &GUID_COMPARTMENT_KEYBOARD_DISABLED, 0},
        {L"keyboard openclose", &GUID_COMPARTMENT_KEYBOARD_OPENCLOSE, 1},
    };

    for (const auto& probe : probes) {
        ITfCompartment* compartment = nullptr;
        const HRESULT opened = manager->GetCompartment(*probe.guid, &compartment);
        if (FAILED(opened) || compartment == nullptr) {
            LogLine(L"%s compartment missing hr=0x%08lX", probe.label,
                    static_cast<unsigned long>(opened));
            continue;
        }

        VARIANT value{};
        VariantInit(&value);
        const HRESULT got = compartment->GetValue(&value);
        const bool is_int = SUCCEEDED(got) && value.vt == VT_I4;
        LogLine(L"%s get hr=0x%08lX vt=%u value=%ld", probe.label,
                static_cast<unsigned long>(got), value.vt, is_int ? value.lVal : -1);

        if (!is_int || value.lVal != probe.wanted) {
            VARIANT wanted{};
            VariantInit(&wanted);
            wanted.vt = VT_I4;
            wanted.lVal = probe.wanted;
            const HRESULT set = compartment->SetValue(client_id, &wanted);
            LogLine(L"%s set to %ld hr=0x%08lX", probe.label, probe.wanted,
                    static_cast<unsigned long>(set));
        }
        VariantClear(&value);
        compartment->Release();
    }

    manager->Release();
}

STDMETHODIMP CTextService::Deactivate() {
    CloseComposition();

    if (thread_mgr_source_ != nullptr) {
        if (thread_focus_cookie_ != TF_INVALID_COOKIE) {
            thread_mgr_source_->UnadviseSink(thread_focus_cookie_);
            thread_focus_cookie_ = TF_INVALID_COOKIE;
        }
        if (thread_mgr_cookie_ != TF_INVALID_COOKIE) {
            thread_mgr_source_->UnadviseSink(thread_mgr_cookie_);
            thread_mgr_cookie_ = TF_INVALID_COOKIE;
        }
        thread_mgr_source_->Release();
        thread_mgr_source_ = nullptr;
    }
    if (keystroke_mgr_ != nullptr) {
        if (key_sink_advised_) {
            keystroke_mgr_->UnadviseKeyEventSink(client_id_);
            key_sink_advised_ = false;
        }
        keystroke_mgr_->Release();
        keystroke_mgr_ = nullptr;
    }
    SetContext(nullptr);
    if (thread_mgr_ != nullptr) {
        thread_mgr_->Release();
        thread_mgr_ = nullptr;
    }
    engine_.reset();
    client_id_ = TF_CLIENTID_NULL;
    return S_OK;
}

void CTextService::SetContext(ITfContext* context) {
    if (context_ == context) {
        return;
    }
    if (context_ != nullptr) {
        context_->Release();
        context_ = nullptr;
    }
    if (context != nullptr) {
        context->AddRef();
        context_ = context;
    }
}

// Commits anything still open, so text never evaporates when focus moves.
void CTextService::CloseComposition() {
    if (!HasComposition()) {
        return;
    }
    SinhalaResult result = engine_.flush();
    BOOL ignored = FALSE;
    ApplyResult(result, &ignored);
}

void CTextService::RunEdit(EditKind kind, const std::wstring& text) {
    if (context_ == nullptr) {
        return;
    }
    auto* session = new (std::nothrow) CEditSession(this, kind, text);
    if (session == nullptr) {
        return;
    }
    HRESULT edit_result = S_OK;
    const HRESULT requested = context_->RequestEditSession(
        client_id_, session, TF_ES_ASYNCDONTCARE | TF_ES_READWRITE, &edit_result);
    if (FAILED(requested)) {
        LogLine(L"RequestEditSession hr=0x%08lX kind=%s",
                static_cast<unsigned long>(requested),
                kind == EditKind::Update ? L"update" : L"commit");
    }
    session->Release();
}

void CTextService::ApplyResult(SinhalaResult result, BOOL* eaten) {
    *eaten = TRUE;
    switch (result.kind) {
        case SA_COMPOSE: {
            std::wstring text(reinterpret_cast<const wchar_t*>(result.utf16), result.len);
            RunEdit(EditKind::Update, text);
            break;
        }
        case SA_COMMIT: {
            std::wstring text(reinterpret_cast<const wchar_t*>(result.utf16), result.len);
            RunEdit(EditKind::Commit, text);
            break;
        }
        case SA_CONSUME:
            break;
        case SA_PASSTHROUGH:
        case SA_ERROR:
        default:
            *eaten = FALSE;
            break;
    }
}

void CTextService::ApplyEdit(TfEditCookie ec, EditKind kind, const std::wstring& text) {
    if (context_ == nullptr) {
        LogLine(L"apply skipped: no context");
        return;
    }

    // Reuse the open composition's range; otherwise take the current selection.
    ITfRange* range = composition_range_;
    if (range != nullptr) {
        range->AddRef();
    } else {
        TF_SELECTION selection{};
        ULONG fetched = 0;
        if (FAILED(context_->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched)) ||
            fetched == 0 || selection.range == nullptr) {
            LogLine(L"apply: no selection (hr=0x%08lX fetched=%lu)",
                    context_->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &selection, &fetched),
                    fetched);
            return;
        }
        range = selection.range;
    }

    LogLine(L"apply kind=%s len=%zu", kind == EditKind::Update ? L"update" : L"commit",
            text.size());

    if (composition_ == nullptr && (kind == EditKind::Update || !text.empty())) {
        // Composition management lives on ITfContextComposition, not on ITfContext.
        ITfContextComposition* owner = nullptr;
        if (SUCCEEDED(context_->QueryInterface(IID_ITfContextComposition,
                                               reinterpret_cast<void**>(&owner))) &&
            owner != nullptr) {
            const HRESULT started = owner->StartComposition(
                ec, range, static_cast<ITfCompositionSink*>(this), &composition_);
            if (FAILED(started)) {
                LogLine(L"StartComposition failed hr=0x%08lX", started);
                composition_ = nullptr;
            }
            owner->Release();
        }
        if (composition_ != nullptr) {
            composition_range_ = range;
            composition_range_->AddRef();
        }
    }

    // An open composition always rewrites its text, even when the new text is
    // empty, so backspacing to nothing clears what is on screen.
    if (composition_ != nullptr || !text.empty()) {
        const HRESULT set = range->SetText(ec, 0, text.c_str(), static_cast<LONG>(text.size()));
        if (FAILED(set)) {
            LogLine(L"SetText failed hr=0x%08lX", set);
        }
        if (composition_ != nullptr) {
            // Keep the composition covering exactly the text just written.
            composition_->ShiftStart(ec, range);
            composition_->ShiftEnd(ec, range);
        } else {
            range->Collapse(ec, TF_ANCHOR_END);
        }
    }

    if (composition_ != nullptr && kind == EditKind::Commit) {
        composition_->EndComposition(ec);
        composition_->Release();
        composition_ = nullptr;
        if (composition_range_ != nullptr) {
            composition_range_->Release();
            composition_range_ = nullptr;
        }
    }
    range->Release();
}

// Logs the profile TSF considers the current keyboard for this thread. When this
// is not ours, keystrokes go to a plain keyboard layout and none of the key sink
// methods are called, which is indistinguishable from a broken sink in the log.
void LogActiveProfile(const wchar_t* where) {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfiles,
                                  reinterpret_cast<void**>(&profiles));
    if (FAILED(hr) || profiles == nullptr) {
        LogLine(L"%s active profile query failed hr=0x%08lX", where, static_cast<unsigned long>(hr));
        return;
    }
    ITfInputProcessorProfileMgr* manager = nullptr;
    hr = profiles->QueryInterface(IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void**>(&manager));
    if (FAILED(hr) || manager == nullptr) {
        LogLine(L"%s profile manager unavailable hr=0x%08lX", where,
                static_cast<unsigned long>(hr));
        profiles->Release();
        return;
    }
    TF_INPUTPROCESSORPROFILE active{};
    hr = manager->GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD, &active);
    if (SUCCEEDED(hr)) {
        wchar_t clsid_text[64] = {};
        wchar_t profile_text[64] = {};
        StringFromGUID2(active.clsid, clsid_text, 64);
        StringFromGUID2(active.guidProfile, profile_text, 64);
        LogLine(L"%s active keyboard clsid=%s profile=%s type=%lu langid=0x%04x", where,
                clsid_text, profile_text, active.dwProfileType, active.langid);
    } else {
        LogLine(L"%s GetActiveProfile hr=0x%08lX", where, static_cast<unsigned long>(hr));
    }
    manager->Release();
    profiles->Release();
}

STDMETHODIMP CTextService::OnSetFocus(BOOL foreground) {
    LogLine(L"keysink setfocus foreground=%d", foreground ? 1 : 0);
    LogActiveProfile(L"keysink setfocus");
    // Losing the foreground mid-composition commits, so switching applications
    // does not drop the word being typed.
    if (!foreground) {
        CloseComposition();
    }
    return S_OK;
}

STDMETHODIMP CTextService::OnTestKeyDown(ITfContext* context, WPARAM wparam,
                                         LPARAM /*lparam*/, BOOL* eaten) {
    if (eaten == nullptr) {
        return S_OK;
    }
    *eaten = FALSE;
    if (context != nullptr) {
        SetContext(context);
    }
    if (context_ == nullptr || IsControlDown() || IsAltDown()) {
        LogLine(L"test vk=0x%02X declined (context=%s ctrl=%d alt=%d)", wparam,
                context_ != nullptr ? L"yes" : L"null", IsControlDown() ? 1 : 0,
                IsAltDown() ? 1 : 0);
        return S_OK;
    }
    // Only report the keys the engine would actually take, so space and letters
    // keep working normally when nothing is composed.
    if (wparam >= 'A' && wparam <= 'Z') {
        *eaten = TRUE;
        LogLine(L"test letter vk=0x%02X eaten", wparam);
        return S_OK;
    }    if (wparam == VK_BACK) {
        *eaten = HasComposition() ? TRUE : FALSE;
        return S_OK;
    }
    wchar_t digit = 0;
    if (DigitFromKey(wparam, &digit) || SeparatorFromKey(wparam) != 0) {
        *eaten = HasComposition() ? TRUE : FALSE;
    }
    LogLine(L"test vk=0x%02X context=yes eaten=%d", wparam, *eaten ? 1 : 0);
    return S_OK;
}

STDMETHODIMP CTextService::OnKeyDown(ITfContext* context, WPARAM wparam, LPARAM /*lparam*/,
                                     BOOL* eaten) {
    if (eaten == nullptr) {
        return S_OK;
    }
    *eaten = FALSE;
    if (context != nullptr) {
        SetContext(context);
    }
    if (context_ == nullptr || IsControlDown() || IsAltDown()) {
        LogLine(L"keydown vk=0x%02X ignored (context=%s ctrl=%d alt=%d)", wparam,
                context_ != nullptr ? L"yes" : L"null", IsControlDown() ? 1 : 0,
                IsAltDown() ? 1 : 0);
        return S_OK;
    }

    if (wparam == VK_BACK) {
        SinhalaResult result = engine_.backspace();
        LogLine(L"keydown backspace kind=%u composition=%d", result.kind,
                HasComposition() ? 1 : 0);
        ApplyResult(result, eaten);
        return S_OK;
    }

    if (IsPassthroughTerminator(wparam)) {
        // Commit first, then hand the key back so caret movement and newlines
        // still belong to the application.
        CloseComposition();
        return S_OK;
    }

    // Letters, digits, space and punctuation all go through the engine: it
    // extends the composition for letters and commits for everything else, which
    // keeps the separator rule in one place.
    wchar_t key_char = LetterFromKey(wparam, IsShiftDown() != IsCapsLockOn());
    if (key_char == 0) {
        key_char = SeparatorFromKey(wparam);
    }
    if (key_char == 0) {
        wchar_t digit = 0;
        if (DigitFromKey(wparam, &digit)) {
            key_char = digit;
        }
    }
    if (key_char == 0) {
        return S_OK;
    }

    SinhalaResult result = engine_.feed(static_cast<std::uint32_t>(key_char));
    LogLine(L"keydown vk=0x%02X char=U+%04X kind=%u composition=%d", wparam, key_char,
            result.kind, HasComposition() ? 1 : 0);
    ApplyResult(result, eaten);
    return S_OK;
}

STDMETHODIMP CTextService::OnCompositionTerminated(TfEditCookie /*ec*/,
                                                   ITfComposition* /*composition*/) {
    // The application destroyed our composition. Drop the references without
    // calling EndComposition again, and clear pending keystrokes so the next key
    // does not edit a dead range.
    if (composition_range_ != nullptr) {
        composition_range_->Release();
        composition_range_ = nullptr;
    }
    if (composition_ != nullptr) {
        composition_->Release();
        composition_ = nullptr;
    }
    engine_.reset();
    return S_OK;
}

}  // namespace

IUnknown* CreateTextService() {
    auto* service = new (std::nothrow) CTextService();
    if (service == nullptr) {
        return nullptr;
    }
    IUnknown* unknown = nullptr;
    if (FAILED(service->QueryInterface(IID_IUnknown, reinterpret_cast<void**>(&unknown)))) {
        service->Release();
        return nullptr;
    }
    service->Release();
    return unknown;
}

}  // namespace liyanasekara
