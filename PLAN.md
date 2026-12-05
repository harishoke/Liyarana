# LiyanaSekara — Sinhala Keyboard for Windows

Plan for a Windows 10/11 Sinhala input method: a real TSF text service that appears under
**Settings → Time & language → Language & region → Sinhala → Keyboards**, with three input modes
and a legacy↔Unicode transcoder.

Status: shipped. The plan below is the original design record; sections added after 2026-11-29 record
where the implementation departed from it. LiyanaSekara 0.6.0 is the current release, and the input
path that works is the keyboard hook in `platform/windows/hook`, not the TSF text service that section
1 chose — see "Working input path: the keyboard hook" at the end.

---

## 1. Decisions already locked

| Decision | Choice | Why |
|---|---|---|
| Integration point | **TSF text service (TIP)** — `ITfTextInputProcessorEx` COM in-proc DLL | Only path that appears in the Windows 10 language settings list and works in every TSF-aware app |
| Engine language | **Rust**, pure, no OS dependency | Testable on any machine, no per-app rebuilds, shared by the CLI test harness |
| Windows layer | **C++20 shim DLL** linking the Rust `staticlib` | A Rust `cdylib` cannot implement the COM interfaces TSF requires; the shim is ~1.5k lines of glue |
| Modes | All three + a document transcoder | User-selected |
| Distribution | **MSI** (WiX/Burn) + optional portable CLI | `ITfInputProcessorProfileMgr::RegisterProfile` fails inside MSIX packaging; Store is out of scope for v1 |
| Input hooks | **None** — no `WH_KEYBOARD_LL`, no `SendInput` injection | Hooks do not run in elevated apps, get flagged by AV, and break in UWP. TSF loads in-process in the target app, so it works in Word and in elevated consoles alike |

Deliberately rejected, for the record: a keyboard layout DLL (`kbd*.dll`) cannot hold composition
state or do multi-key transliteration; a global-hook+inject tool is what most "Sinhala typers" ship,
and it is the reason they fail in admin apps and get quarantined.

The last row was reversed in practice and the reasons are on the record: TSF activation on the
development machine never handed the text service a key event, so the input path moved to
`WH_KEYBOARD_LL` plus `SendInput`. The cost — elevated targets, antivirus posture — is stated in the
README. The TSF profile survives only as the branded switcher entry.

---

## 2. What "three modes" means concretely

| Mode | User types | User gets | Engine path |
|---|---|---|---|
| **A. Phonetic Unicode** | `ayubowan` | අයුබෝවන් (Unicode) | `phonetic::feed` |
| **B. Legacy keymap → Unicode** | keys at FM Abhaya positions, as if typing into a legacy word processor | Unicode Sinhala, in logical order | `legacy::decode_incremental` |
| **C. Unicode → legacy output** | phonetic Latin | FM Abhaya code points, for a doc still set in the legacy font | `phonetic::feed` → `legacy::encode` |
| **D. Transcode (document)** | selects legacy text, hits hotkey | same text in Unicode, in place | `legacy::decode_batch` |

Mode B is the hard one and it is not the same problem as D. While the user is mid-word you hold a
growing string in *visual* order; converting it eagerly will produce garbage the moment a pre-base
kombuwa arrives (ෙ is typed before its consonant). So B converts a **prefix-tolerant** form and
re-runs the whole reorder on every keystroke; D can normalise aggressively because it sees the whole
run.

---

## 3. Repository layout

```
liyanasekara_space/
  core/                          Rust workspace, zero Windows deps
    crates/
      sinhala-tables/            font profiles + phonetic scheme, data-driven
      sinhala-phonetic/          Singlish → Unicode, streaming, grapheme-aware
      sinhala-legacy/            legacy ↔ Unicode (visual ↔ logical reordering)
      sinhala-engine/            mode router + C ABI surface (staticlib + cdylib)
      sinhala-cli/               headless harness: `echo 'ayubowan' | sinhala-cli -m A`
  platform/windows/
    tsf/                         C++20 COM text service, links sinhala-engine
    settings/                    tray app + settings window (Rust, egui or Tauri)
    installer/                   WiX MSI, per-user and per-machine
  tests/corpora/                 legacy documents, phonetic pairs, round-trip fixtures
  docs/                          this plan + protocol notes
```

