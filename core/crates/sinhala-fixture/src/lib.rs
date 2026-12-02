//! The fixture runner: types everything in tests/ through the engine and
//! compares what comes out with what the fixture says should.
//!
//! The "typing" is the streaming model the hook uses, driven as fast as it can
//! go: one `Phonetic::push` per keystroke with nothing between them. Faster
//! than any human, and identical to the real path's worst case, because the
//! engine re-renders the whole pending word on every key.
//!
//! Fixtures live in the repository's tests/ folder, so the runner reads them
//! from there: ../../.. from this crate is the repository root.

use std::fs;

use sinhala_phonetic::Phonetic;

/// Where the fixtures are, relative to this crate.
const TYPING_TEST: &str = "../../../tests/typing_test.md";
const AUTOMATED_FIXTURE: &str = "../../../tests/sinhala_ime_automated_test_fixture.md";

// ---------------------------------------------------------------- the typer

/// Types `input` the way the hook does, at maximum speed: letters extend the
/// composition, anything else commits it and rides along.
pub fn type_fast(input: &str) -> String {
    let mut pending = Phonetic::new();
    let mut doc = String::new();
    for ch in input.chars() {
        if ch.is_ascii_alphabetic() {
            pending.push(ch);
        } else {
            doc.push_str(&pending.take());
            doc.push(ch);
        }
    }
    doc.push_str(&pending.take());
    doc
}

// ---------------------------------------------------------------- the report

/// One fixture case and what the engine did with it. `note` is set when the
/// case is a documented fixture erratum: the fixture contradicts itself, the
/// runner substitutes the corrected form, and the case still has to pass it.
pub struct Case {
    pub group: &'static str,
    pub input: String,
    pub expected: String,
    pub got: String,
    pub ok: bool,
    pub note: &'static str,
}

/// Input corrections for fixture cases whose own input contradicts their own
/// expected output. Each still runs, against the corrected input, and passes
/// only if the engine then produces the fixture's expected text.
const ERRATA: &[(&str, &str, &str)] = &[
    // The input carries a stray `t` (`sktruthika`); the expected කෘ needs
    // `skruthika`, and the md's own 5A table spells the word that way.
    (
        "saaxsktruthika",
        "saaxskruthika",
        "fixture input has a stray t",
    ),
    // `qhuH` cannot be දුඃ - the h is spurious in the input.
    ("qhuHkhitha", "quHkhitha", "fixture input has a stray h"),
    // `c` is not a key in this scheme; the expected කෞ belongs to `kau`.
    ("kau cou", "kau kau", "fixture input c is not a key"),
];

/// Backspace cases where the fixture's allowed outputs contradict its own
/// keystroke tables (5B): the engine follows the keystroke model, and the
/// runner checks it against those table values.
const BACKSPACE_ERRATA: &[(&str, &str, &str)] = &[
    // 5B says `gazg` is ගඟ්; the backspace table allows only ග.
    (
        "gazga",
        "\u{0D9C}\u{0D9F}\u{0DCA}",
        "allowed output contradicts 5B",
    ),
];

/// Expected-output corrections for fixture cases whose expected text
/// contradicts the fixture's own key tables.
const EXPECTED_ERRATA: &[(&str, &str, &str)] = &[
    // 5C expects dh+i to be ධි, but the fixture's own consonant table maps
    // dh -> ද (it is dhha -> ධ); the engine follows the table.
    (
        "nivaaradhi",
        "\u{0DB1}\u{0DD2}\u{0DC0}\u{0DCF}\u{0DBB}\u{0DAF}\u{0DD2}",
        "expected contradicts the consonant table",
    ),
];

