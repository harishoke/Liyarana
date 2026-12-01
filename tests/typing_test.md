# Sinhala Keyboard Stress Test (Verified Helakuru Phonetic Edition)

This document contains marathon-length stress-test paragraphs and stateful IME edge cases strictly verified character-by-character against the official **Helakuru Phonetic** specification. It excludes *bändi akshara* and *rēpaya* (which are not supported in phonetic mode) and tests every vowel, pillama, consonant, mahaprana, murdhaja, sanyaka, alternate key, and live IME state transition.

## Paragraph 1: History, Agriculture, Architecture & Science (Vowels, Pillam & Gätapilla Stress)

*Covers: `a, aa, A, Aa/AA, i, ii, u, uu, R, Ru, e, ee, ai, o, oo, au/ou`, `kru/kruu`, `x/zn`, `H`, `ru/ruu`, `lu/luu`, `kya`, `kra`.*

### Helakuru Phonetic (Input)

```
shrii laxkaawee aithihaasika kruShikarmaanthaya, waari thaakShaNaya haa gruhanirmaaNa shilpaya lookayee ithaa gaurawaniiya sthhaanayak himi karagena Atha. Rthubheedhaya haa dheedhunu pAhAwAni kaalaguNika wenaswiim hamuwee pawaa, pruthhiwiyee mrudhukaaxga haa swayaxkriiya widhyuth thaakShaNaya dhiyuNu wiimath samaga, adhhyaapanazhayin, ixjineeruwan haa waidhyawarun anaagatha parapura udhesaa prazhaawantha haa dhuuradharshii thiiraNa gatha yuthuya. kauthukaagaarayee thibuu pAraNi puskoLa poth haa shilaa leekhaNa adhhyayanaya kiriimen, anthaHpurayee dhuHkhitha awasthhaawan, auShadhhaalayee waidhya krama haa saubhaagyamath raajya paalanaya piLibazdhawa gABuru awaboodhhayak labaa gatha hAkiya. kuruuruu aakramaNa hamuwee pawaa, Aathaka sita pAmiNi kurullaa men nidahaswa piyaaBa yaamata, kruthahastha shilpiin ruupa, luNu, kruura sithuwili bAhAra kara, shudhdhha budhdhhiyen haa nirmala cheethanaawen nirmaaNa sidhu kaLooya.

```

### Sinhala Unicode (Expected)

```
ශ්‍රී ලංකාවේ ඓතිහාසික කෘෂිකර්මාන්තය, වාරි තාක්ෂණය හා ගෘහනිර්මාණ ශිල්පය ලෝකයේ ඉතා ගෞරවනීය ස්ථානයක් හිමි කරගෙන ඇත. ඍතුභේදය හා දේදුනු පැහැවැනි කාලගුණික වෙනස්වීම් හමුවේ පවා, පෘථිවියේ මෘදුකාංග හා ස්වයංක්‍රීය විද්‍යුත් තාක්ෂණය දියුණු වීමත් සමග, අධ්‍යාපනඥයින්, ඉංජිනේරුවන් හා වෛද්‍යවරුන් අනාගත පරපුර උදෙසා ප්‍රඥාවන්ත හා දූරදර්ශී තීරණ ගත යුතුය. කෞතුකාගාරයේ තිබූ පැරණි පුස්කොළ පොත් හා ශිලා ලේඛණ අධ්‍යයනය කිරීමෙන්, අන්තඃපුරයේ දුඃඛිත අවස්ථාවන්, ඖෂධාලයේ වෛද්‍ය ක්‍රම හා සෞභාග්‍යමත් රාජ්‍ය පාලනය පිළිබඳව ගැඹුරු අවබෝධයක් ලබා ගත හැකිය. කුරූරූ ආක්‍රමණ හමුවේ පවා, ඈතක සිට පැමිණි කුරුල්ලා මෙන් නිදහස්ව පියාඹ යාමට, කෘතහස්ත ශිල්පීන් රූප, ලුණු, කෲර සිතුවිලි බැහැර කර, ශුද්ධ බුද්ධියෙන් හා නිර්මල චේතනාවෙන් නිර්මාණ සිදු කළෝය.

```