The `sinhala-cli` crate matters more than it looks: every mapping bug becomes a failing unit test
instead of a manual Notepad check, and it lets the tables be validated on Linux CI.

---

## 4. Engine contract

The Rust core owns no UI and no Windows types. It takes keystrokes, returns an **edit script** the
shim applies to the composition range:

```rust
pub enum Step {
    Consume,                       // key swallowed, nothing to show yet
    Compose(String),               // replace whole composition buffer with this UTF-16 text
    Commit(String),                // end composition, emit final text
    PassThrough,                   // not ours (Ctrl+Z, arrows, AltGr, dead keys)
}

pub trait Engine {
    fn feed(&mut self, key: Key, mods: Mods) -> Step;
    fn backspace(&mut self) -> Step;   // must delete a whole grapheme cluster, not one u16
    fn flush(&mut self) -> Step;       // focus loss, composition terminated by the app
    fn set_mode(&mut self, mode: Mode, profile: FontProfile);
}
```

C ABI: `sinhala_engine_new`, `sinhala_engine_free`, `sinhala_engine_feed`, `sinhala_engine_backspace`,
`sinhala_engine_flush`, `sinhala_transcode_batch`, plus a `sinhala_engine_last_error` out-param.
Build with `panic = "abort"` and `catch_unwind` at the FFI boundary — a panic must never unwind
through Word's message loop.

---

## 5. Windows integration checklist

Derived from Microsoft's `Windows-classic-samples/Samples/IME/cpp/SampleIME`, with mozc
(`tsf_registrar.cc`) and rime/weasel as references for registration.

**COM objects**
- `CClassFactory` → `CTextService`.
- `CTextService` implements `ITfTextInputProcessorEx`, `ITfThreadMgrEventSink`, `ITfKeyEventSink`,
  `ITfCompositionSink`, `ITfDisplayAttributeProvider`. Add `ITfFnGetPreferredTouchKeyboardLayout`
  only if the touch keyboard needs to be suppressed.
- `Activate`: store `ITfThreadMgr`, create the key event sink, `AdviseKeyEventSink(tid, sink, TRUE)`,
  advise thread-manager sink for focus events.

**Registration** (this is the part that makes it show up in language settings)
- `InprocServer32` for the CLSID → DLL path.
- `HKLM\SOFTWARE\Microsoft\CTF\TIP\{CLSID}\LanguageProfile\0x0000045B\{ProfileGUID}` — si-LK is
  LANGID `0x045B`. Values: `Enable=1`, `Description`, `IconFile`, `IconIndex`.
- One profile GUID **per mode**, so the four modes read as four entries under
  Sinhala → Keyboards and switch with `Win+Space`. This is the single biggest UX decision: users
  should not have to open a tray app to change mode.
- Register through `ITfInputProcessorProfileMgr::RegisterProfile` (preferred, keeps CTF state
  consistent) and fall back to direct registry writes for the per-user path.
- Build **both x64 and x86** DLLs. A 64-bit text service cannot serve 32-bit apps, and half of Sri
  Lankan office software is still 32-bit. Register both `InprocServer32` and `Wow6432Node`.
- `Enable` also lives under `HKCU\SOFTWARE\Microsoft\CTF\TIP\...` — uninstall must clear both.

**Composition**
- All writes through `ITfContext::RequestEditSession(TF_ES_SYNC | TF_ES_READWRITE, ...)`.
- `ITfComposition::SetText` / `ShiftStart` / `ShiftEnd` / `MoveEnd` for the in-progress buffer;
  `EndComposition` plus a final `SetText` for a commit.
