# Windows keyboard cleanup — status report

_Work performed on the local Windows computer on December 5, 2026._

---

## 📋 Summary

- **Outcome:** The approved system-wide cleanup is installed locally. Registry, user language-list, profile, and E2E checks pass; the actual Win+Space popup was not visually inspected after the latest install.
- **Local install:** LiyanaSekara `0.5.4-dev` is installed with the current-user cleanup and the opt-in system-wide removal selected. No release or GitHub push was made.
- **Verified local state:** The user's Sinhala language-list entry is the branded LiyanaSekara TSF profile and preload contains only English (`00000409`). The Windows Sinhala (`0000045b`), Sinhala - Wij 9 (`0001045b`), and Helakuru (`a000045b`) machine registrations are absent; all three original registry exports remain under `%ProgramData%\LiyanaSekara\KeyboardLayouts` for uninstall restoration. English US (`00000409`) remains registered.
- **Verification gap:** E2E proves the registry state and profile registration, not the rendered Win+Space menu. The screenshot's remaining generic Sinhala entry corresponded to the Helakuru registration; the popup itself was not rechecked after removal.

## ✅ Work performed

| Area | Work completed |
| --- | --- |
| Branding | Restored the branded TSF profile identity and icon, staged the TSF DLL and icon in a versioned folder, and included them in the installer. |
| Installer choice | Added a default-selected `clean_sinhala` task and a keep-existing choice for installs and updates. The app updater now launches the interactive installer. |
| Per-user cleanup | Updated [enable-input.ps1](../platform/windows/tsf/enable-input.ps1) to update the Sinhala input-method list, remove known stale per-user `Preload` and `Substitutes` entries, remove the targeted raw CTF record, save the cleanup preference, back up affected registry areas, and restore the stock Sinhala layout on uninstall. |
| Profile diagnostic | Updated [registrar.cpp](../platform/windows/registrar/registrar.cpp) and packaged a profile-enumeration helper. An attempted TSF call to disable raw keyboard-layout profiles returned `0x80070057` (`E_INVALIDARG`), so that failing call was removed rather than silently treating it as successful. |
| System-wide option | Added a separate, unchecked installer task to back up and remove Windows Sinhala (`0000045b`), Sinhala - Wij 9 (`0001045b`), and Helakuru (`a000045b`) for all users. Setup restores the exports on uninstall or if the option is not selected on a later update. English US is excluded; Helakuru's keyboard registration is removed, not its app files. |
| Installer and CI | Updated [liyanasekara.iss](../platform/windows/installer/liyanasekara.iss), the CI/release workflows, and [verify-install.ps1](../tests/e2e/verify-install.ps1) to test both per-user choices plus removal and exact registry restoration of all three system-wide layouts. E2E now exits before changing the language list unless run elevated. Setup also removes retired product-owned private layout registrations. |
| Same-version reinstall | The installer reuses an existing versioned TSF DLL instead of forcing an overwrite while Windows may still have it loaded. The first elevated attempt exposed this file-lock failure; the corrected installer compiled and passed E2E. |
| Documentation | Updated [README.md](../README.md) and [CHANGELOG.md](../CHANGELOG.md) with branding, per-user cleanup, and the reversible system-wide option. |

## 🔎 Verification and current state

| Check | Result |
| --- | --- |
| PowerShell syntax checks | Passed |
| Inno Setup compile | Passed for the updated local `0.5.4-dev` installer |
| E2E clean-option install with system-wide removal | Passed; all three machine registrations were absent during install |
| E2E uninstall restoration | Passed; all three registrations' full registry snapshots matched the originals |
| E2E keep-existing option | Passed after correcting the test to use Inno's `/TASKS` syntax |
| Final local install | Setup completed; app, hook, `ctfmon`, and branded TSF profile are present |
| User Sinhala list / preload | Branded TSF profile only; preload contains English only (`00000409`) |
| System-wide layout registrations | `0000045b`, `0001045b`, and `a000045b` absent; English US (`00000409`) remains |
| System-wide backups | All three original exports remain in `%ProgramData%\LiyanaSekara\KeyboardLayouts` while the removal option is active |
| Typing E2E | Not run in this pass; the test executable was unavailable |
| Win+Space visual result | Not directly inspected after the final install; the supplied screenshot documents the earlier, unclean state |

## ⚠️ What remains unresolved

The registry checks do not prove the exact rendered Win+Space menu. The screenshot's generic Sinhala entry was mapped to Helakuru by its registration (`Layout File=Helakuru.dll`), and its machine registration is now removed, but the popup was not visually inspected afterward.

English US is intentionally preserved. Helakuru's keyboard registration is removed, but its DLL or installed application was not uninstalled. The system-wide option has a reversible backup and uninstall restoration path.

The attached `enable-input.ps1` snapshot is an older variant: it still invokes `clean-layouts`. The current source, staged script, and installed script match each other and no longer contain that call.

## 🚫 Not done

- Nothing was committed, pushed, or released.
- No reboot was performed or requested.
- The Win+Space popup was not directly inspected after the final install; only registry, profile, and E2E state were verified.

---

## Later the same day — corrected in 0.6.0

The system-wide removal above was too wide. `0000045b` is Windows' own Sinhala layout and the Sinhala
language needs it as the base its branded profile rides on; with it gone, Win+Space left the foreground
thread in the language it came from, so the hook never enabled and only English typed, and the language
left the switcher altogether.

What changed, and what was measured:

- The layout was restored from `%ProgramData%\LiyanaSekara\KeyboardLayouts\0000045b.reg`, and the
  installer now restores it instead of removing it (`RemoveMachineKeyboardLayouts`). Only `0001045b`
  and `a000045b` are taken out, each with its own backup.
- The user's Sinhala list was rewritten by a stale `build/enable-input.ps1` from December 2, which
  pointed the language at the removed stock layout. The current script restored the branded profile,
  and `build.sh` now stages the current script beside the hook so a local build cannot repeat it.
- End-to-end typing was re-verified with `platform/windows/hook/test/typing_e2e.cpp`:
  `active layout: 0x045B045B (langid 0x045B)`, seven phrases `[ok]`, exit 0. That harness loads
  `0000045B` explicitly, which is why it failed with the layout removed.
