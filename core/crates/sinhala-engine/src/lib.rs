//! Mode router for the LiyanaSekara input engine.
//!
//! Holds no Windows types and no UI. The Windows hook feeds keystrokes in and
//! applies the returned [`Step`] to the document.

pub mod ffi;

use sinhala_phonetic::Phonetic;
use sinhala_tables::legacy_abhaya;

/// Which conversion the engine is running.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Mode {
    /// Singlish keystrokes to Unicode Sinhala.
    Phonetic,
    /// Keys at legacy font positions to Unicode Sinhala. Not wired yet.
    LegacyKeymap,
    /// Singlish keystrokes rendered as legacy font code points - FM Abhaya's
    /// ASCII positions - so a document in that font shows Sinhala.
    LegacyOutput,
    /// Whole-run legacy text to Unicode. Not wired yet.
    Transcode,
}

impl Mode {
    pub fn from_index(index: u32) -> Option<Mode> {
        match index {
            0 => Some(Mode::Phonetic),
            1 => Some(Mode::LegacyKeymap),
            2 => Some(Mode::LegacyOutput),
            3 => Some(Mode::Transcode),
            _ => None,
        }
    }

    pub fn index(self) -> u32 {
        match self {
            Mode::Phonetic => 0,
            Mode::LegacyKeymap => 1,
            Mode::LegacyOutput => 2,
            Mode::Transcode => 3,
        }
    }

    /// Whether the mode is implemented. Legacy keymap and whole-run transcoding
    /// still wait on their own input paths.
    pub fn is_wired(self) -> bool {
        matches!(self, Mode::Phonetic | Mode::LegacyOutput)
    }
}

/// What the host should do with the composition after a keystroke.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Step {
    /// Key swallowed, composition unchanged.
    Consume,
    /// Replace the whole composition text with this.
    Compose(String),
    /// End the composition, emitting this text. May be empty.
    Commit(String),
    /// Not ours: let the application handle the key.
    PassThrough,
}

pub struct Engine {
    mode: Mode,
    phonetic: Phonetic,
}

impl Default for Engine {
    fn default() -> Self {
        Engine::new(Mode::Phonetic)
    }
}

impl Engine {
    pub fn new(mode: Mode) -> Self {
        Engine {
            mode,
            phonetic: Phonetic::new(),
        }
    }

    pub fn mode(&self) -> Mode {
        self.mode
    }

    pub fn set_mode(&mut self, mode: Mode) {
        self.flush();
        self.mode = mode;
    }

    /// True while a composition is open, so the host knows to ask the app to
    /// delete a character when backspace arrives.
    pub fn has_composition(&self) -> bool {
        !self.phonetic.is_empty()
    }

    /// Feed one keystroke.
    ///
    /// Letters extend the composition. Anything else terminates it and is
    /// emitted with the committed text, so the app never sees a half-converted
    /// word followed by a space.
    pub fn feed_char(&mut self, ch: char) -> Step {
        if !self.mode.is_wired() {
            return Step::PassThrough;
        }
        if !ch.is_ascii_alphabetic() {
            return self.terminate(ch);
        }
        let text = self.phonetic.push(ch);
        Step::Compose(self.rendered(text))
    }

    fn terminate(&mut self, ch: char) -> Step {
        if self.phonetic.is_empty() {
            return Step::PassThrough;
        }
        let mut text = self.phonetic.take();
        text.push(ch);
        Step::Commit(self.rendered(text))
    }

    /// The text as the mode publishes it. Only the legacy mode changes it: the
    /// phonetic path composes Unicode, and a document in FM Abhaya needs the
    /// font's own positions instead.
    fn rendered(&self, text: String) -> String {
        match self.mode {
            Mode::LegacyOutput => legacy_abhaya::to_legacy(&text),
            _ => text,
        }
    }

    /// True when a further keystroke could rewrite what the composition
    /// shows now: some next letter turns the current render into one that
    /// does not keep it as a prefix. A lone `t` is unstable (`th` and `ta`
    /// both replace the ට්), while `tha` is stable - every extension only
    /// appends. The host holds unstable renders briefly instead of typing
    /// them out and correcting them, so a fast typist's transient states
    /// never reach the document.
    pub fn unstable(&self) -> bool {
        if !self.mode.is_wired() || self.phonetic.is_empty() {
            return false;
        }
        let pending = self.phonetic.pending();
        let now = self.rendered(self.phonetic.render());
        for group in [b'a'..=b'z', b'A'..=b'Z'] {
            for byte in group {
                let mut next = String::with_capacity(pending.len() + 1);
                next.push_str(pending);
                next.push(byte as char);
                let after = self.rendered(sinhala_phonetic::render(&next));
                if !after.starts_with(&now) {
                    return true;
                }
            }
        }
        false
    }

    /// Retract one keystroke.
    ///
    /// With an open composition this removes the last typed key, which may drop
    /// several rendered code points. With no composition the key belongs to the
    /// application, so it is passed through and deletes committed text.
    pub fn backspace(&mut self) -> Step {
        if !self.mode.is_wired() || self.phonetic.is_empty() {
            return Step::PassThrough;
        }
        self.phonetic.backspace();
        if self.phonetic.is_empty() {
            Step::Commit(String::new())
        } else {
            Step::Compose(self.rendered(self.phonetic.render()))
        }
    }

    /// Commit any open composition. Used on focus loss, mode switch and caret
    /// movement.
    pub fn flush(&mut self) -> Step {
        if self.phonetic.is_empty() {
            Step::Consume
        } else {
            let text = self.phonetic.take();
            Step::Commit(self.rendered(text))
        }
    }