- `OnCompositionTerminated` is called when the *app* destroys our composition — reset engine state
  there or the next keystroke edits a dead range.
- Focus change → flush. Mouse click mid-composition → flush.
- Display attribute: dotted underline via `ITfDisplayAttributeProvider`, so phonetic composition
  reads differently from committed text.

**Known app quirks to test, not to assume**
Word autocorrect, Excel's own input path, Chromium (Edge/Chrome/VS Code/Electron), legacy MFC and
Delphi apps that only speak IMM32 (they get the TSF→IMM32 bridge, which is partial — if a class of
apps fails, an IMM32 shim exporting `ImeInquire`/`ImeProcessKey` is a separate, later workstream),
RDP sessions, and multi-monitor DPI changes for the candidate/tray window.

---

## 6. Legacy transcoder — the accuracy problem

Legacy Sinhala text is stored in **visual order** at ASCII code positions, one byte per glyph. The
Unicode form is **logical order**. Conversion is therefore not a table lookup:

1. **Pre-base reordering** — kombuwa (ෙ) is typed/stored before its consonant, must move after it.
2. **Kombu deka** — two kombuwa glyphs collapse into one consonant + ෙ + ෙ.
3. **Repaya** (ර්‍) — stored one place, must move in front of its syllable, and needs a ZWJ (U+200D).
4. **Conjuncts** — rakaransaya (්‍ර), yansaya (්‍ය), bandi akuru (ඟ ඦ ඬ ඳ ඹ) are single legacy glyphs
   that expand to multi-code-point sequences.
5. **Pre-composed syllables** — an FM table has roughly 198 entries, many being ready-made
   syllables, so one byte can be several code points and several bytes one code point.
6. **Ambiguity** — the same glyph position means different things depending on neighbours; some
   sequences have no faithful Unicode equivalent and need an explicit fallback policy.

Approach: tables as JSON per font family (`FMAbhaya`, `FMAbabld`, `DL-Manel`, `Kaputa`, `Bhashitha`,
`Wijesekara`), embedded with `include_str!`, plus a reorder pass that runs after tokenisation. Table
provenance matters — derive and cross-check against:
- glyph dumps of each font with a font tool (ordered glyph list + cmap), to get positions objectively;
- published open tables (`sinhala-legacy-fonts`, `sinhalanorm`, the Dart `sinhala_unicode_converter`)
  **after a licence audit** — do not vendor a table whose licence forbids it;
- the UCSC/LTRL legacy-font research as the authority for ordering rules.

Acceptance for this module is a **round-trip corpus**: real legacy documents plus their known-good
Unicode renderings. Target ≥ 99.5 % exact-token match on the FM Abhaya corpus before shipping, and
treat DL-Manel/Damindu-class fonts as experimental until they clear the same bar.

---

## 7. Phonetic scheme

Rule-based, longest-match, table-driven so a scheme can be swapped without code changes:
`ka→ක`, bare `k→ක්` (implicit al-lakuna), `aa→ා`, `ae→ඇ`, `A→ඇ`, `Ru→ඍ`, `x→ං`, `X→ඞ`,
`kra→ක්‍ර` (with U+200D), and `k+Space` for a literal consonant. Two open points:

- Which scheme to ship as default: Helakuru-compatible, or `sinhala_typer`/Akshara style. They
  differ on `tha`/`Ta`, `zha`, and `kaX`. Ship one default plus importable scheme files.
- `backspace` and cursor movement must operate on grapheme clusters, and editing mid-composition
  means re-running the whole buffer, not appending — the engine is a function of the buffer, not a
  keystroke log.

---

## 8. Milestones

