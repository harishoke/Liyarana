# Technical comparison of Sinhala input methods on Windows

_Implementation and trade-off comparison for LiyanaSekara, Windows Sinhala layouts, and the Helakuru layout observed on this PC — December 5, 2026._

---

## 📋 Summary

These options are not all the same kind of keyboard. Windows Sinhala and Wij 9, and the Helakuru registration observed on this PC, are keyboard-layout DLL registrations. LiyanaSekara appears in the switcher as a branded TSF profile, but its current Windows typing path is a separate low-level hook and phonetic transliteration engine.[^1]

LiyanaSekara's main advantage is that users can type Singlish/phonetic sequences and receive Sinhala Unicode, with a branded switcher entry. Its main trade-offs are that the LiyanaSekara host must be running, it uses system-wide keyboard and mouse hooks, and Windows blocks its injected input from reaching higher-integrity apps unless the host is also elevated. It also has no measured head-to-head speed comparison against Helakuru or the Windows layouts.

## 🧭 How the input paths differ

The diagram separates the switcher identity from the component that actually transforms keystrokes.

```mermaid
flowchart LR
    accTitle: Sinhala keyboard input paths
    accDescr: Windows layout DLLs map keys for an application. LiyanaSekara instead uses a hook and phonetic engine to send Unicode, while its TSF profile supplies the branded switcher entry.

    keys([Keystrokes]) --> layout[Windows or Helakuru layout DLL]
    layout --> app[Target application]
    keys --> hook[LiyanaSekara low-level hook]
    hook --> engine[Phonetic engine]
    engine --> unicode[Unicode via SendInput]
    unicode --> app
    profile[Branded TSF profile] -. name and icon .-> switcher[Win+Space list]
```

| Option | Implementation verified here | Input approach | Main dependency or limitation |
| --- | --- | --- | --- |
| Windows Sinhala | Registry points to `KBDSN1.DLL` (`0000045b`) | Windows keyboard-layout mapping | No LiyanaSekara host needed; exact key mapping was not re-tested for this comparison |
| Sinhala - Wij 9 | Registry points to `KBDSW09.DLL` (`0001045b`) | A separate Windows keyboard-layout mapping | No LiyanaSekara host needed; exact key mapping was not re-tested |
| Helakuru | Registry points to `Helakuru.dll` (`a000045b`) | Third-party keyboard-layout registration | Its DLL's internal mapping and runtime behavior were not inspected |
| LiyanaSekara | TSF profile for the branded name/icon, plus a separate hook and Rust engine | Singlish/phonetic input is translated into Sinhala Unicode; optional FM Abhaya mode emits legacy-font codes | The host must be running; actual typing is not performed by the TSF profile on this PC |

The current LiyanaSekara hook source explains that the TSF service was not receiving key events on this PC, so the hook handles typing. The hook consumes relevant keys when Sinhala is active, maintains a short composition, and injects Unicode packets with `SendInput`; when LiyanaSekara is disabled, ordinary key events pass through. See [hook.cpp](../platform/windows/hook/hook.cpp), [sinhala-phonetic](../core/crates/sinhala-phonetic/src/lib.rs), and [dllmain.cpp](../platform/windows/tsf/src/dllmain.cpp). Windows documents TSF as a framework for text services, including keyboard processors.[^2]

## ⚡ Speed and execution

The available LiyanaSekara measurement is a **single-machine latency probe**, not a comparison:

- The human-paced Windows probe passed nine built-in phrases.
- Hook-to-`SendInput` latency across 90 updates was **2.52 ms at p95** and **3.06 ms maximum**.
- These figures measure the hook's injection path, not end-to-end rendering, and do not show whether LiyanaSekara is faster than Helakuru or either Windows layout. The result is recorded in [CHANGELOG.md](../CHANGELOG.md).

No matching benchmark was run for the three other layouts, so it would be misleading to claim that LiyanaSekara types faster or slower than they do. A familiar direct key mapping may feel faster to someone already trained on that mapping; a Singlish typist may find LiyanaSekara's phonetic scheme more natural.

LiyanaSekara sets its process to `HIGH_PRIORITY_CLASS`, its main thread to `THREAD_PRIORITY_TIME_CRITICAL`, and requests a 1 ms timer resolution. These are responsiveness choices, not proof of a performance problem. Windows warns that high-priority work can preempt ordinary tasks, and that higher timer resolution can increase scheduling activity and affect power-saving behavior. No CPU, battery, or system-responsiveness comparison was measured for this document.[^3][^4]

