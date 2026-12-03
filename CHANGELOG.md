# Changelog

Every released version of LiyanaSekara, newest first. The release notes on
GitHub are the matching section below, with install instructions appended.

## Unreleased

- Fixed: words with rakaransaya and yansaya no longer come out mangled
  (`pradhhaana` typed as something like ප්රඩධාන instead of ප්‍රධාන), and
  the correction that follows a half-typed key no longer leaves a stale
  letter behind. The cause was two layers deep. The Windows "Sinhala"
  keyboard is not a plain layout but an IME-backed input processor, and an
  input processor claims injected real keystrokes: the application receives
  VK_PROCESSKEY, and anything that is not TSF-aware drops it as a no-op.
  The hook probed the Sinhala layout for the keys that type the zero-width
  joiner and pressed them for the rakaransaya and yansaya, so with that
  keyboard active the joiner never reached the document. From that keystroke
  on, the hook's record of what was on screen and the document itself
  disagreed by one invisible unit, and every following replacement erased
  the wrong amount - which is how a stale ඩ survived in the middle of a
  corrected word. The probe itself was not trustworthy either: ToUnicodeEx
  keeps dead-key state in the shared layout, so what it reported varied from
  run to run and could select a key that types nothing at all. The joiner
  probing and the layout-key injection are gone; every unit the hook types,
  joiners included, goes out as a KEYEVENTF_UNICODE packet, which an active
  input processor passes untouched and every application stores as-is - the
  same path the rest of the text always took.

## 0.5.2 - 2026-12-02

- Fixed: FM Abhaya mode now uses phonetic input and renders the output with the
  font's legacy code points instead of bypassing the engine through Windows'
  physical Sinhala typewriter layout.
- Fixed: the Windows typing test now compares real hook output with the
  checked-in input/expected pairs, including the fixture's documented
  paragraph corrections. It types uppercase letters with Shift and exercises
  fast human-like timing, word breaks, and corrected mistakes.
- Removed: the unused TSF service build and installer staging. The installer
  still removes TSF registrations from older versions and leaves exactly one
  stock Sinhala keyboard entry.

## 0.5.1 - 2026-12-02

- Fixed: the last "extra Sinhala keyboard" in the Win+Space switcher. The
  per-user substitute entry that turned the Sinhala layout into US keys is gone
  - it was the substitute itself that made the switcher list one keyboard twice,
  as "Sinhala, US keyboard" and as "Sinhala, Sinhala keyboard". The hook never
  needed it: it does not read what the layout maps a key to, it decides every
  character itself and injects it as a Unicode event. The repair script now
  sweeps every substitute this product ever wrote, and treats a leftover one as
  something to heal. What is left under Sinhala is exactly one keyboard:
  Windows' own, unsubstituted.
- Note: with the plain Sinhala layout underneath, switching Liyarana off with
  Ctrl+Alt+L while the Sinhala language is selected now leaves the genuine
  Sinhala keyboard - the keys type Sinhala letters, the way that keyboard does
  on any Windows machine. Win+Space to English is the way back to English.

## 0.5.0 - 2026-12-02

- The settings window is new, and it is a separate program: Slint draws it and
  the tray host launches it, so the keyboard hook never waits on a window. One
  window, five pages: General, Keymap, Updates, About and License. Every control
  is drawn for this app rather than borrowed from a widget kit, which is what
  keeps the window small and the spacing right on a high-DPI screen.
- The Keymap page reads the engine's own tables, so what it shows cannot drift
  from what typing does: vowels, consonants, vowel signs, marks and joiners,
  each with the key that types it.
- The theme is a setting now - follow the system, light, or dark - and the whole
  window follows it the moment it is chosen. The tray menu follows the same
  choice.
- Settings changes apply immediately: the window writes the registry the host
  already reads and announces the change, and the host re-reads it, switches the
  engine's mode if it moved, and repaints the tray. No restart, and no shared
  state between the two processes.
- Turning "Start LiyanaSekara when I sign in" on or off in the window writes the
  same Run entry the host checks, so the state shown is the state Windows has.

## 0.4.9 - 2026-12-01

