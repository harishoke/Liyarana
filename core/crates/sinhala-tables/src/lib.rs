//! Static key tables for the phonetic input scheme.
//!
//! Keys are ASCII letter sequences; values are Sinhala code points from the
//! U+0D80..U+0DFF block. Consumption is longest-key-first, so `thh` wins over
//! `th` and `th` wins over `t`. Table order does not matter.

pub mod legacy_abhaya;

/// Al-lakuna (U+0DCA), the virama that removes a consonant's inherent vowel.
pub const HAL: char = '\u{0DCA}';

/// Zero width joiner, required for rakaransaya and yansaya conjuncts.
pub const ZWJ: char = '\u{200D}';

/// Zero width non-joiner. A dead consonant before another consonant carries the
/// al-lakuna, and Uniscribe clusters that pair, so the caret cannot be placed
/// between the letters. The non-joiner splits the cluster for the caret without
/// changing the rendering: Sinhala fonts do not join these pairs anyway.
pub const ZWNJ: char = '\u{200C}';

pub struct KeyEntry {
    pub key: &'static str,
    pub out: &'static str,
}

const fn e(key: &'static str, out: &'static str) -> KeyEntry {
    KeyEntry { key, out }
}

/// Consonants in their unvowelled form. A consonant with no following vowel sign
/// takes al-lakuna, so `k` alone is ක් and `ka` is ක.
///
/// The sanyaka letters (ඤ ඟ ඦ ඬ ඳ) are keyed on the letter pair that builds
/// them (`zk`, `zg`, ...), not on the pair plus `a`: the fixture's keystroke
/// streams show `zd` holding `ඬ්` on screen before the vowel arrives, which
/// the three-character form could not do. `X` is the odd one out: it never
/// takes al-lakuna, matching the fixture's `kaX` -> `කඞ`.
pub const CONSONANTS: &[KeyEntry] = &[
    e("k", "ක"),
    e("kh", "ඛ"),
    e("g", "ග"),
    e("gh", "ඝ"),
    e("X", "ඞ"),
    e("ch", "ච"),
    e("chh", "ඡ"),
    e("j", "ජ"),
    e("jh", "ඣ"),
    e("zk", "ඤ"),
    e("zh", "ඥ"),
    e("t", "ට"),
    e("T", "ඨ"),
    e("d", "ඩ"),
    e("D", "ඪ"),
    e("N", "ණ"),
    e("th", "ත"),
    e("thh", "ථ"),
    e("dh", "ද"),
    e("dhh", "ධ"),
    e("q", "ද"),
    e("n", "න"),
    e("p", "ප"),
    e("ph", "ඵ"),
    e("b", "බ"),
    e("bh", "භ"),
    e("m", "ම"),
    e("y", "ය"),
    e("r", "ර"),
    e("l", "ල"),
    e("v", "ව"),
    e("w", "ව"),
    e("s", "ස"),
    e("h", "හ"),
    e("L", "ළ"),
    e("f", "ෆ"),
    e("sh", "ශ"),
    e("Sh", "ෂ"),
    e("S", "ෂ"),
    e("zg", "ඟ"),
    e("zj", "ඦ"),
    e("zd", "ඬ"),
    e("zdh", "ඳ"),
    e("zq", "ඳ"),
    e("B", "ඹ"),
];

/// Vowel signs that attach to the preceding consonant. The empty output for `a`
/// is the inherent vowel and produces no visible sign. `A`, `Aa`/`AA` are the
/// shifted forms of `ae`/`aee`; `ou` is an alternate for `au`; `ruu` is the
/// long gätapilla.
pub const VOWEL_SIGNS: &[KeyEntry] = &[
    e("a", ""),
    e("aa", "ා"),
    e("ae", "ැ"),
    e("aee", "ෑ"),
    e("A", "ැ"),
    e("Aa", "ෑ"),
    e("AA", "ෑ"),
    e("i", "ි"),
    e("ii", "ී"),
    e("u", "ු"),
    e("uu", "ූ"),
    e("ru", "ෘ"),
    e("ruu", "ෲ"),
    e("e", "ෙ"),
    e("ee", "ේ"),
    e("ai", "ෛ"),
    e("o", "ො"),
    e("oo", "ෝ"),
    e("au", "ෞ"),
    e("ou", "ෞ"),
];

/// Vowels that stand on their own, at the start of a syllable.
pub const INDEPENDENT_VOWELS: &[KeyEntry] = &[
    e("a", "අ"),
    e("aa", "ආ"),
    e("ae", "ඇ"),
    e("aee", "ඈ"),
    e("A", "ඇ"),
    e("Aa", "ඈ"),
    e("AA", "ඈ"),
    e("i", "ඉ"),
    e("ii", "ඊ"),
    e("u", "උ"),
    e("uu", "ඌ"),
    e("R", "ඍ"),
    e("Ru", "ඎ"),
    e("e", "එ"),
    e("ee", "ඒ"),
    e("ai", "ඓ"),
    e("o", "ඔ"),
    e("oo", "ඕ"),
    e("au", "ඖ"),
    e("ou", "ඖ"),
];

