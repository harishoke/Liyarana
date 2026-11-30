use sinhala_phonetic::render;

#[test]
fn single_keys_render() {
    assert_eq!(render("a"), "අ");
    assert_eq!(render("aa"), "ආ");
    assert_eq!(render("aee"), "ඈ");
    assert_eq!(render("k"), "ක්");
    assert_eq!(render("ka"), "ක");
    assert_eq!(render("sha"), "ශ");
    assert_eq!(render("sh"), "ශ්");
    assert_eq!(render("Ru"), "ඎ");
    assert_eq!(render("1"), "1");
}

#[test]
fn ambiguous_letters_correct_once_resolved() {
    // A consonant with no vowel sign keeps its al-lakuna, so `t` is ට් until
    // the `h` arrives and it becomes ත්.
    assert_eq!(render("t"), "ට්");
    assert_eq!(render("th"), "ත්");
    assert_eq!(render("thh"), "ථ්");
    assert_eq!(render("d"), "ඩ්");
    assert_eq!(render("dh"), "ද්");
}

#[test]
fn implicit_al_lakuna_between_consonants() {
    assert_eq!(render("amma"), "අම්\u{200C}ම");
    assert_eq!(render("kth"), "ක්\u{200C}ත්");
    assert_eq!(render("mama"), "මම");
}

#[test]
fn vowel_signs_attach_to_consonants() {
    assert_eq!(render("kavi"), "කවි");
    assert_eq!(render("gedhara"), "ගෙදර");
    assert_eq!(render("koo"), "කෝ");
    assert_eq!(render("kee"), "කේ");
}

#[test]
fn retroflex_ru_is_a_vowel_sign_not_a_conjunct() {
    assert_eq!(render("kru"), "කෘ");
}

#[test]
fn conjuncts_use_zero_width_joiner() {
    assert_eq!(render("kra"), "ක්\u{200D}ර");
    assert_eq!(render("kya"), "ක්\u{200D}ය");
    assert_eq!(render("kri"), "ක්\u{200D}රි");
    // Without a following vowel, `kr` stays two syllables: ක් + ර්.
    assert_eq!(render("kr"), "ක්\u{200C}ර්");
}

#[test]
fn anusvara_after_vowel() {
    assert_eq!(render("kax"), "කං");
}

#[test]
fn non_key_characters_pass_through() {
    assert_eq!(render("k1"), "ක්1");
    assert_eq!(render("k a"), "ක් අ");
}

#[test]
fn dead_consonant_carries_zwnj_before_a_consonant() {
    // The ZWNJ stops Uniscribe from gluing the dead consonant to the next
    // one, which is what made "ස්ති" one unbreakable cluster for the caret.
    assert_eq!(render("kma"), "ක්\u{200C}ම");
    // Word-final dead consonants keep the plain hal kirīma: no joiner needed.
    assert_eq!(render("k"), "ක්");
    assert_eq!(render("am"), "අම්");
    // Separators and pass-through characters are not consonants, so the
    // hal kirīma stays bare before them.
    assert!(!render("k k").contains('\u{200C}'));
    assert!(!render("k1").contains('\u{200C}'));
}

#[test]
fn buffer_retracts_whole_keys() {
    let mut p = sinhala_phonetic::Phonetic::new();
    assert_eq!(p.push('a'), "අ");
    assert_eq!(p.push('m'), "අම්");
    assert_eq!(p.push('m'), "අම්\u{200C}ම්");
    assert_eq!(p.push('a'), "අම්\u{200C}ම");
    // Each backspace drops one typed key, so the rendered text can lose more
    // than one code point at a time.
    assert!(p.backspace());
    assert_eq!(p.render(), "අම්\u{200C}ම්");
    assert!(p.backspace());
    assert_eq!(p.render(), "අම්");
    assert!(p.backspace());
    assert_eq!(p.render(), "අ");
    assert!(p.backspace());
    assert!(!p.backspace());
}

#[test]
fn take_renders_and_clears() {
    let mut p = sinhala_phonetic::Phonetic::new();
    p.push('k');
    p.push('a');
    assert_eq!(p.take(), "ක");
    assert!(p.is_empty());
    assert_eq!(p.pending(), "");
}
