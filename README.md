# LiyanaSekara

Sinhala input method for Windows 10/11: type Singlish and get Sinhala Unicode in any application.
The supported input path is the low-level keyboard hook in `platform/windows/hook`. It uses the
Rust engine and injects Unicode text, runs at sign-in, and toggles with `Ctrl+Alt+L`.

The installer adds Sinhala with one stock Windows keyboard entry and removes stale substitute,
private-layout, and TSF registrations left by older builds. The old TSF implementation is not built
or shipped.

The transliteration engine is pure Rust with no Windows dependency, so every mapping rule is
testable on any platform. The C++ layers only translate keystrokes.

## Layout

```
core/crates/sinhala-tables     static key tables for the phonetic scheme
core/crates/sinhala-phonetic   streaming Singlish -> Unicode transliteration
core/crates/sinhala-engine     mode router and C ABI used by the Windows hook
core/crates/sinhala-cli        headless harness for testing mappings
platform/windows/hook          keyboard hook host, the working input path
platform/windows/shared        C ABI shared with the engine
platform/windows/tsf           retired TSF implementation; installer cleanup only
platform/windows/registrar     diagnostic tool for retired TSF profiles
platform/windows/installer     Inno Setup installer, built on a tag
```

## Using it

Install the published build: the [releases page](https://github.com/harishoke/liyanasekara/releases/latest)
holds `LiyanaSekara-<version>-setup.exe`. It copies the app to Program Files, adds Sinhala with one
stock keyboard entry, cleans up registrations from older builds, and starts the host when you sign in.
Run it from the repository instead:

```
platform\windows\hook\build\liyanasekara-hook.exe   # or start.cmd
platform\windows\hook\stop.cmd                  # stop it
```

Switch keyboards the way Windows does: **Win+Space**. Choose the Sinhala language and typing becomes
Sinhala (`ayubowan ` → **අයුබොවන්**); choose English and it is plain English again. Nothing else to
learn, and the language indicator Windows already shows is the status.

The Sinhala keyboard is Windows' own unsubstituted layout; the hook reads keys and injects Unicode
directly, so it does not need a second product keyboard or layout substitution. For a single word
in the other script without leaving the language, `Ctrl+Alt+L` or a double tap of `Shift` toggles
until the next Win+Space; the tray menu can enable Sinhala and **Settings...** opens the window.
Use **Win+Space** to switch back to English.

Typists using documents formatted with FM Abhaya can switch to **FM Abhaya mode** from the tray
menu or Settings. Input remains phonetic; the engine renders the typed text using FM Abhaya's legacy
code points. The tray menu also has a **Dark mode** item (follow the system, or force dark), and
Settings has a **Keymap** page showing the full phonetic keymap in a Sinhala font.

`liyanasekara-hook.exe` starts automatically because of
`%APPDATA%\Microsoft\Windows\Start Menu\Programs\Startup\LiyanaSekara.lnk`; delete that shortcut to stop it
starting with Windows.

During typing, the hook queues edit steps for its message loop. The loop merges edits that are
already queued when an ambiguous phonetic prefix is corrected, then flushes immediately; it does
not wait for a quiet-key timer or a future keystroke. The document composition is kept current by
replacing only the changed UTF-16 tail. Backspace retracts a keystroke rather than a character.
Applications running elevated are not reached from a non-elevated hook; start the host elevated if
you need them. Per-keystroke logging is off by default (`LIYANASEKARA_VERBOSE=1` enables it,
`hook.log`).

The human-paced Windows typing probe passed all nine built-in phrases. Across 90 hook timing
samples, key-to-`SendInput` latency was 2.52 ms at p95 and 3.06 ms maximum on the test machine.
These measurements cover hook delivery, not Chrome's paint time.

## Development

```
cargo test                                   # engine and table tests
cargo run -p sinhala-cli -- ayubowan         # render a phrase
cargo run -p sinhala-cli -- --trace ayubowan # show each keystroke step
cargo run -p sinhala-fixture                 # the tests/ fixture suite, typed at full speed
```

## Building the Windows layer

The hook needs MSVC and the Windows SDK headers. Neither has to be installed
system-wide: `.toolchain/sdk` holds the SDK from the NuGet packages
`Microsoft.Windows.SDK.CPP.x64` / `.x86` plus the headers read out of
`Microsoft.Windows.SDK.CPP`. `.toolchain` is not committed.

```
cargo build --release -p sinhala-engine --target x86_64-pc-windows-msvc
platform/windows/hook/build.sh x64          # produces build/liyanasekara-hook.exe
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

The installed-hook test types the paired input and expected output from
`tests/typing_test.md` with fast human-like timing, uppercase Shift presses, and occasional
corrected mistakes. It checks against the fixture text rather than asking the engine for its own
expected answer. The engine tests separately verify FM Abhaya output against the same typing cases.

For the cases that need a real desktop session, `tests/sandbox` runs the same script inside a
throwaway Windows Sandbox:

```
tests\sandbox\run-on-host.ps1 -Installer C:\dist\LiyanaSekara-0.5.3-setup.exe
```

It copies the setup, the checks and `typing_e2e.exe` (compiled like `stress.cpp`, against the engine
library) into `tests\sandbox\share`, prints the verdict, and the sandbox shuts itself down at the
end.

The installer and E2E test use `registrar.exe` to verify that no retired TSF
profile remains in the Windows switcher:

```
cd platform\windows\registrar
build\registrar.exe verify      # COM server and TIP keys, both registry views
build\registrar.exe profiles    # what TSF enumerates for si-LK
```

After that the service appears under Settings → Time & language → Language &
region → Sinhala → Keyboards, and switches with `Win+Space`.