| Phase | Scope | Exit criteria |
|---|---|---|
| **P0 — Spine** (1–2 wk) | Repo layout, CI, Cargo workspace, SampleIME-derived skeleton, registration script | Typing `a` in Notepad on Win10 22H2 and Win11 outputs අ, and the service is listed under Sinhala → Keyboards |
| **P1 — Phonetic core + inline composition** (3–4 wk) | `sinhala-phonetic`, grapheme backspace, composition lifecycle, display attribute, flush-on-focus-loss | Mode A usable all day in Word, Chrome, VS Code; no stuck compositions in a 30-min soak |
| **P2 — Legacy tables + modes B/C/D** (4–5 wk) | `sinhala-legacy`, reorder pass, per-font profiles, transcode hotkey | Round-trip corpus ≥ 99.5 % on FM Abhaya; B/C/D reachable as separate keyboard entries |
| **P3 — Settings + tray** (2 wk) | Mode switch, font profile, hotkey map, per-app overrides, first-run | Settings change affects the running service without a reboot |
| **P4 — Installer** (2 wk) | WiX MSI, per-user/per-machine, x64+x86, upgrade path, clean uninstall, code signing | Install → appears in language settings → uninstall leaves no CTF entries behind |
| **P5 — Hardening** (2–3 wk) | App compatibility matrix, latency (<5 ms per keystroke), a11y, suggestions/variants panel (optional), docs | Compatibility matrix green on the 12 target apps; no AV false positives on VirusTotal |

Roughly 4–6 months solo. P2's table fidelity is the schedule risk, not the Windows code.

---

## 9. Risks

| Risk | Mitigation |
|---|---|
| C++/Rust ABI mismatch or build complexity on Windows | C ABI only, `staticlib`, one build script; no `bindgen` in the TSF project |
| Legacy table fidelity | Corpus-driven development, per-font profiles, fallback policy, never claim a font family is supported without corpus evidence |
| 32-bit apps breaking | x86 build from day one, not retrofitted |
| Antivirus / SmartScreen | No hooks, no injection, signed MSI; submit to Microsoft for reputation early |
| TSF in app X misbehaving | Negotiated with a documented support matrix rather than assumed |
| Table licence contamination | Audit before vendoring; prefer deriving from font glyph dumps |

---

## 10. Open questions before P1

1. Default phonetic scheme — Helakuru-compatible, or one of the open ones?
2. Font families for v1: FM Abhaya only, or FM + DL-Manel + Kaputa from the start?
3. Should mode C (Unicode → legacy) offer a per-app auto-switch, e.g. force legacy inside Word when
   the document font is FM Abhaya?
4. Target: Windows 10 1809+ only, or 1607+? Affects which TSF interfaces are usable.

---

## P0 status — 2026-11-29

### Verified working

- Engine: 30 Rust tests green (`cargo test --workspace`), plus a linked C harness
  (`platform/windows/tsf/test/abi_smoke.cpp`) proving the C ABI.
- Shims build for both architectures with MSVC against the SDK headers in
  `.toolchain/sdk` (fetched from NuGet: 51 MB x64 libs, 47 MB x86 libs, ~30 MB of
  headers read out of the combined package by HTTP range requests — disable this
  shortcut only if the packages change).
- Exports are undecorated (`DllMain`, `DllGetClassObject`, `DllCanUnloadNow`,
  `DllRegisterServer`, `DllUnregisterServer`); no VCRUNTIME dependency, so the
  `/MT` + Rust `crt-static` match holds.
- COM object instantiates and answers `ITfTextInputProcessor`,
  `ITfKeyEventSink`, `ITfCompositionSink` (`test/tip_smoke.cpp`).
- Registration: `registrar.exe verify` passes; the CLSID and both profiles exist in
  the 64-bit and `Wow6432Node` views; `registrar.exe profiles` lists
  `LiyanaSekara (Unicode)` and `LiyanaSekara (FM Abhaya)` under `si-LK`.

### Open defect: keystrokes never reach the text service