## Paragraph 2: Law, Governance & Philosophy (Mahaprana, Murdhaja & Longest-Match Stress)

*Covers: `kha, gha, chha, Ta, Da, thha, dhha, pha, bha`, `Na, La, sha, Sha`, `kSha`, `dhdhha`, `ththwa`, `sthhaa`, `dhruDa`, `guuDa`.*

### Helakuru Phonetic (Input)

```
shrii laxkaa prajaathaanthrika samaajawaadhii janarajayee wyawasthhaadhaayakaya, widhhaayakaya haa shreeShTaadhhikaraNaya yana pradhhaana kuLuNu thuna magin, raajya paalanayee winiwidha bhaawaya haa niithiyee aadhhipathyaya thahawuru keree. prathisaxskaraNa kriyaawaliya aarambha kiriimeedhii, kShaNika akShara lakShaNa, wyawasthhaa saxshoodhhana haa muulika ayithiwaasikam piLibazdhawa shudhdhha budhdhha dhharmayee thaththwa anugamanaya kiriima ithaa wAdhagathya. chhaayaa ruupa, phaladhaayii dhhana sampath haa aarthhika saxwardhhanaya udhesaa shramaya wAya karana janathaawa, dhuuShaNaya haa bhiiShaNaya pitu dhAkiimata dhruDa adhhiShTaanaya kara gatha yuthuya. guuDa wishleeShaNaathmaka dhruShtikooNayakin balana kala, zkaaNawantha haa prazhaawantha paNdithayin, wizhaanaya, saxzhaa haa bhaaShaa shilpaya rAka ganimin, shreeShTa dhhaarmika samaajayak bihi kiriimata nirantharayen kApa wiya yuthuya.

```

### Sinhala Unicode (Expected)

```
ශ්‍රී ලංකා ප්‍රජාතාන්ත්‍රික සමාජවාදී ජනරජයේ ව්‍යවස්ථාදායකය, විධායකය හා ශ්‍රේෂ්ඨාධිකරණය යන ප්‍රධාන කුළුණු තුන මගින්, රාජ්‍ය පාලනයේ විනිවිද භාවය හා නීතියේ ආධිපත්‍යය තහවුරු කෙරේ. ප්‍රතිසංස්කරණ ක්‍රියාවලිය ආරම්භ කිරීමේදී, ක්ෂණික අක්ෂර ලක්ෂණ, ව්‍යවස්ථා සංශෝධන හා මූලික අයිතිවාසිකම් පිළිබඳව ශුද්ධ බුද්ධ ධර්මයේ තත්ත්ව අනුගමනය කිරීම ඉතා වැදගත්ය. ඡායා රූප, ඵලදායී ධන සම්පත් හා ආර්ථික සංවර්ධනය උදෙසා ශ්‍රමය වැය කරන ජනතාව, දූෂණය හා භීෂණය පිටු දැකීමට දෘඪ අධිෂ්ඨානය කර ගත යුතුය. ගූඪ විශ්ලේෂණාත්මක දෘෂ්ටිකෝණයකින් බලන කල, ඤාණවන්ත හා ප්‍රඥාවන්ත පණ්ඩිතයින්, විඥානය, සංඥා හා භාෂා ශිල්පය රැක ගනිමින්, ශ්‍රේෂ්ඨ ධාර්මික සමාජයක් බිහි කිරීමට නිරන්තරයෙන් කැප විය යුතුය.

```

## Paragraph 3: Nature, Literature & Sanyaka Overload (Nasal & Ambiguity Stress)

*Covers: `zga, zja, zda, zdha, zka, zha, Ba, Lu`, `fa`, `X`, `Ru`, and nasal ambiguity (`ganga` vs `gaxga` vs `gazga`).*

