// Identities and entry points shared by the text service and the DLL exports.
#pragma once

#include <windows.h>
#include <msctf.h>

#include <string>

namespace liyanasekara {

// {A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33}
extern const CLSID CLSID_TextService;
// {6E1B9A40-2C77-4B0E-8F51-9A3C5D2E7B10}
extern const GUID GUID_ProfileUnicode;
// {6E1B9A40-2C77-4B0E-8F51-9A3C5D2E7B11}
extern const GUID GUID_ProfileFmAbhaya;

// Sinhala (Sri Lanka).
constexpr LANGID kLangIdSinhala = 0x045B;

// The one profile carries the plain product name while it is the only mode;
// the mode tags come back when the legacy mode ships as a second profile.
constexpr wchar_t kProfileDescUnicode[] = L"LiyanaSekara";
constexpr wchar_t kProfileDescFmAbhaya[] = L"LiyanaSekara (FM Abhaya)";

IUnknown* CreateTextService();

// Live object count, so DllCanUnloadNow does not unload a DLL that still hosts a
// text service.
void TrackObjectCreated();
void TrackObjectDestroyed();

// Registers or removes the COM server, the TIP profiles and the keyboard
// category. Needs administrator: TIP identity lives under HKLM.
HRESULT RegisterServer(bool install);

}  // namespace liyanasekara
