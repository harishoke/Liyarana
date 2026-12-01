//! Streaming Singlish to Sinhala Unicode transliteration.
//!
//! The buffer holds the raw ASCII the user has typed for the current
//! composition, not the rendered output. Rendering is a pure function of that
//! buffer, so every keystroke re-renders from scratch: a letter that arrives
//! after an ambiguous one (`t` alone is ට, `th` is ත) corrects itself, and
//! backspace retracts the last typed key rather than trying to unpick a
//! grapheme cluster.

use sinhala_tables::{
    longest_match, pending_prefix_len, KeyEntry, CONSONANTS, HAL, INDEPENDENT_VOWELS, MARKS,
    VOWEL_SIGNS,
};

/// රකාරාංශය: ක + ් + ZWJ + ර, as in ක්‍ර.
const RAKARANSAYA: &str = "\u{0DCA}\u{200D}\u{0DBB}";

/// යංශය: ක + ් + ZWJ + ය, as in ක්‍ය.
const YANSAYA: &str = "\u{0DCA}\u{200D}\u{0DBA}";

/// The inherent vowel: a sign entry with an empty output, for conjuncts that
/// stand without a typed vowel (`kr` is ක්‍ර with the inherent a).
const INHERENT: KeyEntry = KeyEntry { key: "a", out: "" };

/// Pending ASCII for one composition.
#[derive(Debug, Default, Clone)]
pub struct Phonetic {
    pending: String,
}

impl Phonetic {
    pub fn new() -> Self {
        Self::default()
    }

    /// Raw keystrokes held for the current composition.
    pub fn pending(&self) -> &str {
        &self.pending
    }

    pub fn is_empty(&self) -> bool {
        self.pending.is_empty()
    }

    /// Append a keystroke and return the re-rendered composition.
    pub fn push(&mut self, ch: char) -> String {
        self.pending.push(ch);
        render(&self.pending)
    }

    /// Drop the last keystroke. Returns false when there was nothing to drop.
    pub fn backspace(&mut self) -> bool {
        self.pending.pop().is_some()
    }

    /// Render the composition, then clear the buffer.
    pub fn take(&mut self) -> String {
        let out = render(&self.pending);
        self.pending.clear();
        out
    }

    /// Render the current composition.
    pub fn render(&self) -> String {
        render(&self.pending)
    }

    pub fn clear(&mut self) {
        self.pending.clear();
    }
}

/// A consonant followed by a conjunct consonant and the vowel that follows it.
type Conjunct<'a> = (&'a str, usize, &'a KeyEntry, usize);

/// Rakaransaya and yansaya after a dead consonant. A following vowel sign is
/// consumed with the conjunct when there is one (`kri` -> ක්‍රි), and without
/// one the conjunct carries the inherent vowel instead (`kr` -> ක්‍ර, matching
/// the fixture's keystroke evolution).
fn conjunct<'a>(src: &[char]) -> Option<Conjunct<'a>> {
    let glyph = match src.first()? {
        'r' => RAKARANSAYA,
        'y' => YANSAYA,
        _ => return None,
    };
    match longest_match(VOWEL_SIGNS, &src[1..]) {
        Some((sign, sign_len)) => Some((glyph, 1, sign, sign_len)),
        None => Some((glyph, 1, &INHERENT, 0)),
    }
}

/// Transliterate a run of keystrokes into Sinhala.
///
/// Characters that cannot start a key are emitted unchanged, which keeps
/// digits, spaces and punctuation intact mid-composition. A character that
/// could still grow into a key (a lone `z`) is held instead of shown, so a
/// pending sanyaka prefix never surfaces as ASCII.
pub fn render(src: &str) -> String {
    let chars: Vec<char> = src.chars().collect();
    let mut out = String::with_capacity(src.len() * 3);
    let mut i = 0;

    while i < chars.len() {
        let rest = &chars[i..];

        if let Some((mark, len)) = longest_match(MARKS, rest) {
            out.push_str(mark.out);
            i += len;
            continue;
        }

        if let Some((consonant, len)) = longest_match(CONSONANTS, rest) {
            out.push_str(consonant.out);
            i += len;
            let after = &chars[i..];

            // A vowel sign wins over a conjunct reading: `kru` is කෘ, not ක්‍රු.
            if let Some((sign, sign_len)) = longest_match(VOWEL_SIGNS, after) {
                out.push_str(sign.out);
                i += sign_len;
                continue;
            }
            if let Some((glyph, glyph_len, sign, sign_len)) = conjunct(after) {
                out.push_str(glyph);
                out.push_str(sign.out);
                i += glyph_len + sign_len;
                continue;
            }
            // A dead consonant takes al-lakuna - except X, which never does
            // (`kaX` is කඞ in the fixture). The dead r that lands in front
            // of a cluster stays plain too: the fixture's paragraphs spell
            // every repaya as ර් + consonant with no joiner, and that is
            // also how real-world Sinhala text mostly stores it.
            if consonant.key != "X" {
                out.push(HAL);
            }
            continue;
        }

        if let Some((vowel, len)) = longest_match(INDEPENDENT_VOWELS, rest) {
            // Word-start `ai` before a y splits rather than merging: `aiyoo`
            // is අයියෝ, while `ai` alone and `aithihaasika` keep the ඓ.
            let word_start = i == 0 || !chars[i - 1].is_ascii_alphabetic();
            if word_start && vowel.key == "ai" && rest.len() > 2 && rest[2] == 'y' {
                out.push('අ');
                i += 1;
                continue;
            }
            if !word_start {
                // A vowel with no consonant to hold it: Helakuru inserts the
                // glide ය and hangs the sign on it (`aiyoo` -> අයියෝ).
                out.push('ය');
                match VOWEL_SIGNS.iter().find(|entry| entry.key == vowel.key) {
                    Some(sign) => out.push_str(sign.out),
                    None => out.push_str(vowel.out),
                }
                i += len;
                continue;
            }
            out.push_str(vowel.out);
            i += len;
            continue;
        }

        // A key prefix still waiting for its remaining letters holds as
        // nothing, across every table: a lone `z` stays invisible until the
        // letter that picks its sanyaka arrives, and a `c` before a
        // separator gives up and vanishes rather than surfacing as ASCII.
        let hold = [CONSONANTS, MARKS, VOWEL_SIGNS, INDEPENDENT_VOWELS]
            .iter()
            .map(|table| pending_prefix_len(table, rest))
            .max()
            .unwrap_or(0);
        if hold > 0 {
            i += hold;
            continue;
        }

        out.push(chars[i]);
        i += 1;
    }

    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use sinhala_tables::ZWJ;

    #[test]
    fn zero_width_joiner_constants_are_well_formed() {
        assert_eq!(
            RAKARANSAYA,
            format!("{HAL}{ZWJ}\u{0DBB}"),
            "rakaransaya must be virama + ZWJ + ra"
        );
        assert!(YANSAYA.starts_with(&format!("{HAL}{ZWJ}")));
    }
}