Evidence, from `%LOCALAPPDATA%\LiyanaSekara\tip-<pid>.log`:

```
keysink setfocus foreground=1
AdviseKeyEventSink hr=0x00000000
activate tid=56 keysink=1 context=yes
```

TSF calls `Activate`, accepts the key-sink advise, and reports the service as
foreground — but **no log has ever recorded `test vk=` or `keydown`**, in Notepad,
VS Code, explorer or the harness. `ITfKeystrokeMgr::TestKeyDown` from a host we
control also reports not-ours, so the gap is between advising the sink and TSF
consulting it.

Fixed along the way, both real:

1. `context_` was taken only from the focus event, so it stayed null when the
   service activated into an app that already had focus. Key events now supply it.
2. The profiles were registered system-wide but were **not in the user's
   input-method list**, so Windows never selected them and ctfmon demoted the
   service three seconds after loading it. Added with
   `Set-WinUserLanguageList`, in the `langid:{CLSID}{ProfileGUID}` form.

### Next hypothesis

Only two TFCAT categories were registered. The previous LiyanaSekara build registered
eight (its own `registrar.log`: `TIP_KEYBOARD`, `UIELEMENTENABLED`,
`IMMERSIVESUPPORT`, `SYSTRAYSUPPORT`, `INPUTMODECOMPARTMENT`, `COMLESS`, `WOW16`,
`SECUREMODE`). `GUID_TFCAT_TIPCAP_COMLESS` and `INPUTMODECOMPARTMENT` are how
Windows decides a TIP participates as a full input method. `tip_x64_v3.dll`
registers all eight and also implements `ITfTextInputProcessorEx::ActivateEx`.

### Deploying after a reboot

The registered path is `platform/windows/tsf/build/tip_x64.dll`, and TSF keeps it
mapped in every running application, so it can only be replaced when nothing holds
it. That is why a rebuild after activation fails with `LNK1104`.

```
platform/windows/tsf/build.sh x64          # rebuild the registered DLL
platform/windows/tsf/register.cmd          # elevated: re-register the categories
cd platform/windows/registrar
build/registrar.exe verify
build/registrar.exe profiles
build/registrar.exe activate               # session input -> LiyanaSekara (Unicode)
```

Then type in a fresh Notepad and read
`%LOCALAPPDATA%\LiyanaSekara\tip-<pid>.log` for the new process.

To undo the language-list change, remove the
`045B:{A7C3F1D2-...}{6E1B9A40-...}` tip from the `si` list with
`Set-WinUserLanguageList`.

## Key routing: second debug session — 2026-11-29

A full session went into why the service is activated but never receives keys.
State established by measurement, not inference:

- `registrar profiles` and the service's own log agree that TSF makes us the
  active keyboard: `GetActiveProfile(GUID_TFCAT_TIP_KEYBOARD)` from inside the
  host process returns our CLSID with `type=1 langid=0x045b`.
- The service receives `OnSetFocus(TRUE)` inside `AdviseKeyEventSink`, which
  proves the sink is registered, and `ITfThreadMgrEventSink::OnSetFocus` fires
  with a valid context.
- `OnTestKeyDown`, `OnKeyDown` and `OnTestKeyUp` are never called: not in
  Notepad, not in Chrome, not in WordPad, and not for digits (which take the
  logging path), so this is not a logging gap.
- Keystrokes do reach the applications: injected keys are consumed by the
  thread's keyboard layout and appear as text (one Sinhala codepoint per
  keystroke under the classic Sinhala layout, US ASCII when `si` was substituted
  to `00000409`).

Changes made while chasing this, all of which stay:

1. **`RunEdit` now requests `TF_ES_ASYNCDONTCARE | TF_ES_READWRITE`.** A
   synchronous (`TF_ES_SYNC`) request from inside a key event sink is refused by
   TSF, so compositions could never render even once keys arrived. The failure
   is now logged.