    pub fn reset(&mut self) {
        self.phonetic.clear();
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn resolvable_prefixes_are_unstable() {
        // A lone `t` can become `th` or `ta`, so holding its render saves
        // the delete-and-retype of the correction.
        let mut engine = Engine::new(Mode::Phonetic);
        engine.feed_char('t');
        assert!(engine.unstable(), "t can still be rewritten");
        engine.feed_char('h');
        assert!(engine.unstable(), "th can still become thh");
        // `am` shows අම්; an `a` drops the trailing al-lakuna.
        engine.feed_char('a');
        engine.feed_char('m');
        assert!(engine.unstable(), "am loses its hal on a vowel");
    }

    #[test]
    fn settled_syllables_are_stable() {
        let mut engine = Engine::new(Mode::Phonetic);
        for ch in "tha".chars() {
            engine.feed_char(ch);
        }
        assert!(!engine.unstable(), "tha only ever grows");
        // Word-initial `a` rewrites to `aa`, but a vowel that has already
        // attached to a consonant only gains a sign.
        engine.feed_char(' ');
        for ch in "ka".chars() {
            engine.feed_char(ch);
        }
        assert!(!engine.unstable(), "ka only ever grows");
        for ch in "amma".chars() {
            engine.feed_char(ch);
        }
        assert!(!engine.unstable(), "amma only ever grows");
    }

    #[test]
    fn empty_and_unwired_compositions_are_stable() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert!(!engine.unstable());
        engine.feed_char('x');
        engine.flush();
        assert!(!engine.unstable());
        let mut unwired = Engine::new(Mode::Transcode);
        unwired.feed_char('a');
        assert!(!unwired.unstable());
    }

    #[test]
    fn typing_letters_composes() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert_eq!(engine.feed_char('a'), Step::Compose("අ".into()));
        assert_eq!(engine.feed_char('m'), Step::Compose("අම්".into()));
        // Still unvowelled, so the second ම keeps its al-lakuna.
        assert_eq!(engine.feed_char('m'), Step::Compose("අම්ම්".into()));
        assert_eq!(engine.feed_char('a'), Step::Compose("අම්ම".into()));
        assert!(engine.has_composition());
    }

    #[test]
    fn separator_commits_and_is_included() {
        let mut engine = Engine::new(Mode::Phonetic);
        engine.feed_char('k');
        engine.feed_char('a');
        assert_eq!(engine.feed_char(' '), Step::Commit("ක ".into()));
        assert!(!engine.has_composition());
    }

    #[test]
    fn separator_with_empty_composition_passes_through() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert_eq!(engine.feed_char(' '), Step::PassThrough);
        assert_eq!(engine.feed_char('.'), Step::PassThrough);
    }

    #[test]
    fn backspace_retracts_keys_then_releases() {
        let mut engine = Engine::new(Mode::Phonetic);
        engine.feed_char('k');
        engine.feed_char('a');
        assert_eq!(engine.backspace(), Step::Compose("ක්".into()));
        assert_eq!(engine.backspace(), Step::Commit(String::new()));
        assert!(!engine.has_composition());
        assert_eq!(engine.backspace(), Step::PassThrough);
    }

    #[test]
    fn flush_commits_open_composition() {
        let mut engine = Engine::new(Mode::Phonetic);
        engine.feed_char('k');
        engine.feed_char('a');
        assert_eq!(engine.flush(), Step::Commit("ක".into()));
        assert_eq!(engine.flush(), Step::Consume);
    }

    #[test]
    fn unwired_modes_pass_everything_through() {
        for mode in [Mode::LegacyKeymap, Mode::Transcode] {
            let mut engine = Engine::new(mode);
            assert_eq!(engine.feed_char('a'), Step::PassThrough);
            assert_eq!(engine.backspace(), Step::PassThrough);
        }
    }

    #[test]
    fn legacy_output_is_the_table_applied_to_the_unicode_word() {
        let mut unicode = Engine::new(Mode::Phonetic);
        for ch in "pota".chars() {
            unicode.feed_char(ch);
        }
        let word = match unicode.flush() {
            Step::Commit(word) => word,
            other => panic!("a composition commits, got {other:?}"),
        };

        let mut legacy = Engine::new(Mode::LegacyOutput);
        for ch in "pota".chars() {
            legacy.feed_char(ch);
        }
        assert_eq!(
            legacy.flush(),
            Step::Commit(sinhala_tables::legacy_abhaya::to_legacy(&word))
        );
    }

    #[test]
    fn legacy_output_keeps_the_separator_and_leaves_no_unicode() {
        let mut legacy = Engine::new(Mode::LegacyOutput);
        for ch in "pota".chars() {
            legacy.feed_char(ch);
        }
        match legacy.feed_char(' ') {
            Step::Commit(text) => {
                assert!(text.ends_with(' '), "separator survives: {text:?}");
                assert!(
                    text.chars()
                        .all(|ch| !('\u{0D80}'..='\u{0DFF}').contains(&ch)),
                    "no Unicode Sinhala is left: {text:?}"
                );
            }
            other => panic!("a separator commits, got {other:?}"),
        }
    }

    #[test]
    fn mode_indices_round_trip() {
        for mode in [
            Mode::Phonetic,
            Mode::LegacyKeymap,
            Mode::LegacyOutput,
            Mode::Transcode,
        ] {
            assert_eq!(Mode::from_index(mode.index()), Some(mode));
        }
        assert_eq!(Mode::from_index(9), None);
    }
}
