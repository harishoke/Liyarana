//! Streaming Singlish to Sinhala Unicode transliteration.
//!
//! The buffer holds the raw ASCII the user has typed for the current
//! composition, not the rendered output. Rendering is a pure function of that
//! buffer, so every keystroke re-renders from scratch: a letter that arrives
//! after an ambiguous one (`t` alone is ට, `th` is ත) corrects itself, and
//! backspace retracts the last typed key rather than trying to unpick a
//! grapheme cluster.

use sinhala_tables::{
    longest_match, KeyEntry, CONSONANTS, HAL, INDEPENDENT_VOWELS, MARKS, VOWEL_SIGNS, ZWNJ,
};

/// රකාරාංශය: ක + ් + ZWJ + ර, as in ක්‍ර.
const RAKARANSAYA: &str = "\u{0DCA}\u{200D}\u{0DBB}";

/// යංශය: ක + ් + ZWJ + ය, as in ක්‍ය.
const YANSAYA: &str = "\u{0DCA}\u{200D}\u{0DBA}";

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

/// Rakaransaya and yansaya, recognised only when a vowel sign follows.
///
/// Without the vowel, `kr` is ක් + ර and not a conjunct, so the lookahead keeps
/// the plain consonant reading.
fn conjunct<'a>(src: &[char]) -> Option<Conjunct<'a>> {
    let glyph = match src.first()? {
        'r' => RAKARANSAYA,
        'y' => YANSAYA,
        _ => return None,
    };
    let (sign, sign_len) = longest_match(VOWEL_SIGNS, &src[1..])?;
    Some((glyph, 1, sign, sign_len))
}

/// Transliterate a run of keystrokes into Sinhala.
///
/// Characters that cannot start a key are emitted unchanged, which keeps
/// digits, spaces and punctuation intact mid-composition.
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
            } else if let Some((glyph, glyph_len, sign, sign_len)) = conjunct(after) {
                out.push_str(glyph);
                out.push_str(sign.out);
                i += glyph_len + sign_len;
            } else {
                out.push(HAL);
                // The al-lakuna before another consonant must be followed by a
                // zero width non-joiner: Uniscribe otherwise clusters the dead
                // consonant with the next one, the caret cannot be placed
                // between the letters, and a click inside the pair corrupts
                // the word when typing continues from mid-cluster. The
                // non-joiner changes nothing on screen.
                if longest_match(CONSONANTS, after).is_some() {
                    out.push(ZWNJ);
                }
            }
            continue;
        }

        if let Some((vowel, len)) = longest_match(INDEPENDENT_VOWELS, rest) {
            out.push_str(vowel.out);
            i += len;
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