/// Signs that close a syllable, typed after its vowel: `kax` and `kazn` are
/// both කං, `kaH` is කඃ. The uppercase keys stay clear: `X` is the consonant
/// ඞ and no key begins with `Z`.
pub const MARKS: &[KeyEntry] = &[e("x", "ං"), e("zn", "ං"), e("H", "ඃ")];

fn key_chars(entry: &KeyEntry) -> impl Iterator<Item = char> + '_ {
    entry.key.chars()
}

/// Longest table entry whose key is a prefix of `src`.
pub fn longest_match<'a>(table: &'a [KeyEntry], src: &[char]) -> Option<(&'a KeyEntry, usize)> {
    let mut best: Option<(&KeyEntry, usize)> = None;
    for entry in table {
        let key_len = key_chars(entry).count();
        if key_len == 0 || key_len > src.len() {
            continue;
        }
        if key_chars(entry).zip(src.iter()).all(|(k, s)| k == *s) {
            let better = match best {
                Some((found, _)) => key_len > key_chars(found).count(),
                None => true,
            };
            if better {
                best = Some((entry, key_len));
            }
        }
    }
    best
}

/// Whether any key in `table` matches at the start of `src`.
pub fn starts_with_key(table: &[KeyEntry], src: &[char]) -> bool {
    longest_match(table, src).is_some()
}

/// How many characters at the front of `src` can still grow into a key of
/// `table`: a proper prefix of some entry, counted character by character.
/// Zero when the first character begins no key. The count stops at the first
/// character no key continues with, so a separator ends the hold: `c` before
/// a space holds nothing, `c` at the end of the buffer waits for its `h`.
pub fn pending_prefix_len(table: &[KeyEntry], src: &[char]) -> usize {
    let mut longest = 0;
    for n in 1..=src.len() {
        let extends = table.iter().any(|entry| {
            let key: Vec<char> = entry.key.chars().collect();
            key.len() > n && key[..n] == src[..n]
        });
        if !extends {
            break;
        }
        longest = n;
    }
    longest
}

#[cfg(test)]
mod tests {
    use super::*;

    const TABLES: [(&str, &[KeyEntry]); 3] = [
        ("consonants", CONSONANTS),
        ("vowel_signs", VOWEL_SIGNS),
        ("independent_vowels", INDEPENDENT_VOWELS),
    ];

    #[test]
    fn keys_are_ascii_and_unique() {
        for (name, table) in TABLES {
            let mut seen: Vec<&str> = Vec::new();
            for entry in table {
                assert!(
                    entry.key.is_ascii(),
                    "{name}: key {:?} is not ASCII",
                    entry.key
                );
                assert!(!entry.key.is_empty(), "{name}: empty key for {}", entry.out);
                assert!(
                    !seen.contains(&entry.key),
                    "{name}: duplicate key {:?}",
                    entry.key
                );
                seen.push(entry.key);
            }
        }
    }

    #[test]
    fn every_output_is_sinhala_block() {
        for (name, table) in TABLES {
            for entry in table {
                for ch in entry.out.chars() {
                    assert!(
                        ('\u{0D80}'..='\u{0DFF}').contains(&ch),
                        "{name}: key {:?} maps to {ch:?}, outside the Sinhala block",
                        entry.key
                    );
                }
            }
        }
    }

    #[test]
    fn longest_match_prefers_multi_char_keys() {
        let src: Vec<char> = "thha".chars().collect();
        let (entry, len) = longest_match(CONSONANTS, &src).expect("thh should match");
        assert_eq!(entry.out, "ථ");
        assert_eq!(len, 3);

        let src: Vec<char> = "tha".chars().collect();
        let (entry, len) = longest_match(CONSONANTS, &src).expect("th should match");
        assert_eq!(entry.out, "ත");
        assert_eq!(len, 2);

        let src: Vec<char> = "ta".chars().collect();
        let (entry, len) = longest_match(CONSONANTS, &src).expect("t should match");
        assert_eq!(entry.out, "ට");
        assert_eq!(len, 1);
    }

    #[test]
    fn inherent_vowel_sign_is_empty() {
        let src: Vec<char> = "a".chars().collect();
        let (entry, len) = longest_match(VOWEL_SIGNS, &src).expect("a should match");
        assert_eq!(entry.out, "");
        assert_eq!(len, 1);
    }
}