2. **`EnableProfiles` action in the registrar** (`registrar.exe enable`), using
   `EnableLanguageProfile`, `SetDefaultLanguageProfile` and
   `ActivateLanguageProfile`. The registry-only registration left ctfmon with no
   per-user enable state, and `HKCU\...\CTF\TIP` held `Enable=0` for every
   Sinhala profile. All calls now return `hr=0` and
   `GetDefaultLanguageProfile(si-LK)` reports `LiyanaSekara (Unicode)`.
   `ActivateLanguageProfile` returns `E_INVALIDARG` once the profile is already
   active, which is harmless.
3. **Diagnostics that made the above visible**: `LogActiveProfile()` logs the
   profile TSF considers current on every key-sink focus change, and the `A`-`Z`
   branch of `OnTestKeyDown` no longer eats keys silently.

### Language configuration, and how to undo it

`si` was resolving to a keyboard *layout* rather than to a text service, which
is why the layout owned every keystroke:

```
HKCU\Keyboard Layout\Preload      1 = 00000409, 2 = d001045b
HKCU\Keyboard Layout\Substitutes  d001045b -> 0000045b
```

`d001045b` is the pseudo layout that marks the language as TIP-served. Note that
`Set-WinUserLanguageList -Force` **regenerates `Preload`** and silently drops it,
so it must be written afterwards. With this in place `si` resolves to
`hkl=0x045B045B` (real Sinhala) instead of `0x0409045B` (Sinhala substituted to
US), and the language is usable even while the text service is not.

Backups: `%LOCALAPPDATA%\LiyanaSekara\keyboard-layout-backup.reg` and
`langlist-backup.json` in the same directory restore both.

### What is left

The sink is registered and focused, yet TSF never consults it, so the defect is
inside the service object or its advice, not in the setup. The next experiment
should log, from one test app only, `this`, `GetCurrentThreadId()` and every
`QueryInterface` IID, then compare against a service built exactly on the
SampleIME shape (advise order, `ITfThreadFocusSink`, display attribute provider,
`ITfTextEditSink`). The `tsf_host.exe` `TestKeyDown` probe is not usable as
evidence: the host never calls `ITfThreadMgr::SetFocus` on a document manager of
its own, so TSF has no focused context to route to.

Corollary for testing: WordPad (`WordPadClass`) is the reliable host, and
reading the document back through Ctrl+A/Ctrl+C gives codepoints, which
distinguishes our engine from the classic layout (8 keystrokes that compose to
one word versus 8 codepoints).

## Working input path: the keyboard hook — 2026-11-29

TSF never hands the text service a key event on this machine, and after a full
session of measurement the remaining gap is inside the service/advice rather than
in registration (see the previous section). Rather than block typing on that, the
input path now runs through `platform/windows/hook`, and it works:

```
type  ayubowan
get   අයුබොවන්
```

Verified end to end in Notepad by reading the document back through the clipboard:
`cps = 3461,3514,3540,3510,3548,3520,3505,3530` (plus the separator), and the
editing path was verified the same way: `k`,`a`,backspace,`a`,space leaves `ක `
with the retracted step rendered as `ක්`.

How it works, and the two mistakes worth remembering:

1. **Decide in the hook, type on the loop.** `SendInput` called from inside a
   `WH_KEYBOARD_LL` callback is dropped while the hook is still on the stack, so
   the callback only queues a `RenderJob{deletes, text}` and posts to a
   message-only window; the message loop performs the actual typing.
2. **Own events are tagged.** Every injected event carries `dwExtraInfo = "LIYA"`,
   so the host never reconverts its own output. `LIYANASEKARA_ALLOW_INJECTED=1` lets
   injected keys through for automated tests, which is otherwise impossible to do.

Composition is kept on screen the way hook-based IMEs do it: the open word is
retyped each keystroke, so backspace deletes exactly the UTF-16 units this host
wrote and retract works. `Ctrl+Alt+L` toggles, `%APPDATA%\...\Startup\LiyanaSekara.lnk`
starts it at logon, `stop.cmd` stops it.

