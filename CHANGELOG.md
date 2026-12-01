# Changelog

Every released version of LiyanaSekara, newest first. The release notes on
GitHub are the matching section below, with install instructions appended.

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