## ⚠️ Trade-offs of LiyanaSekara

1. **Requires a running host.** If the hook is stopped or fails to start, the branded TSF entry can remain visible, but phonetic conversion will not run. The traditional layout DLLs do not depend on the LiyanaSekara host.
2. **Elevated-app limitation.** `SendInput` is subject to Windows UIPI: a process cannot inject input into a higher-integrity application. LiyanaSekara's README notes that the host must also run elevated to reach an elevated target app.[^5]
3. **Global input hooks.** The host installs low-level keyboard and mouse hooks for the current desktop. It needs to observe events to decide whether Sinhala conversion is active and to discard an open composition when the caret moves. Per-keystroke logging is disabled by default; `LIYANASEKARA_VERBOSE=1` enables it. This is an architectural difference, not evidence that keystrokes are sent over a network.[^6]
4. **Composition behavior and learning curve.** LiyanaSekara accepts phonetic sequences, so an ambiguous prefix can change as more letters arrive (for example, `t` versus `th`). Backspace retracts the last typed key. Users accustomed to a physical Sinhala key map may need to learn the phonetic map; applications that handle injected input unusually may behave differently.
5. **Legacy-font mode is not ordinary Unicode text.** The default mode emits Sinhala Unicode. FM Abhaya mode is for documents using that legacy font and emits its legacy code positions instead; it is not the better choice for normal Unicode text.

The project has tests for the phonetic engine and composition handling, but the latest installer E2E pass did not include its optional real typing executable. The install/removal checks therefore do not add a new typing-speed result.

## ✅ Which one fits

| If you prioritize… | Better fit |
| --- | --- |
| Typing Sinhala by entering familiar Singlish/phonetic sequences | LiyanaSekara |
| A direct physical key mapping without a LiyanaSekara background host | A Windows Sinhala layout |
| A particular Helakuru key mapping you already know | Helakuru, if its registration is restored |
| Sinhala Unicode output with the LiyanaSekara branded switcher entry | LiyanaSekara's default mode |
| Documents specifically formatted for FM Abhaya | LiyanaSekara's FM Abhaya mode |

On this PC, the installer's opt-in system-wide option removed the Windows Sinhala, Wij 9, and Helakuru registrations for all users, with backups under `%ProgramData%\LiyanaSekara\KeyboardLayouts`. That was a defect and it is corrected in 0.6.0: removing the stock Sinhala layout takes away the base layout the Sinhala language rides on, so Win+Space no longer changes the language and nothing types Sinhala. The option now removes only the Wij 9 and Helakuru keyboards, and setup restores the stock layout where an earlier version removed it. It does **not** uninstall Helakuru's application or delete `Helakuru.dll`; uninstalling LiyanaSekara restores the saved registrations. The current state and exact registry identifiers are recorded in the [keyboard cleanup status report](./windows-keyboard-cleanup-status-2026-12-05.md).

## 📚 Sources and scope

The comparison of the other layouts is limited to registry metadata observed on this PC: `KBDSN1.DLL`, `KBDSW09.DLL`, and `Helakuru.dll`. Their binary implementations and exact key maps were not reverse-engineered or benchmarked. LiyanaSekara implementation details are linked above; its measured latency is from the project's earlier test report. This document is a technical comparison, not a security audit or an independent product review.

[^1]: LiyanaSekara repository. [Keyboard cleanup status and observed registry identifiers](./windows-keyboard-cleanup-status-2026-12-05.md).
[^2]: Microsoft. "Text Services Framework." https://learn.microsoft.com/en-us/windows/win32/tsf/text-services-framework
[^3]: Microsoft. "SetPriorityClass function." https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-setpriorityclass; Microsoft. "SetThreadPriority function." https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-setthreadpriority
[^4]: Microsoft. "timeBeginPeriod function." https://learn.microsoft.com/en-us/windows/win32/api/timeapi/nf-timeapi-timebeginperiod
[^5]: Microsoft. "SendInput function." https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-sendinput
[^6]: Microsoft. "SetWindowsHookExW function." https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-setwindowshookexw