### Helakuru Phonetic (Input)

```
gazga adhdhara thibuu pAraNi Lizdha Laga sita, hazdha eLiyen aBa gaha yata waadi wii sitina azdha manuShyayaa, suLaga samaga musu wuu ghaNtaara naadhayak asamin, thamangee kazdha uda thibuu pottaniya bima thAbuweeya. oyaata mathakadha edhaa api gazga tharaNaya kara, maha kazdha nAga, kurullaa hazda nagana aakaaraya balamin, aayi aayi kiyamin sathutu wuu hAti? ayiyoo, ee kaalaya kochchara lassanadha! Lizdhee wathura bonna aawa muwaku dhesa balaa, azdha manuShyayaa thamangee hitha sanasaa gena, gazga galaa yana hazda asamin, aBa mal suwazdha wizdhimin, dhiirgha kathaawak aarambha kaLeeya. ohu footoo haa faayil penwamin, Ru, kaX, sazja, keLa, ganga, gaxga haa gazga athara wenasa pAhAdhili karamin, niwAradhi uchchaaraNaya haa akShara winyaasaya piLibazdhawa apuurwa dheeshanayak pAwAthwuweeya.

```

### Sinhala Unicode (Expected)

```
ගඟ අද්දර තිබූ පැරණි ළිඳ ළඟ සිට, හඳ එළියෙන් අඹ ගහ යට වාඩි වී සිටින අඳ මනුෂ්‍යයා, සුළඟ සමග මුසු වූ ඝණ්ටාර නාදයක් අසමින්, තමන්ගේ කඳ උඩ තිබූ පොට්ටනිය බිම තැබුවේය. ඔයාට මතකද එදා අපි ගඟ තරණය කර, මහ කඳ නැග, කුරුල්ලා හඬ නගන ආකාරය බලමින්, ආයි ආයි කියමින් සතුටු වූ හැටි? අයියෝ, ඒ කාලය කොච්චර ලස්සනද! ළිඳේ වතුර බොන්න ආව මුවකු දෙස බලා, අඳ මනුෂ්‍යයා තමන්ගේ හිත සනසා ගෙන, ගඟ ගලා යන හඬ අසමින්, අඹ මල් සුවඳ විඳිමින්, දීර්ඝ කතාවක් ආරම්භ කළේය. ඔහු ෆෝටෝ හා ෆායිල් පෙන්වමින්, ඎ, කඞ, සඦ, කෙළ, ගන්ග, ගංග හා ගඟ අතර වෙනස පැහැදිලි කරමින්, නිවැරදි උච්චාරණය හා අක්ෂර වින්‍යාසය පිළිබඳව අපූර්ව දේශනයක් පැවැත්වූවේය.

```

## Paragraph 4: Alternate Mappings & Ultimate Marathon Boss

*Tests alternate Helakuru mappings (`AA`, `ou`, `qa`, `va`, `Sa`, `zqa`, `kazn`) alongside a full-scale marathon paragraph.*

### Helakuru Phonetic (Input)

```
nuuthana lookayee svayaznkriiya mrudhukaaznga, kruthrima budhdhhiya haa vidhyuth thaakSaNaya athishayin qiyuNu viimath samaga, shrii laznkaa prajaathaanthrika samaajavaadhii janarajayee adhhyaapanazhayin, vaidhyavarun haa thaakSaNa shilpiin nava abhiyoogavalata muhuNa qemin sitithi. aithihaasika kruSikarmaanthaya, gruhanirmaaNa shilpaya haa ouSadhhaalaya piLibazqa pAraNi qAnuma, aadhunika vishleeSaNaathmaka dhruStikooNayakin yuthuva nava prathisaznskaraNa kriyaavaliyata AthuLath kiriima shreeSTaadhhikaraNaya haa vyavasthhaadhaayakaya magin qirigAnviya yuthuya. Rthubheedhaya nisaa pruthhiviyee Athi vana qhuHkhitha avasthhaavan pavaa, zkaaNavantha haa prazhaavantha minissu shudhdhha budhdhhiyen haa kSaNika thiiraNa gAniimen visazqaa ganithi. AAtha gazga adhdhara Lizqa Laga hazqa eLiyen aBa kana kurullaa qesa balaa, kauthukaagaarayee thibuu gauravaniiya pusthakaya kiyavana vaidhyavarayaa, anthaHpurayee sithuvili bAhAra kara, janathaavagee saubhaagyaya, prathishakthikaraNaya haa aarthhika saznvardhhanaya thahavuru kiriimata nirantharayen kApa vee.

```

