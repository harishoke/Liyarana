{
"spec": "Helakuru Phonetic (Official)",
"version": "1.0.0",
"word_and_phrase_tests": \[
{
"category": "vowels_and_pillam",
"cases": \[
{ "input": "a aa A Aa AA i ii u uu R Ru e ee ai o oo au ou", "expected": "අ ආ ඇ ඈ ඈ ඉ ඊ උ ඌ ඍ ඎ එ ඒ ඓ ඔ ඕ ඖ ඖ" },
{ "input": "k ka kaa kA kAa kAA ki kii ku kuu kru kruu ke kee kai ko koo kau kou kax kazn kaX kaH", "expected": "ක් ක කා කැ කෑ කෑ කි කී කු කූ කෘ කෲ කෙ කේ කෛ කො කෝ කෞ කෞ කං කං කඞ කඃ" },
{ "input": "ru ruu lu luu Lu Luu", "expected": "රු රූ ලු ලූ ළු ළූ" }
\]
},
{
"category": "consonants_mahaprana_sanyaka",
"cases": \[
{ "input": "ka kha ga gha Xa zga", "expected": "ක ඛ ග ඝ ඞ ඟ" },
{ "input": "cha chha ja jha zka zha zja", "expected": "ච ඡ ජ ඣ ඤ ඥ ඦ" },
{ "input": "ta Ta da Da Na zda", "expected": "ට ඨ ඩ ඪ ණ ඬ" },
{ "input": "tha thha dha qa dhha na zdha zqa", "expected": "ත ථ ද ද ධ න ඳ ඳ" },
{ "input": "pa pha ba bha ma Ba", "expected": "ප ඵ බ භ ම ඹ" },
{ "input": "ya ra la wa va sha Sha Sa ha La fa", "expected": "ය ර ල ව ව ශ ෂ ෂ හ ළ ෆ" }
\]
},
{
"category": "three_consonant_clusters",
"cases": \[
{ "input": "sthrii", "expected": "ස්ත්‍රී" },
{ "input": "kShmaa", "expected": "ක්ෂ්මා" },
{ "input": "svaasthhya", "expected": "ස්වාස්ථ්‍ය" },
{ "input": "saaxsktruthika", "expected": "සාංස්කෘතික" },
{ "input": "prathyakSha", "expected": "ප්‍රත්‍යක්ෂ" },
{ "input": "dhvandhva", "expected": "ද්වන්ද්ව" },
{ "input": "uththwa", "expected": "උත්ත්ව" }
\]
},
{
"category": "mid_word_vowel_collisions",
"cases": \[
{ "input": "oyaata", "expected": "ඔයාට" },
{ "input": "aayi", "expected": "ආයි" },
{ "input": "aiyoo", "expected": "අයියෝ" },
{ "input": "kriyaathmaka", "expected": "ක්‍රියාත්මක" },
{ "input": "baulaa", "expected": "බෞලා" },
{ "input": "kauShalyaa", "expected": "කෞෂල්‍යා" }
\]
},
{
"category": "punctuation_interruptions",
"cases": \[
{ "input": "k.", "expected": "ක්." },
{ "input": "k,", "expected": "ක්," },
{ "input": "k?", "expected": "ක්?" },
{ "input": "k!", "expected": "ක්!" },
{ "input": "k-k", "expected": "ක්-ක්" },
{ "input": "shrii.", "expected": "ශ්‍රී." },
{ "input": "gazga,", "expected": "ගඟ," },
{ "input": "thh.", "expected": "ථ්." }
\]
}
\],
"keystroke_stream_tests": \[
{
"name": "gatapilla_vs_rakaranshaya_morph",
"steps": \[
{ "key": "k", "expected": "ක්" },
{ "key": "r", "expected": "ක්‍ර" },
{ "key": "u", "expected": "කෘ" },
{ "key": "u", "expected": "කෲ" }
\]
},
{
"name": "mahaprana_escalation",
"steps": \[
{ "key": "t", "expected": "ට්" },
{ "key": "h", "expected": "ත්" },
{ "key": "h", "expected": "ථ්" },
{ "key": "i", "expected": "ථි" },
{ "key": "i", "expected": "ථී" }
\]
},
{
"name": "sanyaka_prefix_hold",
"steps": \[
{ "key": "z", "expected": "" },
{ "key": "d", "expected": "ඬ්" },
{ "key": "h", "expected": "ඳ්" },
{ "key": "a", "expected": "ඳ" },
{ "key": "a", "expected": "ඳා" }
\]
},
{
"name": "nasal_ambiguity_ganga_vs_gazga",
"steps": \[
{ "key": "g", "expected": "ග්" },
{ "key": "a", "expected": "ග" },
{ "key": "z", "expected": "ග" },
{ "key": "g", "expected": "ගඟ්" },
{ "key": "a", "expected": "ගඟ" }
\]
}
\],
"backspace_tests": \[
{
"initial_input": "shrii",
"initial_output": "ශ්‍රී",
"backspace_count": 1,
"allowed_outputs": \["ශ්‍රි", "ශ්‍ර"\],
"forbidden_suffixes": \["\\u200D"\]
},
{
"initial_input": "kruu",
"initial_output": "කෲ",
"backspace_count": 1,
"allowed_outputs": \["කෘ", "ක්"\],
"forbidden_outputs": \["ක්‍ර", "ක්‍රු"\]
},
{
"initial_input": "thhaa",
"initial_output": "ථා",
"backspace_count": 1,
"allowed_outputs": \["ථ"\],
"forbidden_outputs": \["තා"\]
},
{
"initial_input": "gazga",
"initial_output": "ගඟ",
"backspace_count": 1,
"allowed_outputs": \["ග"\],
"forbidden_outputs": \["ගz"\]
},
{
"initial_input": "kaax",
"initial_output": "කාං",
"backspace_count": 1,
"allowed_outputs": \["කා"\],
"forbidden_outputs": \[\]
}
\]
}