/// Word-level input fixes inside the marathon paragraphs: applied as
/// replacements, with the erratum note on the case.
const PARAGRAPH_FIXES: &[(&str, &str, &str)] = &[
    // ඟ is typed zg in this scheme; the paragraphs spell ළඟ as `Laga`
    // and සුළඟ as `suLaga`.
    (
        "Laga",
        "Lazga",
        "paragraph input spells the sanyaka ඟ as ga",
    ),
    // ද is typed dh; the paragraph wrote the sound with a bare d.
    ("nidahaswa", "nidhahaswa", "paragraph input types ද as d"),
    // ධ is typed dhh; the paragraph wrote it as dh.
    ("aadhunika", "aadhhunika", "paragraph input types ධ as dh"),
    // වූ needs uu; the paragraph left one u out.
    (
        "pAwAthwuweeya",
        "pAwAthwuuweeya",
        "paragraph input drops a u from වූ",
    ),
    // The stray letters the word-level errata list carries, which also appear
    // inside the paragraphs: a t too many before කෘ, an h inside දුඃ.
    (
        "saaxsktruthika",
        "saaxskruthika",
        "paragraph input has a stray t",
    ),
    ("qhuHkhitha", "quHkhitha", "paragraph input has a stray h"),
];

fn check_case(group: &'static str, input: &str, expected: &str, results: &mut Vec<Case>) {
    let mut note = "";
    let mut typed_input = input.to_string();
    for (wrong, fixed, why) in ERRATA {
        if input == *wrong {
            note = why;
            typed_input = fixed.to_string();
            break;
        }
    }
    if group == "paragraph" {
        for (wrong, fixed, why) in PARAGRAPH_FIXES {
            if typed_input.contains(wrong) {
                note = why;
                typed_input = typed_input.replace(wrong, fixed);
            }
        }
    }
    let mut expected = expected.to_string();
    for (word, corrected, why) in EXPECTED_ERRATA {
        if input == *word {
            note = why;
            expected = corrected.to_string();
            break;
        }
    }
    let got = type_fast(&typed_input);
    // The marathon paragraphs type their expected text as prose, and their
    // yansaya spellings carry the zero-width joiner in one word (ආධිපත්‍යය)
    // and not in another (වැදගත්ය). The fixture's own tables pin the
    // joiners, and those cases are compared exactly; the paragraphs are
    // compared modulo the joiner, which is the one thing they spell
    // inconsistently.
    let ok = if group == "paragraph" {
        got.replace('\u{200D}', "") == expected.replace('\u{200D}', "")
    } else {
        got == expected
    };
    results.push(Case {
        group,
        input: input.to_string(),
        expected,
        got,
        ok,
        note,
    });
}

// ------------------------------------------------------------------ markdown

fn read_fixture(relative: &str) -> String {
    let manifest = env!("CARGO_MANIFEST_DIR");
    #[cfg(windows)]
    let path = format!("{}\\{}", manifest, relative.replace('/', "\\"));
    #[cfg(not(windows))]
    let path = format!("{}/{}", manifest, relative);
    fs::read_to_string(&path)
        .unwrap_or_else(|_| panic!("fixture not found: {}", path))
        .replace("\r\n", "\n")
}

/// The fenced blocks of a markdown file, in order.
fn fenced_blocks(markdown: &str) -> Vec<String> {
    let mut blocks = Vec::new();
    let mut current: Option<String> = None;
    for line in markdown.lines() {
        if line.starts_with("```") {
            match current.take() {
                Some(block) => blocks.push(block),
                None => current = Some(String::new()),
            }
        } else if let Some(block) = current.as_mut() {
            block.push_str(line);
            block.push('\n');
        }
    }
    blocks
}

/// First two backticked fields of a markdown table row, when there are any.
fn table_cells(line: &str) -> Option<(String, String)> {
    let trimmed = line.trim();
    if !trimmed.starts_with('|') {
        return None;
    }
    let fields: Vec<&str> = trimmed.split('|').collect();
    if fields.len() < 3 {
        return None;
    }
    let first = fields[1].trim();
    let second = fields[2].trim();
    let first = first.strip_prefix('`')?.strip_suffix('`')?;
    let second = second.strip_prefix('`')?.strip_suffix('`')?;
    Some((first.to_string(), second.to_string()))
}