### Sinhala Unicode (Expected)

```
නූතන ලෝකයේ ස්වයංක්‍රීය මෘදුකාංග, කෘත්‍රිම බුද්ධිය හා විද්‍යුත් තාක්ෂණය අතිශයින් දියුණු වීමත් සමග, ශ්‍රී ලංකා ප්‍රජාතාන්ත්‍රික සමාජවාදී ජනරජයේ අධ්‍යාපනඥයින්, වෛද්‍යවරුන් හා තාක්ෂණ ශිල්පීන් නව අභියෝගවලට මුහුණ දෙමින් සිටිති. ඓතිහාසික කෘෂිකර්මාන්තය, ගෘහනිර්මාණ ශිල්පය හා ඖෂධාලය පිළිබඳ පැරණි දැනුම, ආධුනික විශ්ලේෂණාත්මක දෘෂ්ටිකෝණයකින් යුතුව නව ප්‍රතිසංස්කරණ ක්‍රියාවලියට ඇතුළත් කිරීම ශ්‍රේෂ්ඨාධිකරණය හා ව්‍යවස්ථාදායකය මගින් දිරිගැන්විය යුතුය. ඍතුභේදය නිසා පෘථිවියේ ඇති වන දුඃඛිත අවස්ථාවන් පවා, ඤාණවන්ත හා ප්‍රඥාවන්ත මිනිස්සු ශුද්ධ බුද්ධියෙන් හා ක්ෂණික තීරණ ගැනීමෙන් විසඳා ගනිති. ඈත ගඟ අද්දර ළිඳ ළඟ හඳ එළියෙන් අඹ කන කුරුල්ලා දෙස බලා, කෞතුකාගාරයේ තිබූ ගෞරවනීය පුස්තකය කියවන වෛද්‍යවරයා, අන්තඃපුරයේ සිතුවිලි බැහැර කර, ජනතාවගේ සෞභාග්‍යය, ප්‍රතිශක්තිකරණය හා ආර්ථික සංවර්ධනය තහවුරු කිරීමට නිරන්තරයෙන් කැප වේ.

```

## Section 5: Nightmare IME Edge-Case Torture Test

These scenarios specifically target stateful keystroke buffers, cursor management, ZWJ retention, and greedy-matching bugs in real-time IME engines.

### 5A. 3-Consonant Stacked Clusters & Complex Ligatures

| Helakuru Phonetic | Expected Unicode | Trap Tested |
| :--- | :--- | :--- |
| `sthrii` | `ස්ත්‍රී` | 3-consonant chain (`ස්` + `ත්` + ZWJ + `ර` + `ී`) |
| `kShmaa` | `ක්ෂ්මා` | `ක්ෂ` conjunct followed by `්` + `මා` |
| `svaasthhya` | `ස්වාස්ථ්‍ය` | `ස්` + `ථ්` + ZWJ + `ය` chain |
| `saaxsktruthika` | `සාංස්කෘතික` | `ං` + `ස්` + `කෘ` transition without dropping *hal* |
| `prathyakSha` | `ප්‍රත්‍යක්ෂ` | Rakaranshaya + Yansaya + `ක්ෂ` in a single word |
| `dhvandhva` | `ද්වන්ද්ව` | Repeated dead-consonant + `ව` clusters |
| `uththwa` | `උත්ත්ව` | Double `ත්` followed by `ව` |

