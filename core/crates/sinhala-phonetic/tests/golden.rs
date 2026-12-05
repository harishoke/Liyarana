use sinhala_phonetic::render;

#[test]
fn single_keys_render() {
    assert_eq!(render("a"), "අ");
    assert_eq!(render("aa"), "ආ");
    assert_eq!(render("aee"), "ඈ");
    assert_eq!(render("A"), "ඇ");
    assert_eq!(render("Aa"), "ඈ");
    assert_eq!(render("k"), "ක්");
    assert_eq!(render("ka"), "ක");
    assert_eq!(render("sha"), "ශ");
    assert_eq!(render("sh"), "ශ්");
    assert_eq!(render("Sha"), "ෂ");
    assert_eq!(render("Sa"), "ෂ");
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
    assert_eq!(render("amma"), "අම්ම");
    assert_eq!(render("kth"), "ක්ත්");
    assert_eq!(render("mama"), "මම");
}

#[test]
fn vowel_signs_attach_to_consonants() {
    assert_eq!(render("kavi"), "කවි");
    assert_eq!(render("gedhara"), "ගෙදර");
    assert_eq!(render("koo"), "කෝ");
    assert_eq!(render("kee"), "කේ");
    assert_eq!(render("kAa"), "කෑ");
    assert_eq!(render("kAA"), "කෑ");
    assert_eq!(render("kruu"), "කෲ");
    assert_eq!(render("kou"), "කෞ");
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
    // Without a following vowel the conjunct carries the inherent vowel, so
    // `kr` already reads as ක්‍ර, not ක් + ර්.
    assert_eq!(render("kr"), "ක්\u{200D}ර");
}

#[test]
fn pradhhaana_keeps_the_aspirated_consonant_and_rakaransaya() {
    assert_eq!(render("pradhhaana"), "ප්‍රධාන");
}

#[test]
fn dead_r_before_a_consonant_keeps_the_plain_al_lakuna() {
    // The fixture's paragraphs spell every repaya as ර් + consonant, with no
    // joiner, and that is what the engine emits: karmaanthaya is කර්මාන්තය.
    assert_eq!(render("karmaanthaya"), "කර්මාන්තය");
    assert_eq!(render("dhharmayee"), "ධර්මයේ");
    // A dead r at the end of a word is the same plain al-lakuna.
    assert_eq!(render("kir"), "කිර\u{0DCA}");
}

#[test]
fn sanyaka_letters_hold_mid_word() {
    assert_eq!(render("zk"), "ඤ්");
    assert_eq!(render("zka"), "ඤ");
    assert_eq!(render("zdh"), "ඳ්");
    assert_eq!(render("zdha"), "ඳ");
    assert_eq!(render("zqa"), "ඳ");
    assert_eq!(render("zda"), "ඬ");
    // A lone z is a pending prefix: it holds as nothing instead of surfacing
    // as a literal ASCII z.
    assert_eq!(render("z"), "");
    assert_eq!(render("gaz"), "ග");
    assert_eq!(render("gazga"), "ගඟ");
}

#[test]
fn anusvara_and_visarga_after_vowel() {
    assert_eq!(render("kax"), "කං");
    assert_eq!(render("kazn"), "කං");
    assert_eq!(render("saznvardhhanaya"), "සංවර්ධනය");
    assert_eq!(render("kaH"), "කඃ");
}

#[test]
fn kanteha_letter_takes_no_al_lakuna() {
    assert_eq!(render("Xa"), "ඞ");
    assert_eq!(render("kaX"), "කඞ");
}

#[test]
fn word_initial_ai_before_y_splits() {
    // `aiyoo` is අයියෝ, not ඓයෝ.
    assert_eq!(render("aiyoo"), "අයියෝ");
    // ...while a diphthong that is not followed by a glide stays ඓ.
    assert_eq!(render("ai"), "ඓ");
    assert_eq!(render("aithihaasika"), "ඓතිහාසික");
}

#[test]
fn non_key_characters_pass_through() {
    assert_eq!(render("k1"), "ක්1");
    assert_eq!(render("k a"), "ක් අ");
}

#[test]
fn dead_consonants_carry_no_joiner_before_a_consonant() {
    assert_eq!(render("kma"), "ක්ම");
    // Word-final dead consonants keep the plain hal kirīma.
    assert_eq!(render("k"), "ක්");
    assert_eq!(render("am"), "අම්");
}

#[test]
fn buffer_retracts_whole_keys() {
    let mut p = sinhala_phonetic::Phonetic::new();
    assert_eq!(p.push('a'), "අ");
    assert_eq!(p.push('m'), "අම්");
    assert_eq!(p.push('m'), "අම්ම්");
    assert_eq!(p.push('a'), "අම්ම");
    // Each backspace drops one typed key, so the rendered text can lose more
    // than one code point at a time.
    assert!(p.backspace());
    assert_eq!(p.render(), "අම්ම්");
    assert!(p.backspace());
    assert_eq!(p.render(), "අම්");
    assert!(p.backspace());
    assert_eq!(p.render(), "අ");
    assert!(p.backspace());
    assert!(!p.backspace());
}

#[test]
fn reported_words_render_as_typed() {
    // Cases reported from a field build: the rakaransaya must carry its ZWJ,
    // and `dh`/`th` resolve only after the whole key is in.
    assert_eq!(render("pradhhaana"), "ප්‍රධාන");
    assert_eq!(render("prathiphala"), "ප්‍රතිඵල");
    // The aspirated `thh` stays ථ: `prathhipala` is a different word.
    assert_eq!(render("prathhipala"), "ප්‍රථිපල");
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