- Fixed: the extra "Sinhala" keyboards in the language switcher are gone for
  good. The keyboard the language offers is now Windows' own Sinhala layout
  (045B:0000045B) and nothing else: the private layout id that older versions
  defined is removed, the text service registration that older versions added
  is removed, and the heal pass sweeps both, plus every stray TSF assembly item
  and bookkeeping entry that could put a second stop in Win+Space. A layout the
  system already knows cannot grow a duplicate name, which is what made this
  recur after every update.
- Fixed: an update no longer closes every window. The installer ships no text
  service DLL - a DLL that Windows maps into every application that hosted it
  was the reason an upgrade had to stop them all - and Restart Manager is told
  to close only this product's own executable. Nothing is restarted afterwards;
  the hook starts itself.
- Legacy mode is FM Abhaya, and it works: typing is phonetic, and the output is
  rendered at FM Abhaya's font positions as you type, so a document that uses
  the ASCII font shows Sinhala. The mapping is derived from the Pandukabhaya
  project's MIT-licensed FM Abhaya table, inverted and matched longest-first, so
  conjuncts (rakaransaya, yansaya) come out whole. ASCII, digits and punctuation
  are never touched: only the Sinhala block is converted.
- The tray menu lost its "Dark mode" item, which did not belong in a tray; the
  theme stays a setting, in Settings > General.

## 0.4.8 - 2026-12-01

- Fixed: a second "Sinhala" keyboard kept reappearing in the Windows keyboard
  list after every update or sign-in. The repair script used to add the plain
  Sinhala layout first and remove it after, and with ctfmon killed mid-update
  that removal never propagated; the hook's startup heal then re-ran the risky
  add at every sign-in. The script now installs only the extended layout -
  never adding the plain one - and its normalize pass reads the registry
  directly (the input API lies transiently at logon), waits for the write to
  settle, and sweeps the leftover assembly entries the plain layout leaves
  behind. A machine that already grew the extra keyboard heals on the next
  run; a clean machine is never touched.
- Typing: the engine now passes the full fixture suite in tests/ - 77 cases
  of words, phrases, keystroke streams, backspace retractions and marathon
  paragraphs, each typed through the engine at maximum speed, one keystroke
  per push with nothing between them, faster than any human can type and
  identical to the hook's worst case. The fixtures drove a long list of
  fixes: conjuncts (rakaransaya, yansaya) and dead consonants now render
  exactly as the fixture's own key tables spell them, repaya is typed as a
  plain ra+hal, a vowel sign after a letter inserts the glide the fixture
  expects, and the sanyaka letters, ou, ruu and the remaining vowel signs
  gained their keys. The runner lives in a new sinhala-fixture crate and is
  part of the workspace tests; the seven cases where the fixture contradicts
  its own tables are run against the corrected spelling and documented in
  the harness.
- The tray menu follows the dark theme too, and a "Dark mode" item toggles
  it: system (the default), or forced dark. The settings window picks up the
  choice the moment it opens.
- A Keymap page in Settings shows the phonetic keymap - every letter, vowel
  sign, sanyaka and special key, rendered in a Sinhala font.
- Legacy mode: the tray menu and Settings now offer the classic Sinhala
  typewriter layout, translated through Windows' own Sinhala keyboard, for
  typists who never learned the phonetic scheme.
- Fixed: the links on the About page did nothing when clicked. The static
  control's click message and the button's share a value, so the link cases
  sat behind a branch Windows never reached; they are handled first now, and
  the repository and license pages open in the browser.

## 0.4.7 - 2026-12-01

- Fixed: a literal 'z' appeared in Sinhala words at exactly the places the
  engine had typed a zero-width joiner - the conjuncts (rakaransaya,
  yansaya) and the split dead consonants. Some applications mangle those
  injected code points; the joiners now go out as the Sinhala layout's own
  real keys - the same keystrokes a typist on that layout makes - probed
  from the layout at runtime. The rakaransaya and yansaya sequences and a
  lone ZWJ each have a key; a non-Sinhala layout keeps the direct injection.
- Fixed: the first letter after Win+Space still arrived in the language
  just left, because the application answers with its old keyboard layout
  until it has processed the switch. With exactly two layouts installed
  the gesture is a toggle the hook can predict at the moment it ends, and
  stale layout reads are ignored while the switch settles.
