# LiyanaSekara

Sinhala input method for Windows 10/11: type Singlish and get Sinhala Unicode in any application.

Two halves exist, and only the first one currently puts text on screen:

- **`platform/windows/hook`** — a low-level keyboard hook that drives the engine and types the result
  as Unicode. This is the working input path. It runs at logon from a Startup shortcut, needs no
  registration and no elevation, and toggles with `Ctrl+Alt+L`.
- **`platform/windows/tsf`** — a Text Services Framework text service. It activates and is
  focused, but TSF on this machine never hands it a key event, so it does not produce text. It is
  registered so that Windows has a name and an icon for the Sinhala keyboard: the language list
  offers **LiyanaSekara** with the app's mark instead of a nameless layout entry. The measurements
  are in [PLAN.md](PLAN.md).

The transliteration engine is pure Rust with no Windows dependency, so every mapping rule is
testable on any platform. The C++ layers only translate keystrokes.

## Layout

```
core/crates/sinhala-tables     static key tables for the phonetic scheme
core/crates/sinhala-phonetic   streaming Singlish -> Unicode transliteration
core/crates/sinhala-engine     mode router and the C ABI exported to both hosts
core/crates/sinhala-cli        headless harness for testing mappings
platform/windows/hook          keyboard hook host, the working input path
platform/windows/tsf           C++20 TSF text service (links sinhala-engine)
platform/windows/registrar     profile registration tool
platform/windows/installer     Inno Setup installer, built on a tag
```

## Using it

Install the published build: the [releases page](https://github.com/harishoke/liyanasekara/releases/latest)
holds `LiyanaSekara-<version>-setup.exe`. It copies the files to Program Files, registers the keyboard so
Windows has a name and an icon for it, adds LiyanaSekara to the Sinhala language list, and starts the host
when you sign in. Run it from the repository instead:

```
platform\windows\hook\build\liyanasekara-hook.exe   # or start.cmd
platform\windows\hook\stop.cmd                  # stop it
```

Switch keyboards the way Windows does: **Win+Space**. Choose the Sinhala language and typing becomes
Sinhala (`ayubowan ` → **අයුබොවන්**); choose English and it is plain English again. Nothing else to
learn, and the language indicator Windows already shows is the status.

The Sinhala language keeps its normal layout, which is pointed at English underneath
(`HKCU\Keyboard Layout\Substitutes\0000045b = 00000409`), so digits and punctuation stay ASCII
inside Sinhala words (`ක.` rather than a Sinhala full stop). Its keyboard list therefore holds a
single entry, and that entry is LiyanaSekara itself, with the app's icon. For a single word
in the other script without leaving the language, `Ctrl+Alt+L` or a double tap of `Shift` toggles
until the next Win+Space; clicking the tray icon opens its menu, where Sinhala and English do the
same and **Settings...** opens the window.

Typists who learned the classic typewriter layout rather than the phonetic scheme can switch the
engine to **Legacy mode** from the tray menu or Settings; it translates each key through Windows'
own Sinhala layout. The tray menu also has a **Dark mode** item (follow the system, or force dark),
and Settings has a **Keymap** page showing the full phonetic keymap in a Sinhala font.

`liyanasekara-hook.exe` starts automatically because of
`%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\LiyanaSekara.lnk`; delete that shortcut to stop it
starting with Windows.

Behaviour worth knowing: the composition is kept on screen by retyping it, so the last word is
rewritten on every keystroke. Backspace retracts a keystroke rather than a character. Applications
running elevated are not reached from a non-elevated hook; start the host elevated if you need them.
Per-keystroke logging is off by default (`LIYANASEKARA_VERBOSE=1` enables it, `hook.log`).

## Development

```
cargo test                                   # engine and table tests
cargo run -p sinhala-cli -- ayubowan         # render a phrase
cargo run -p sinhala-cli -- --trace ayubowan # show each keystroke step
cargo run -p sinhala-fixture                 # the tests/ fixture suite, typed at full speed
```

## Building the Windows layer

The text service needs MSVC and the Windows SDK headers. Neither has to be
installed system-wide: `.toolchain/sdk` holds the SDK from the NuGet packages
`Microsoft.Windows.SDK.CPP.x64` / `.x86` (libs) plus the headers read out of
`Microsoft.Windows.SDK.CPP`, which is far smaller than the full SDK installer.
`.toolchain` is not committed.

```
cargo build --release -p sinhala-engine --target x86_64-pc-windows-msvc
platform/windows/hook/build.sh x64          # produces build/liyanasekara-hook.exe
platform/windows/tsf/build.sh x64           # produces build/tip_x64.dll
platform/windows/tsf/build/tip_smoke.exe    # COM object smoke test, no registration
```

The hook's typing bookkeeping has its own stress test: `platform/windows/hook/test/stress.cpp`
runs the composition state machine against a simulated document next to a reference model that
rewrites whole words, so any divergence in the tail-only diff is a failure. It covers the
reported mid-word click bug at every caret position and fuzzes 60 000 keystrokes; CI runs it on
every push.

What a user actually gets is checked by `tests/e2e/verify-install.ps1`: it runs the setup with
`/SILENT` and then asserts what the machine ends up with - the installed files, exactly one Sinhala
keyboard in the language list, no substitute entry, no retired layout or text service left behind,
the tray host running with the hook installed, the settings window starting and staying up,
`typing_e2e` typing a phrase through the installed hook, and the uninstall taking all of it away
again. The workflows run it on every push, and around every release: once against the setup that is
about to be attached, and once against the file the release serves afterwards. All of that happens
on a runner, so nothing opens on the machine being worked on.

For the cases that need a real desktop session, `tests/sandbox` runs the same script inside a
throwaway Windows Sandbox:

```
tests\sandbox\run-on-host.ps1 -Installer C:\dist\LiyanaSekara-0.5.2-setup.exe
```

It copies the setup, the checks and `typing_e2e.exe` (compiled like `stress.cpp`, against the engine
library) into `tests\sandbox\share`, prints the verdict, and the sandbox shuts itself down at the
end.

Registering the service writes under HKLM and needs an elevated shell:

```
platform\windows\tsf\register.cmd        # installs x64 and x86 in one step
platform\windows\tsf\unregister.cmd      # removes both
```

`registrar.exe` reports what actually happened, which `regsvr32 /s` does not:

```
cd platform\windows\registrar
build\registrar.exe verify      # COM server and TIP keys, both registry views
build\registrar.exe profiles    # what TSF enumerates for si-LK
```

After that the service appears under Settings → Time & language → Language &
region → Sinhala → Keyboards, and switches with `Win+Space`.
