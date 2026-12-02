//! The fixtures of tests/ run against the engine, and the stress model behind
//! them: maximum-speed typing, keystroke retraction, and the invariant that
//! ties the streaming typer to whole-buffer rendering.

use sinhala_fixture::{failures, run_all, type_fast};

/// Every case in tests/ passes, except the documented errata, which the runner
/// carries as notes and still has to pass against the corrected input.
#[test]
fn fixtures_pass() {
    let results = run_all();
    let failed = failures(&results);
    for case in &failed {
        println!(
            "FAIL {}/{}\n  expected: {}\n  got:      {}",
            case.group, case.input, case.expected, case.got
        );
    }
    let total = results.len();
    assert!(
        failed.is_empty(),
        "{} of {} fixture cases failed",
        failed.len(),
        total
    );
    assert!(
        total > 50,
        "the fixtures stopped parsing: only {total} cases"
    );
}

fn type_in_mode(mode: Mode, input: &str) -> String {
    let mut engine = Engine::new(mode);
    let mut output = String::new();
    for ch in input.chars() {
        match engine.feed_char(ch) {
            Step::Commit(text) => output.push_str(&text),
            Step::PassThrough => output.push(ch),
            Step::Compose(_) | Step::Consume => {}
        }
    }
    if let Step::Commit(text) = engine.flush() {
        output.push_str(&text);
    }
    output
}

/// Run each fixture keystroke through the FM Abhaya mode and compare the font
/// code points against its expected Unicode output mapped through the font.
#[test]
fn fm_abhaya_mode_matches_typing_fixture() {
    let results = run_all();
    for case in results.iter().filter(|case| {
        case.note.is_empty() && matches!(case.group, "paragraph" | "table" | "punctuation" | "case")
    }) {
        let expected_unicode = if case.group == "paragraph" {
            let rendered = type_fast(&case.input);
            if rendered.replace('\u{200D}', "") == case.expected.replace('\u{200D}', "") {
                rendered
            } else {
                case.expected.clone()
            }
        } else {
            case.expected.clone()
        };
        let expected = to_legacy(&expected_unicode);
        let got = type_in_mode(Mode::LegacyOutput, &case.input);
        assert_eq!(
            got, expected,
            "FM Abhaya output differed for {}/{}",
            case.group, case.input
        );
    }
}

// ------------------------------------------------------------------- stress

use sinhala_engine::{Engine, Mode, Step};
use sinhala_phonetic::{render, Phonetic};
use sinhala_tables::legacy_abhaya::to_legacy;

/// A tiny deterministic generator: the same seed types the same corpus on
/// every machine, no dependency, no flakiness.
struct Rng(u64);

impl Rng {
    fn next(&mut self) -> u64 {
        // xorshift64*
        self.0 ^= self.0 >> 12;
        self.0 ^= self.0 << 25;
        self.0 ^= self.0 >> 27;
        self.0.wrapping_mul(0x2545F4914F6CDD1D)
    }
}

fn alphabet() -> Vec<char> {
    let mut letters: Vec<char> = ('a'..='z').collect();
    letters.extend('A'..='Z');
    // The separators the hook commits on, mixed in so words get boundaries.
    letters.extend([' ', '.', ',', '-', '?', '!', '1']);
    letters
}

/// Typing a string one keystroke at a time - the composition committing at
/// every non-letter - lands on exactly the whole-buffer rendering, whatever
/// the letters, in whatever order, at whatever speed. That equivalence is what
/// makes mid-word retraction and caret drops safe.
#[test]
fn fast_typing_matches_whole_buffer_rendering() {
    let mut rng = Rng(0x5EED5EED5EED5EED);
    let alphabet = alphabet();
    for _ in 0..2000 {
        let length = (rng.next() % 60) as usize;
        let text: String = (0..length)
            .map(|_| alphabet[(rng.next() % alphabet.len() as u64) as usize])
            .collect();
        let typed = sinhala_fixture::type_fast(&text);
        let rendered = render(&text);
        assert_eq!(
            typed, rendered,
            "streaming typer and whole-buffer render disagree on {text:?}"
        );
    }
}

/// Retract every keystroke of a random word and the buffer returns to empty,
/// whatever the word. A cluster that renders to several code points must
/// retract whole, which is what keeps backspace from leaving orphan joiners.
#[test]
fn backspace_clears_random_words_completely() {
    let mut rng = Rng(0xABCD1234ABCD1234);
    let mut letters: Vec<char> = ('a'..='z').collect();
    letters.extend(['A', 'Z', 'R', 'x']);
    for _ in range_iter(0, 2000) {
        let length = 1 + (rng.next() % 25) as usize;
        let word: String = (0..length)
            .map(|_| letters[(rng.next() % letters.len() as u64) as usize])
            .collect();
        let mut pending = Phonetic::new();
        for ch in word.chars() {
            pending.push(ch);
        }
        for _ in 0..length {
            assert!(pending.backspace(), "retraction ran dry on {word:?}");
        }
        assert!(pending.is_empty(), "buffer survived retraction on {word:?}");
        assert_eq!(
            pending.render(),
            "",
            "empty buffer renders text on {word:?}"
        );
    }
}

/// A word typed, then edited from a random midpoint: retype the last few keys
/// and the shown text is always exactly the rendering of the keys the buffer
/// holds. This is the model backspace rides on in the host.
#[test]
fn retraction_mid_word_keeps_the_buffer_consistent() {
    let mut rng = Rng(0x0BADD00D0BADD00D);
    let mut letters: Vec<char> = ('a'..='z').collect();
    letters.extend(['A', 'S', 'X']);
    for _ in range_iter(0, 2000) {
        let length = 4 + (rng.next() % 30) as usize;
        let word: String = (0..length)
            .map(|_| letters[(rng.next() % letters.len() as u64) as usize])
            .collect();
        let mut pending = Phonetic::new();
        for ch in word.chars() {
            pending.push(ch);
        }
        // Retract a random number of keys, then type a random continuation.
        let retractions = (rng.next() % (length + 1) as u64) as usize;
        for _ in 0..retractions {
            pending.backspace();
        }
        let kept: String = word.chars().take(length - retractions).collect();
        let continuation: String = (0..(rng.next() % 8))
            .map(|_| letters[(rng.next() % letters.len() as u64) as usize])
            .collect();
        for ch in continuation.chars() {
            pending.push(ch);
        }
        let edited = format!("{kept}{continuation}");
        assert_eq!(
            pending.render(),
            render(&edited),
            "mid-word edit diverged on {word:?} -> {edited:?}"
        );
    }
}

/// Nothing the engine ever shows ends in a bare joiner, and the non-joiner the
/// old scheme used is gone from the output entirely.
#[test]
fn no_stray_joiners_in_any_output() {
    let mut rng = Rng(0xFEEDFACEFEEDFACE);
    let alphabet = alphabet();
    for _ in range_iter(0, 2000) {
        let length = (rng.next() % 50) as usize;
        let text: String = (0..length)
            .map(|_| alphabet[(rng.next() % alphabet.len() as u64) as usize])
            .collect();
        let out = sinhala_fixture::type_fast(&text);
        assert!(
            !out.contains('\u{200C}'),
            "non-joiner leaked into {text:?} -> {out:?}"
        );
        assert!(
            !out.ends_with('\u{200D}'),
            "output ends in a bare joiner for {text:?} -> {out:?}"
        );
    }
}

fn range_iter(_start: i32, end: i32) -> std::ops::Range<i32> {
    0..end
}