Known limits: applications running elevated are not reached from a non-elevated
host; the host must run for every interactive session it is wanted in; digits and
punctuation pass through to the underlying layout, so the Windows keyboard should
stay on English.

The TSF service, `registrar.exe enable`, and the language configuration from the
earlier section stay in place: the service is still registered, still enabled, and
still reported as the active profile, so it needs no re-installation once key
delivery is fixed.

### Following the Windows keyboard

The host reads the foreground thread's input language every 200 ms and switches
itself accordingly: `si` means convert, anything else leaves the typing alone. So
`Win+Space` is the switch, the same gesture Windows uses for its own keyboards,
and the language indicator is the status light.

Two supporting settings make that feel like one keyboard rather than two:

- `HKCU\Keyboard Layout\Substitutes\0000045b = 00000409` — the Sinhala language
  uses an English layout underneath, so digits and punctuation stay ASCII. (While
  the text service was registered the substitute was keyed on `d001045b`; the
  cleanup section below carries the final state.)
- The host only reacts when the language *changes*, so a manual `Ctrl+Alt+L` or
  double-`Shift` override survives until the next Win+Space.

Verified: with English selected, `k`,`a` typed `ka`; after Win+Space to Sinhala,
`k`,`a` composed `ක` and `.` committed `ක.` with an ASCII period. The log recorded
`enabled=0 quiet=1` and `enabled=1 quiet=1` at the two language changes.

### Removing the dead keyboard entries

With the hook doing the input work, the registered text service was only a dead
entry in **Settings → Language → Sinhala → Keyboards**, so it was taken out:

```
# language list: Sinhala keeps the language, loses the TIP
Set-WinUserLanguageList -Force          # with si InputMethodTips cleared
Set-WinDefaultInputMethodOverride -InputTip ''
reg delete HKCU\Software\Microsoft\CTF\Assemblies\0x0000045b /f
registrar.exe uninstall <tip_x64.dll> <tip_x86.dll>   # elevated
reg delete HKCU\Software\Microsoft\CTF\TIP\{A7C3F1D2-5B41-4E8C-9F60-2D8B4E1A7C33} /f
```

`HKCU\Keyboard Layout\Substitutes\0000045b = 00000409` is what keeps punctuation
ASCII now that the language uses the plain Sinhala layout; note that
`Set-WinUserLanguageList -Force` rewrites `Preload` and clears `Substitutes`, so
the substitute has to be written *after* the language list.

Verified after the cleanup: `registrar.exe profiles` lists `0 from LiyanaSekara`, the
Sinhala language has a single keyboard entry, and Win+Space then `k`,`a`,`.' still
produces `ක.` with an ASCII period.

Left alone deliberately: Microsoft's own correction/speech TIPs, and the
third-party **Sinhala Typer** registration (`C:\Program Files\Sinhala Typer`,
still installed, disabled, with its own `uninstall.exe`).

### Layout-independent symbols

While Sinhala is selected the hook types the mapped symbols itself instead of
letting the layout do it, so `1`, `.`, `=`, `,` and friends are always ASCII:

| typed | result |
|---|---|
| `1.2=ka` | `1.2=ක` |

Verified by reading the document back: codepoints `49,46,50,61,3482`. That also
makes the `Substitutes` trick unnecessary for correctness, though it stays as the
harmless original setting.

### Realtime phonetic-to-legacy (FM Abhaya) output - later

The engine already knows the legacy keymap and legacy output tables, but the
hook today always commits Unicode. The next planned feature is a mode where the
composition renders to FM Abhaya legacy fonts in real time, the same streaming
way Unicode is produced now - for MS Office users whose templates are built on
those fonts. Settings page groundwork (the config registry keys and the
settings window) is where the mode switch will land.