### 5B. Live Buffer Morphing (Keystroke-by-Keystroke Evolution)

Type these one character at a time and verify the intermediate buffer states never leak raw ASCII or corrupt ZWJ sequences:

1. **Gätapilla vs Rakaranshaya Trap (`kruuu`):**
   * `k` → `ක්`
   * `kr` → `ක්‍ර` (`\u0D9A\u0DCA\u200D\u0DBB`)
   * `kru` → `කෘ` (`\u0D9A\u0DD8` — must strip `\u0DCA\u200D\u0DBB` and replace with `\u0DD8`)
   * `kruu` → `කෲ` (`\u0D9A\u0DF2`)
2. **Mahaprana Escalation (`thhii`):**
   * `t` → `ට්`
   * `th` → `ත්`
   * `thh` → `ථ්`
   * `thhi` → `ථි`
   * `thhii` → `ථී`
3. **Sanyaka Prefix Hold (`zdhaa`):**
   * `z` → *(uncommitted buffer or dead state — must NOT emit a literal ASCII `z` into the app if committed early)*
   * `zd` → `ඬ්`
   * `zdh` → `ඳ්`
   * `zdha` → `ඳ`
   * `zdhaa` → `ඳා`
4. **Nasal Shift (`gaxga` vs `gazga`):**
   * `g` → `ග්` → `ga` → `ග` → `gax` → `ගං` → `gaxg` → `ගංග්` → `gaxga` → `ගංග`
   * `g` → `ග්` → `ga` → `ග` → `gaz` → `ග` *(pending `z`)* → `gazg` → `ගඟ්` → `gazga` → `ගඟ`

### 5C. Mid-Word Vowel Collisions & Syllable Boundaries

| Helakuru Phonetic | Expected Unicode | Trap Tested |
| :--- | :--- | :--- |
| `oyaata` | `ඔයාට` | Word-initial `o` (`ඔ`) vs medial `aa` (`ා`) |
| `aayi` | `ආයි` | Word-initial long `aa` (`ආ`) |
| `aiyoo` | `අයියෝ` | `a` + `i` (`අ` + `යි`) must NOT merge into `ඓ` (`ai`) |
| `kriyaathmaka` | `ක්‍රියාත්මක` | `i` + `yaa` (`ක්‍රි` + `යා`) vs `ai` diphthong |
| `baulaa` | `බෞලා` | `au` (`ෞ`) vs `a` + `u` |
| `kauShalyaa` | `කෞෂල්‍යා` | `au` + `Sha` + `lyaa` |
| `nivaaradhi` | `නිවාරධි` | Clean syllable resets across `va` and `va` |

### 5D. Punctuation, Whitespace & Non-Letter Interruption

Ensure uncommitted buffers flush cleanly without swallowing the interrupting character:

* `k.` → `ක්.`
* `k,` → `ක්,`
* `k?` → `ක්?`
* `k!` → `ක්!`
* `k-k` → `ක්-ක්`
* `shrii.` → `ශ්‍රී.`
* `gazga,` → `ගඟ,`
* `thh.` → `ථ්.`

### 5E. Backspace State Transitions

| Initial Input | Initial Output | Action | Expected Output |
| :--- | :--- | :--- | :--- |
| `shrii` | `ශ්‍රී` | `Backspace` (1x) | `ශ්‍රි` or `ශ්‍ර` (must not leave orphan ZWJ `\u200D`) |
| `kruu` | `කෲ` | `Backspace` (1x) | `කෘ` or `ක්` (must not revert to `ක්‍ර`) |
| `thhaa` | `ථා` | `Backspace` (1x) | `ථ` (must not revert to `තා`) |
| `gazga` | `ගඟ` | `Backspace` (1x) | `ග` (clean removal of `ඟ`) |
| `kaax` | `කාං` | `Backspace` (1x) | `කා` |