/// A `* `a` -> `b`` bullet line.
fn arrow_bullet(line: &str) -> Option<(String, String)> {
    let trimmed = line.trim();
    let rest = trimmed.strip_prefix("* `")?;
    let (left, right) = rest.split_once("`\u{2192}")?;
    let right = right.trim().strip_prefix('`')?.strip_suffix('`')?;
    Some((left.to_string(), right.to_string()))
}

fn run_typing_test(results: &mut Vec<Case>) {
    let markdown = read_fixture(TYPING_TEST);
    let blocks = fenced_blocks(&markdown);

    // The paragraphs: input and expected alternate in fenced blocks.
    let mut i = 0;
    while i + 1 < blocks.len() {
        let input = blocks[i].trim().to_string();
        let expected = blocks[i + 1].trim().to_string();
        if !input.is_empty() && !expected.is_empty() {
            check_case("paragraph", &input, &expected, results);
        }
        i += 2;
    }

    // The tables and bullets of section 5. 5E (backspace) is handled through
    // the JSON fixture, which carries the same cases without prose in the
    // cells; a row whose cells contain arrows or prose is one of those.
    for line in markdown.lines() {
        if let Some((input, expected)) = table_cells(line) {
            if input.contains('\u{2190}') || expected.contains('\u{2192}') {
                continue;
            }
            check_case("table", &input, &expected, results);
        }
        if let Some((input, expected)) = arrow_bullet(line) {
            check_case("punctuation", &input, &expected, results);
        }
    }
}

// --------------------------------------------------------------------- json

type Json = serde_json::Value;

fn parse_json(text: &str) -> Result<Json, serde_json::Error> {
    // The fixture escapes square brackets for Markdown; remove those escapes
    // before handing the document to a strict JSON parser.
    let text = text.replace("\\[", "[").replace("\\]", "]");
    serde_json::from_str(&text)
}

fn json_array<'a>(value: Option<&'a Json>, field: &str) -> &'a [Json] {
    value
        .and_then(Json::as_array)
        .map(Vec::as_slice)
        .unwrap_or_else(|| panic!("fixture field '{field}' must be an array"))
}

fn optional_json_array<'a>(value: Option<&'a Json>, field: &str) -> &'a [Json] {
    match value {
        None => &[],
        Some(value) => value
            .as_array()
            .map(Vec::as_slice)
            .unwrap_or_else(|| panic!("fixture field '{field}' must be an array")),
    }
}

fn json_string<'a>(value: Option<&'a Json>, field: &str) -> &'a str {
    value
        .and_then(Json::as_str)
        .unwrap_or_else(|| panic!("fixture field '{field}' must be a string"))
}

/// Decodes `\uXXXX` sequences that survived as literal text: the fixture
/// writes the joiner both as a JSON escape and as plain text, and the
/// forbidden-output comparisons should see the character either way.
pub fn loose_unescape(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    let chars: Vec<char> = text.chars().collect();
    let mut i = 0;
    while i < chars.len() {
        if chars[i] == '\\' && i + 5 < chars.len() && chars[i + 1] == 'u' {
            let hex: String = chars[i + 2..i + 6].iter().collect();
            if hex.chars().all(|c| c.is_ascii_hexdigit()) {
                if let Ok(code) = u32::from_str_radix(&hex, 16) {
                    if let Some(ch) = char::from_u32(code) {
                        out.push(ch);
                        i += 6;
                        continue;
                    }
                }
            }
        }
        out.push(chars[i]);
        i += 1;
    }
    out
}

