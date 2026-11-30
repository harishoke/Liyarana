//! Mode router for the LiyanaSekara input engine.
//!
//! Holds no Windows types and no UI. The TSF shim feeds keystrokes in and applies
//! the returned [`Step`] to its composition range.

pub mod ffi;

use sinhala_phonetic::Phonetic;

/// Which conversion the engine is running.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Mode {
    /// Singlish keystrokes to Unicode Sinhala.
    Phonetic,
    /// Keys at legacy font positions to Unicode Sinhala. Not wired yet.
    LegacyKeymap,
    /// Singlish keystrokes rendered as legacy font code points. Not wired yet.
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

    /// Whether the mode is implemented. The legacy modes land in P2.
    pub fn is_wired(self) -> bool {
        matches!(self, Mode::Phonetic)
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
        Step::Compose(self.phonetic.push(ch))
    }

    fn terminate(&mut self, ch: char) -> Step {
        if self.phonetic.is_empty() {
            return Step::PassThrough;
        }
        let mut text = self.phonetic.take();
        text.push(ch);
        Step::Commit(text)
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
            Step::Compose(self.phonetic.render())
        }
    }

    /// Commit any open composition. Used on focus loss, mode switch and caret
    /// movement.
    pub fn flush(&mut self) -> Step {
        if self.phonetic.is_empty() {
            Step::Consume
        } else {
            Step::Commit(self.phonetic.take())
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
    fn typing_letters_composes() {
        let mut engine = Engine::new(Mode::Phonetic);
        assert_eq!(engine.feed_char('a'), Step::Compose("අ".into()));
        assert_eq!(engine.feed_char('m'), Step::Compose("අම්".into()));
        // Still unvowelled, so the second ම keeps its al-lakuna, and the
        // non-joiner after it keeps the two letters separate for the caret.
        assert_eq!(engine.feed_char('m'), Step::Compose("අම්\u{200C}ම්".into()));
        assert_eq!(engine.feed_char('a'), Step::Compose("අම්\u{200C}ම".into()));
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
        for mode in [Mode::LegacyKeymap, Mode::LegacyOutput, Mode::Transcode] {
            let mut engine = Engine::new(mode);
            assert_eq!(engine.feed_char('a'), Step::PassThrough);
            assert_eq!(engine.backspace(), Step::PassThrough);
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