- The check rows in Settings toggle on the press and paint right there,
  instead of waiting for the release; every rapid press counts, including
  the ones Windows reports as double-clicks.

## 0.4.6 - 2026-12-01

- Settings answers clicks the moment they happen. The window rides the hook
  process's message loop, which is never idle while typing, and a queued paint
  could wait behind that work; check rows and navigation pills now paint
  synchronously on press and release.
- A pressed check box tints immediately, so the click reads as instant even
  before the toggle lands.
- The check mark glyph is gone: the box is a solid brand indigo fill when on
  and an empty rounded square when off.

## 0.4.5 - 2026-12-01

- The settings window takes the Windows 11 shape: a navigation column
  (General, Updates, About, License) beside a page pane, 640x470 instead of
  the tall single column.
- Dark mode, following the system app theme. One palette drives the whole
  window; the title bar joins the scheme, and the check boxes are owner
  drawn so they match in both themes.
- A License page with the full PolyForm Noncommercial 1.0.0 text as plain
  prose, with the copyright and Required Notice lines. The repository's
  LICENSE file carries the same notice.
- Credits now read "Designed and developed by Ashen Nethsara"; the profile
  link points to github.com/AshenNethsara.
- Fixed: the license box smeared when scrolled (an edit must erase
  opaquely), and Unicode rule characters showed as mojibake (the source is
  compiled in the system code page; the headings are ASCII now).

## 0.4.4 - 2026-12-01

- Fixed: every label rendered at pixel sizes instead of point sizes, so the
  window read small no matter what it asked for. Fonts are converted from
  points to pixels now, and the layout was re-tuned for the real 12pt body.
- Fixed: the OK and Cancel buttons were clipped off the bottom; the frame is
  measured with AdjustWindowRect so the layout is client-relative.
- The secondary buttons gained a border, and the About column is aligned to
  one left edge.

## 0.4.3 - 2026-12-01

- The settings window fits its margins again, and the installer wizard shows
  its banners (Inno's wizard draws BMP reliably; the PNGs embedded but never
  rendered).
- The PolyForm Noncommercial License ships with the app, and the About page
  states its terms in one line.
- The installer asks before closing running applications and starts them
  again after it finishes.

## 0.4.2 - 2026-12-01

- The settings window is readable at last: real control sizes, spacing that
  matches, and a layout that stays on screen.
- One Sinhala keyboard in the language list, kept that way: the host
  normalizes the list at startup and heals it if the system grows a second
  entry.
- The installer asks to close applications that are running, so updates no
  longer fail on locked files.

## 0.4.1 - 2026-12-01

- Settings window overhaul: stable update check, clearer status, and an
  update path that finishes what it starts.
- Fixed: running the setup as an update no longer conflicts with the previous
  version's files.

## 0.4.0 - 2026-12-01

- A settings window with the About credits, the update check moved into it,
  and an update path that no longer fights the installed version it replaces.

## 0.3.0 - 2026-12-01

- In-app updates: the tray icon checks on its own, offers the download, and
  runs the installer when it is ready.
- A polished installer, with the setup icon fixed and the finished page
  saying the right thing.

## 0.2.1 - 2026-11-30

- Typing: dead-consonant clusters are split with ZWNJ so the caret can be
  placed between letters like the two in "ස්ති"; before, the pair behaved
  as one character.

## 0.2.0 - 2026-11-30

- The project is LiyanaSekara now, with the designed logo pack drawn in
  Stick No Bills, used from the tray to the installer.
- One Sinhala keyboard in the language list, through the TSF service's own
  API.
- The composition is dropped on clicks, so a word is never rewritten into the
  place the user clicked.
- The input language is read on the key itself, so the first letter after a
  Win+Space switch arrives in the language the user chose.

## 0.1.0 - 2026-11-30

- First release. A Rust Singlish-to-Sinhala engine, a TSF text service that
  shows in the language list, and a hook host that follows the Windows
  keyboard: Sinhala turns LiyanaSekara on, English turns it off.
- Only the part of the word that changed is retyped, digits and punctuation
  stay ASCII, and a focus move leaves the word in the window it was typed in.
- A Windows installer built by GitHub Actions on every version tag.