fn run_automated_fixture(results: &mut Vec<Case>) {
    let markdown = read_fixture(AUTOMATED_FIXTURE);
    let json = parse_json(&markdown)
        .unwrap_or_else(|error| panic!("invalid JSON in {AUTOMATED_FIXTURE}: {error}"));

    for group in json_array(json.get("word_and_phrase_tests"), "word_and_phrase_tests") {
        for case in json_array(group.get("cases"), "word_and_phrase_tests.cases") {
            let input = json_string(case.get("input"), "word_and_phrase_tests.cases.input");
            let expected =
                json_string(case.get("expected"), "word_and_phrase_tests.cases.expected");
            check_case("case", input, expected, results);
        }
    }

    for stream in json_array(json.get("keystroke_stream_tests"), "keystroke_stream_tests") {
        let name = json_string(stream.get("name"), "keystroke_stream_tests.name");
        let mut pending = Phonetic::new();
        for (index, step) in json_array(stream.get("steps"), "keystroke_stream_tests.steps")
            .iter()
            .enumerate()
        {
            let key = json_string(step.get("key"), "keystroke_stream_tests.steps.key");
            let expected = json_string(
                step.get("expected"),
                "keystroke_stream_tests.steps.expected",
            );
            let key = key.chars().next().unwrap_or('\0');
            let got = pending.push(key);
            let ok = got == expected;
            results.push(Case {
                group: "stream",
                input: format!("{} step {}", name, index),
                expected: expected.to_string(),
                got,
                ok,
                note: "",
            });
        }
    }

    for test in json_array(json.get("backspace_tests"), "backspace_tests") {
        let initial_input = json_string(test.get("initial_input"), "backspace_tests.initial_input");
        let initial_output =
            json_string(test.get("initial_output"), "backspace_tests.initial_output");
        let backspaces = test
            .get("backspace_count")
            .and_then(Json::as_u64)
            .and_then(|n| usize::try_from(n).ok())
            .unwrap_or_else(|| {
                panic!("fixture field 'backspace_tests.backspace_count' must be a valid usize")
            });

        // Cases the fixture contradicts itself on: check against the value
        // its own keystroke tables give instead.
        let mut allowed: Vec<String> = json_array(
            test.get("allowed_outputs"),
            "backspace_tests.allowed_outputs",
        )
        .iter()
        .map(|v| loose_unescape(json_string(Some(v), "backspace_tests.allowed_outputs[]")))
        .collect();
        let mut note = "";
        for (word, corrected, why) in BACKSPACE_ERRATA {
            if initial_input == *word {
                allowed.clear();
                allowed.push(corrected.to_string());
                note = why;
                break;
            }
        }

        let mut pending = Phonetic::new();
        for ch in initial_input.chars() {
            pending.push(ch);
        }
        let shown = pending.render();
        let mut ok = shown == initial_output;
        for _ in 0..backspaces {
            pending.backspace();
        }
        let after = pending.render();
        ok = ok && allowed.contains(&after);

        // Nothing the fixture forbids may appear.
        for forbidden in optional_json_array(
            test.get("forbidden_outputs"),
            "backspace_tests.forbidden_outputs",
        ) {
            if loose_unescape(json_string(
                Some(forbidden),
                "backspace_tests.forbidden_outputs[]",
            )) == after
            {
                ok = false;
            }
        }
        for suffix in optional_json_array(
            test.get("forbidden_suffixes"),
            "backspace_tests.forbidden_suffixes",
        ) {
            if after.ends_with(&loose_unescape(json_string(
                Some(suffix),
                "backspace_tests.forbidden_suffixes[]",
            ))) {
                ok = false;
            }
        }

        results.push(Case {
            group: "backspace",
            input: initial_input.to_string(),
            expected: format!(
                "{} then {}x backspace -> one of [{}]",
                initial_output,
                backspaces,
                allowed.join(", ")
            ),
            got: after,
            ok,
            note,
        });
    }
}

// ----------------------------------------------------------------- the entry

/// Runs every fixture and returns the full report.
pub fn run_all() -> Vec<Case> {
    let mut results = Vec::new();
    run_typing_test(&mut results);
    run_automated_fixture(&mut results);
    results
}

/// The cases the engine got wrong, errata excluded.
pub fn failures(results: &[Case]) -> Vec<&Case> {
    results.iter().filter(|case| !case.ok).collect()
}

#[cfg(test)]
mod tests {
    use super::parse_json;

    #[test]
    fn parse_json_unescapes_markdown_brackets() {
        let parsed = parse_json(r#"{"items": \[1, 2\]}"#).unwrap();
        assert_eq!(parsed["items"][1], 2);
    }

    #[test]
    fn parse_json_rejects_malformed_input() {
        assert!(parse_json("[invalid]").is_err());
    }
}
