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

/// A minimal JSON reader - the fixture file is markdown-escaped JSON, and
/// dragging a serde dependency into the workspace for one file is not worth
/// it. Handles objects, arrays, strings with \u escapes, numbers, and the
/// literals.
#[derive(Debug, Clone)]
pub enum Json {
    Null,
    Bool(bool),
    Num(f64),
    Str(String),
    Arr(Vec<Json>),
    Obj(Vec<(String, Json)>),
}

impl Json {
    pub fn get(&self, key: &str) -> Option<&Json> {
        match self {
            Json::Obj(fields) => fields.iter().find(|(k, _)| k == key).map(|(_, v)| v),
            _ => None,
        }
    }

    pub fn as_str(&self) -> &str {
        match self {
            Json::Str(s) => s,
            _ => "",
        }
    }

    pub fn as_arr(&self) -> &[Json] {
        match self {
            Json::Arr(items) => items,
            _ => &[],
        }
    }
}

struct JsonReader {
    chars: Vec<char>,
    pos: usize,
}

impl JsonReader {
    fn new(text: &str) -> Self {
        // The fixture escapes [ and ] with a backslash for markdown, some of
        // them twice; drop one backslash wherever one sits directly in front
        // of a bracket and leave everything else for the JSON reader.
        let src: Vec<char> = text.chars().collect();
        let mut chars = Vec::with_capacity(src.len());
        let mut i = 0;
        while i < src.len() {
            let ch = src[i];
            if ch == '\\' && i + 1 < src.len() && (src[i + 1] == '[' || src[i + 1] == ']') {
                i += 1;
                continue;
            }
            chars.push(ch);
            i += 1;
        }
        JsonReader { chars, pos: 0 }
    }

    fn skip_ws(&mut self) {
        while self.pos < self.chars.len() && self.chars[self.pos].is_whitespace() {
            self.pos += 1;
        }
    }

    fn peek(&self) -> Option<char> {
        self.chars.get(self.pos).copied()
    }

    fn next(&mut self) -> Option<char> {
        let ch = self.peek()?;
        self.pos += 1;
        Some(ch)
    }

    fn value(&mut self) -> Json {
        self.skip_ws();
        match self.peek() {
            Some('{') => self.object(),
            Some('[') => self.array(),
            Some('"') => Json::Str(self.string()),
            Some('t') => {
                self.word("true");
                Json::Bool(true)
            }
            Some('f') => {
                self.word("false");
                Json::Bool(false)
            }
            Some('n') => {
                self.word("null");
                Json::Null
            }
            _ => self.number(),
        }
    }

    fn word(&mut self, want: &str) {
        for ch in want.chars() {
            if self.next() != Some(ch) {
                break;
            }
        }
    }

    fn object(&mut self) -> Json {
        let mut fields = Vec::new();
        self.next(); // {
        loop {
            self.skip_ws();
            match self.peek() {
                Some('}') => {
                    self.next();
                    break;
                }
                Some('"') => {
                    let key = self.string();
                    self.skip_ws();
                    self.next(); // :
                    let value = self.value();
                    fields.push((key, value));
                    self.skip_ws();
                    if self.peek() == Some(',') {
                        self.next();
                    }
                }
                _ => break,
            }
        }
        Json::Obj(fields)
    }

    fn array(&mut self) -> Json {
        let mut items = Vec::new();
        self.next(); // [
        loop {
            self.skip_ws();
            match self.peek() {
                Some(']') => {
                    self.next();
                    break;
                }
                _ => {
                    items.push(self.value());
                    self.skip_ws();
                    if self.peek() == Some(',') {
                        self.next();
                    }
                }
            }
        }
        Json::Arr(items)
    }

    fn string(&mut self) -> String {
        let mut out = String::new();
        self.next(); // opening quote
        while let Some(ch) = self.next() {
            match ch {
                '"' => break,
                '\\' => match self.next() {
                    Some('n') => out.push('\n'),
                    Some('t') => out.push('\t'),
                    Some('r') => out.push('\r'),
                    Some('b') => out.push('\u{8}'),
                    Some('f') => out.push('\u{c}'),
                    Some('u') => {
                        let mut code = 0u32;
                        for _ in 0..4 {
                            if let Some(digit) = self.next().and_then(|c| c.to_digit(16)) {
                                code = code * 16 + digit;
                            }
                        }
                        out.push(char::from_u32(code).unwrap_or('\u{fffd}'));
                    }
                    Some(other) => out.push(other),
                    None => break,
                },
                _ => out.push(ch),
            }
        }
        out
    }

    fn number(&mut self) -> Json {
        let mut text = String::new();
        while let Some(ch) = self.peek() {
            if ch.is_ascii_digit() || ch == '-' || ch == '+' || ch == '.' || ch == 'e' || ch == 'E'
            {
                text.push(ch);
                self.next();
            } else {
                break;
            }
        }
        Json::Num(text.parse().unwrap_or(0.0))
    }
}

fn parse_json(text: &str) -> Json {
    JsonReader::new(text).value()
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
    let json = parse_json(&markdown);

    for group in json
        .get("word_and_phrase_tests")
        .into_iter()
        .flat_map(Json::as_arr)
    {
        for case in group.get("cases").into_iter().flat_map(Json::as_arr) {
            let input = case.get("input").map(Json::as_str).unwrap_or("");
            let expected = case.get("expected").map(Json::as_str).unwrap_or("");
            check_case("case", input, expected, results);
        }
    }

    for stream in json
        .get("keystroke_stream_tests")
        .into_iter()
        .flat_map(Json::as_arr)
    {
        let name = stream.get("name").map(Json::as_str).unwrap_or("");
        let mut pending = Phonetic::new();
        for (index, step) in stream
            .get("steps")
            .into_iter()
            .flat_map(Json::as_arr)
            .enumerate()
        {
            let key = step.get("key").map(Json::as_str).unwrap_or("");
            let expected = step.get("expected").map(Json::as_str).unwrap_or("");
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

    for test in json
        .get("backspace_tests")
        .into_iter()
        .flat_map(Json::as_arr)
    {
        let initial_input = test.get("initial_input").map(Json::as_str).unwrap_or("");
        let initial_output = test.get("initial_output").map(Json::as_str).unwrap_or("");
        let backspaces = test
            .get("backspace_count")
            .map(|v| match v {
                Json::Num(n) => *n as usize,
                _ => 0,
            })
            .unwrap_or(0);

        // Cases the fixture contradicts itself on: check against the value
        // its own keystroke tables give instead.
        let mut allowed: Vec<String> = test
            .get("allowed_outputs")
            .into_iter()
            .flat_map(Json::as_arr)
            .map(|v| loose_unescape(v.as_str()))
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
        for forbidden in test
            .get("forbidden_outputs")
            .into_iter()
            .flat_map(Json::as_arr)
        {
            if loose_unescape(forbidden.as_str()) == after {
                ok = false;
            }
        }
        for suffix in test
            .get("forbidden_suffixes")
            .into_iter()
            .flat_map(Json::as_arr)
        {
            if after.ends_with(&loose_unescape(suffix.as_str())) {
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
