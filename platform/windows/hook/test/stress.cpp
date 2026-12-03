// Stress test for the typing state machine: composition.h against a simulated
// document, compared step by step with a reference model.
//
// The reference model rewrites the whole composition on every keystroke:
// delete everything the word shows, type the whole new rendering. That strategy
// can never reuse a stale prefix, so if it and the optimized tail-only rewrite
// ever disagree, the diff bookkeeping in composition.h has a bug. The engine is
// shared by both sides: its renderings are golden-tested in Rust; this test is
// about what the host deletes and types, and where.
//
// Two invariants are checked on the optimized side after every keystroke:
//
//   1. Contiguity: the document holds exactly the composition's text at the
//      caret, so what the state machine believes is on screen is on screen.
//   2. Locality: an edit never deletes units outside the composition's own
//      range. This is the anti-swallowing invariant: it fires the moment a
//      stale composition would eat the letters of a word it does not own.
//
// The reported bug is scenario MidWordClick, and NoDropCaretJump proves the
// locality check is not vacuous: a caret jump without a drop does corrupt the
// document, and the checker says so.
//
// Build like the ABI smoke test, against the same engine staticlib.

#include <cassert>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "composition.h"

using liyanasekara::Composition;
using liyanasekara::EditStep;
using liyanasekara::Engine;

namespace {

int g_failures = 0;
int g_expected_failures = 0;
// While set, a Fail() is the point of the scenario rather than a regression:
// the no-drop scenario proves the locality check catches the old corruption,
// and its detections must not fail the run.
bool g_failures_expected = false;

void Fail(const char* what, const char* detail) {
    if (g_failures_expected) {
        ++g_expected_failures;
        std::printf("  detected %s: %s\n", what, detail);
        return;
    }
    ++g_failures;
    std::printf("FAIL %s: %s\n", what, detail);
}

// ---------------------------------------------------------------------------
// The optimized side: composition.h driving a simulated document.

class Optimized {
  public:
    explicit Optimized(Engine& engine) : composition_(engine) {}

    void TypeChar(wchar_t ch) {
        const std::wstring before = Shown();
        Apply(composition_.Feed(ch), before);
    }

    void Backspace() {
        const std::wstring before = Shown();
        const EditStep step = composition_.Backspace();
        if (step.app_key) {
            if (caret_ > 0) {
                doc_.erase(caret_ - 1, 1);
                --caret_;
            }
        } else {
            Apply(step, before);
        }
    }

    // A caret key: the word commits, then the key moves the caret.
    void Movement(size_t new_caret) {
        const std::wstring before = Shown();
        Apply(composition_.Flush(), before);
        SetCaret(new_caret);
    }

    // A mouse click at a new caret position: the host drops the composition
    // before the application can move the caret.
    void Click(size_t new_caret) {
        composition_.Drop();
        SetCaret(new_caret);
    }

    // A caret move with no drop, the way the hook used to experience clicks.
    // Only for reproducing the old corruption; the locality check must report
    // the damage this causes.
    void CaretJumpNoDrop(size_t new_caret) { SetCaret(new_caret); }

    const std::wstring& doc() const { return doc_; }
    size_t caret() const { return caret_; }
    bool Open() const { return composition_.Open(); }
    const std::wstring& Shown() const { return composition_.Shown(); }

    bool ContiguityHolds() const {
        if (!Open()) {
            return true;
        }
        // A held prefix key (a lone z, c or B) leaves the composition open
        // with nothing shown yet: there is nothing in the document to be
        // out of step with, and the first step that shows text re-anchors
        // start_ at the caret.
        if (Shown().empty()) {
            return true;
        }
        if (caret_ != start_ + Shown().size()) {
            return false;
        }
        return doc_.compare(start_, Shown().size(), Shown()) == 0;
    }

    // Set when an edit reached outside the composition's own range.
    bool corrupted() const { return corrupted_; }

  private:
    void SetCaret(size_t new_caret) {
        caret_ = new_caret > doc_.size() ? doc_.size() : new_caret;
    }

    void Apply(const EditStep& step, const std::wstring& previous) {
        if (step.app_key || (step.deletes == 0 && step.text.empty())) {
            return;
        }

        if (step.deletes > 0) {
            if (step.deletes > caret_) {
                corrupted_ = true;
                Fail("locality", "edit deletes more units than the caret owns");
                return;
            }
            const size_t front = caret_ - step.deletes;
            if (front < start_ || caret_ > start_ + previous.size()) {
                corrupted_ = true;
                Fail("locality", "edit deletes units outside the composition");
                return;
            }
        }

        if (step.deletes > 0) {
            caret_ -= step.deletes;
            doc_.erase(caret_, step.deletes);
        }
        if (!previous.empty() && Shown().empty()) {
            start_ = 0;  // the word committed; start_ is meaningless until reopened
        } else if (previous.empty() && !Shown().empty()) {
            start_ = caret_;  // a composition opened where the text lands
        }
        if (!step.text.empty()) {
            doc_.insert(caret_, step.text);
            caret_ += step.text.size();
        }

        if (!ContiguityHolds()) {
            corrupted_ = true;
            Fail("contiguity", "the document no longer holds what the composition shows");
        }
    }

    Composition composition_;
    std::wstring doc_;
    size_t caret_ = 0;
    size_t start_ = 0;
    bool corrupted_ = false;
};

// ---------------------------------------------------------------------------
// The reference side: same engine, same keystrokes, whole-word rewrites only.

class Reference {
  public:
    explicit Reference(Engine& engine) : engine_(engine) {}

    void TypeChar(wchar_t ch) {
        const SinhalaResult result = engine_.feed(static_cast<std::uint32_t>(ch));
        if (result.kind == SA_PASSTHROUGH) {
            // No composition is open, so the hook types the symbol itself.
            doc_.insert(caret_, 1, ch);
            ++caret_;
            return;
        }
        Apply(result);
    }

    void Backspace() {
        // The key belongs to the application only when the engine holds no
        // composition: a pending prefix (a lone z, c or B) is retracted
        // silently even though nothing of it is shown yet.
        if (shown_.empty() && engine_.has_composition() == 0) {
            if (caret_ > 0) {
                doc_.erase(caret_ - 1, 1);
                --caret_;
            }
            return;
        }
        Apply(engine_.backspace());
    }

    void Movement(size_t new_caret) {
        // Flush whenever a composition is open, including a held prefix that
        // shows nothing yet: the word must not survive a caret key.
        if (engine_.has_composition() != 0 || !shown_.empty()) {
            Apply(engine_.flush());
        }
        SetCaret(new_caret);
    }

    void Click(size_t new_caret) {
        engine_.reset();
        shown_.clear();
        SetCaret(new_caret);
    }

    const std::wstring& doc() const { return doc_; }

  private:
    void SetCaret(size_t new_caret) {
        caret_ = new_caret > doc_.size() ? doc_.size() : new_caret;
    }

    // The whole word is deleted and retyped on every keystroke. Slower, but it
    // cannot inherit a stale prefix.
    void Apply(SinhalaResult result) {
        if (result.kind != SA_COMPOSE && result.kind != SA_COMMIT) {
            return;
        }
        const std::wstring text(reinterpret_cast<const wchar_t*>(result.utf16), result.len);
        if (!shown_.empty()) {
            doc_.erase(caret_ - shown_.size(), shown_.size());
            caret_ -= shown_.size();
        }
        doc_.insert(caret_, text);
        caret_ += text.size();
        shown_ = result.kind == SA_COMMIT ? std::wstring() : text;
    }

    Engine& engine_;
    std::wstring doc_;
    std::wstring shown_;
    size_t caret_ = 0;
};

// ---------------------------------------------------------------------------
// Shared oracle: what a word renders to, straight from a scratch engine.

std::wstring RenderWord(const std::wstring& keys) {
    Engine engine(SA_MODE_PHONETIC);
    for (wchar_t ch : keys) {
        const SinhalaResult result = engine.feed(static_cast<std::uint32_t>(ch));
        assert(result.kind == SA_COMPOSE);
    }
    const SinhalaResult done = engine.flush();
    assert(done.kind == SA_COMMIT);
    return std::wstring(reinterpret_cast<const wchar_t*>(done.utf16), done.len);
}

void ExpectEq(const std::wstring& actual, const std::wstring& expected, const char* what) {
    if (actual != expected) {
        Fail(what, "text mismatch");
        std::printf("  expected %zu units, got %zu units\n", expected.size(), actual.size());
        std::printf("  expected:");
        for (wchar_t ch : expected) {
            std::printf(" U+%04X", static_cast<unsigned>(ch));
        }
        std::printf("\n  actual:  ");
        for (wchar_t ch : actual) {
            std::printf(" U+%04X", static_cast<unsigned>(ch));
        }
        std::printf("\n");
    }
}

// ---------------------------------------------------------------------------
// Scenarios.

// The reported bug: a click into the middle of a committed word, a new word
// typed without a space, backspaces over it - the surrounding word must come
// through untouched.
void MidWordClick() {
    Engine left(SA_MODE_PHONETIC);
    Engine right(SA_MODE_PHONETIC);
    Optimized opt(left);
    Reference ref(right);

    const std::wstring word1 = RenderWord(L"ayubowan") + L" ";
    for (wchar_t ch : std::wstring(L"ayubowan ")) {
        opt.TypeChar(ch);
        ref.TypeChar(ch);
    }
    ExpectEq(opt.doc(), word1, "mid-word: word committed");

    // Click into the middle, behind the second letter.
    const size_t inside = 2;
    opt.Click(inside);
    ref.Click(inside);

    for (wchar_t ch : std::wstring(L"ka")) {
        opt.TypeChar(ch);
        ref.TypeChar(ch);
    }
    ExpectEq(opt.doc(), ref.doc(), "mid-word: word inserted");
    const std::wstring inserted = RenderWord(L"ka");
    ExpectEq(opt.doc().substr(0, inside), word1.substr(0, inside),
             "mid-word: prefix intact");
    ExpectEq(opt.doc().substr(inside + inserted.size()), word1.substr(inside),
             "mid-word: suffix intact");

    // Backspaces retract only the new word; the old word keeps its letters.
    opt.Backspace();
    ref.Backspace();
    ExpectEq(opt.doc(), ref.doc(), "mid-word: after backspace");
    opt.Backspace();
    ref.Backspace();
    ExpectEq(opt.doc(), word1, "mid-word: word restored");

    // And a full word typed at the same spot, committed by a space.
    for (wchar_t ch : std::wstring(L"wi ")) {
        opt.TypeChar(ch);
        ref.TypeChar(ch);
    }
    ExpectEq(opt.doc(), word1.substr(0, inside) + RenderWord(L"wi") + L" " +
                             word1.substr(inside),
             "mid-word: committed at the caret");
    ExpectEq(opt.doc(), ref.doc(), "mid-word: matches reference");
    std::printf("  mid-word click: ok\n");
}

// A caret jump with no drop is the old bug: the locality checker must catch
// the corruption, which proves the invariant is not vacuous.
void NoDropCaretJump() {
    Engine engine(SA_MODE_PHONETIC);
    Optimized opt(engine);
    for (wchar_t ch : std::wstring(L"ayubowan")) {
        opt.TypeChar(ch);
    }
    assert(opt.Open());

    opt.CaretJumpNoDrop(1);
    g_failures_expected = true;
    opt.TypeChar(L'k');  // stale composition: deletes land in foreign text
    g_failures_expected = false;
    if (!opt.corrupted() || g_expected_failures == 0) {
        Fail("no-drop", "the locality checker did not catch the corruption");
    } else {
        std::printf("  no-drop caret jump: corruption caught by the locality check\n");
    }
}

// Every caret position of a committed word, including inside a vowel sign
// cluster: the inserted word must never touch the surrounding letters.
void EveryPosition() {
    Engine left(SA_MODE_PHONETIC);
    Engine right(SA_MODE_PHONETIC);
    const std::wstring word = RenderWord(L"ayubowan") + L" ";
    for (size_t pos = 0; pos <= word.size(); ++pos) {
        Optimized opt(left);
        Reference ref(right);
        for (wchar_t ch : std::wstring(L"ayubowan ")) {
            opt.TypeChar(ch);
            ref.TypeChar(ch);
        }
        opt.Click(pos);
        ref.Click(pos);
        for (wchar_t ch : std::wstring(L"ka ")) {
            opt.TypeChar(ch);
            ref.TypeChar(ch);
        }
        ExpectEq(opt.doc(), ref.doc(), "every-position: matches reference");
        ExpectEq(opt.doc().substr(0, pos), word.substr(0, pos),
                 "every-position: prefix intact");
        const std::wstring inserted = RenderWord(L"ka") + L" ";
        ExpectEq(opt.doc().substr(pos + inserted.size()), word.substr(pos),
                 "every-position: suffix intact");
        if (opt.corrupted()) {
            break;
        }
    }
    std::printf("  every caret position: ok\n");
}

// Backspace at both ends of the composition, and past it.
void BackspaceEdges() {
    Engine left(SA_MODE_PHONETIC);
    Engine right(SA_MODE_PHONETIC);
    Optimized opt(left);
    Reference ref(right);

    for (wchar_t ch : std::wstring(L"kra ")) {
        opt.TypeChar(ch);
        ref.TypeChar(ch);
    }
    ExpectEq(opt.doc(), RenderWord(L"kra") + L" ", "backspace: word committed");

    for (wchar_t ch : std::wstring(L"ka")) {
        opt.TypeChar(ch);
        ref.TypeChar(ch);
    }
    // Two backspaces retract the open word entirely.
    opt.Backspace();
    ref.Backspace();
    ExpectEq(opt.doc(), ref.doc(), "backspace: first");
    opt.Backspace();
    ref.Backspace();
    ExpectEq(opt.doc(), RenderWord(L"kra") + L" ", "backspace: word restored");

    // With the composition gone the key belongs to the application.
    for (int i = 0; i < 3; ++i) {
        opt.Backspace();
        ref.Backspace();
        ExpectEq(opt.doc(), ref.doc(), "backspace: app key after the word");
    }
    std::printf("  backspace edges: ok\n");
}

// Conjuncts and vowel signs: the deletes stay inside the cluster they edit.
void Conjuncts() {
    const wchar_t* words[] = {L"kra ", L"kyaa ", L"praa ", L"thawa ", L"shriya ",
                              L"aaun ", L"nga ", L"bhakthi ", L"iraa ", L"viiduru "};
    for (const wchar_t* word : words) {
        Engine left(SA_MODE_PHONETIC);
        Engine right(SA_MODE_PHONETIC);
        Optimized opt(left);
        Reference ref(right);
        for (wchar_t ch : std::wstring(word)) {
            opt.TypeChar(ch);
            ref.TypeChar(ch);
            ExpectEq(opt.doc(), ref.doc(), "conjuncts: matches reference");
        }
        for (int i = 0; i < 10; ++i) {
            opt.Backspace();
            ref.Backspace();
            ExpectEq(opt.doc(), ref.doc(), "conjuncts: backspace matches");
        }
        if (opt.corrupted()) {
            break;
        }
    }
    std::printf("  conjuncts: ok\n");
}

// Separators, digits and capitals ride along with the commit.
void Separators() {
    const wchar_t* runs[] = {L"ka1 ", L"ra. ", L"ka,KI ", L"wi42 ", L"pi' ",
                             L"0ka ", L"!! ", L"ka;", L"Aa ", L"kaZ "};
    for (const wchar_t* run : runs) {
        Engine left(SA_MODE_PHONETIC);
        Engine right(SA_MODE_PHONETIC);
        Optimized opt(left);
        Reference ref(right);
        for (wchar_t ch : std::wstring(run)) {
            opt.TypeChar(ch);
            ref.TypeChar(ch);
            ExpectEq(opt.doc(), ref.doc(), "separators: matches reference");
        }
        if (opt.corrupted()) {
            break;
        }
    }
    std::printf("  separators: ok\n");
}

// The prefix diff never splits a surrogate pair.
void PrefixSafety() {
    using liyanasekara::CommonPrefixSafe;
    assert(CommonPrefixSafe(L"", L"") == 0);
    assert(CommonPrefixSafe(L"ab", L"ab") == 2);
    assert(CommonPrefixSafe(L"ab", L"ac") == 1);
    assert(CommonPrefixSafe(L"ab", L"b") == 0);
    // U+10000 is the first supplementary character: a pair at the boundary.
    const std::wstring pair{0xD800, 0xDC00};
    assert(CommonPrefixSafe(pair + L"x", pair) == 2);  // whole pair kept
    assert(CommonPrefixSafe(std::wstring(L"a") + pair, L"a") == 1);
    assert(CommonPrefixSafe(L"ab", std::wstring(L"a") + pair) == 1);
    std::printf("  prefix safety: ok\n");
}

// ---------------------------------------------------------------------------
// The merge algebra: the queue's steps describe edits from the same base, so
// a chain applied one step at a time and the same chain folded into a single
// step must leave the very same document. A delete aimed at text an earlier
// step never sent is spent by truncating that text, never by erasing the
// base - this is the check that rule cannot quietly regress.

std::wstring ApplyChain(std::wstring doc, const std::vector<EditStep>& steps) {
    size_t caret = doc.size();
    for (const EditStep& step : steps) {
        if (step.app_key) {
            continue;
        }
        if (step.deletes > caret) {
            return L"<chain deletes past the caret>";
        }
        caret -= step.deletes;
        doc.erase(caret, step.deletes);
        doc.insert(caret, step.text);
        caret += step.text.size();
    }
    return doc;
}

EditStep FoldChain(const std::vector<EditStep>& steps) {
    EditStep folded{};
    bool any = false;
    for (const EditStep& step : steps) {
        if (step.app_key) {
            continue;
        }
        folded = any ? liyanasekara::MergeSteps(folded, step) : step;
        any = true;
    }
    return folded;
}

void MergeAlgebra() {
    std::printf("merge algebra\n");

    // Real typing: the steps a fast typist produces for correction-heavy
    // words, including backspaces, folded into one per word.
    {
        Engine engine(SA_MODE_PHONETIC);
        Composition composition(engine);
        std::vector<EditStep> chain;
        const wchar_t* words[] = {L"pradhhaana ", L"tha ", L"ammata ", L"kr",
                                  L"z", L"kohomada "};
        for (const wchar_t* word : words) {
            for (const wchar_t* p = word; *p != 0; ++p) {
                chain.push_back(composition.Feed(*p));
            }
        }
        const std::wstring sequential = ApplyChain(L"", chain);
        const std::wstring merged = ApplyChain(L"", {FoldChain(chain)});
        if (sequential != merged) {
            Fail("merge", "a folded typing chain left a different document");
        }
    }

    // Fuzzed chains: deletes inside unsent text, deletes past it, empty
    // text, the lot. Every chain stays legal against a long base.
    unsigned state = 20261203u;
    auto pick = [&](unsigned bound) {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) % bound;
    };
    const wchar_t pool[] = {0x0D85, 0x0D9A, 0x0DCA, 0x200D, 0x0DBB, 0x0DD9, 0x0DBA};
    for (int round = 0; round < 20000; ++round) {
        std::wstring base(20, pool[pick(7)]);
        std::vector<EditStep> chain;
        const int length = 1 + static_cast<int>(pick(8));
        for (int i = 0; i < length; ++i) {
            EditStep step{};
            step.deletes = pick(6);
            const int units = pick(4);
            for (int u = 0; u < units; ++u) {
                step.text.push_back(pool[pick(7)]);
            }
            chain.push_back(step);
        }
        const std::wstring sequential = ApplyChain(base, chain);
        const std::wstring merged = ApplyChain(base, {FoldChain(chain)});
        if (sequential != merged) {
            Fail("merge", "a folded fuzz chain left a different document");
            break;
        }
    }
    if (g_failures == 0) {
        std::printf("  merge algebra: ok\n");
    }
}


// Fuzz: random keystrokes, clicks and caret keys; both models must stay in
// lockstep and the locality invariant must hold after every operation.
void Fuzz(unsigned seed, int rounds) {
    std::mt19937 rng(seed);
    auto pick = [&rng](int sides) { return static_cast<int>(rng() % sides); };

    const wchar_t letters[] = L"abcdefghijklmnopqrstuvwxyz";
    const wchar_t capitals[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const wchar_t symbols[] = L" .,;:'\"?!1234567890";

    Engine left(SA_MODE_PHONETIC);
    Engine right(SA_MODE_PHONETIC);
    Optimized opt(left);
    Reference ref(right);

    for (int round = 0; round < rounds; ++round) {
        const int kind = pick(10);
        if (kind < 5) {
            const wchar_t ch = letters[pick(26)];
            opt.TypeChar(ch);
            ref.TypeChar(ch);
        } else if (kind < 7) {
            opt.Backspace();
            ref.Backspace();
        } else if (kind < 8) {
            const wchar_t ch = symbols[pick(sizeof(symbols) / sizeof(wchar_t) - 1)];
            opt.TypeChar(ch);
            ref.TypeChar(ch);
        } else if (kind == 8) {
            const wchar_t ch = capitals[pick(26)];
            opt.TypeChar(ch);
            ref.TypeChar(ch);
        } else {
            const size_t new_caret = static_cast<size_t>(pick(200));
            if (pick(2) == 0) {
                opt.Movement(new_caret);
                ref.Movement(new_caret);
            } else {
                opt.Click(new_caret);
                ref.Click(new_caret);
            }
        }
        if (opt.corrupted() || !opt.ContiguityHolds()) {
            Fail("fuzz", "an invariant broke after an operation");
            break;
        }
        if (opt.doc() != ref.doc()) {
            Fail("fuzz", "optimized and reference documents diverged");
            break;
        }
    }
    if (g_failures == 0) {
        std::printf("  fuzz seed=%u rounds=%d: in lockstep, %zu units\n", seed, rounds,
                    opt.doc().size());
    }
}

}  // namespace

int main() {
    std::printf("composition stress test\n");
    MidWordClick();
    NoDropCaretJump();
    EveryPosition();
    BackspaceEdges();
    Conjuncts();
    Separators();
    PrefixSafety();
    MergeAlgebra();
    Fuzz(20261130u, 20000);
    Fuzz(42u, 20000);
    Fuzz(7u, 20000);
    if (g_failures == 0) {
        std::printf("all scenarios passed\n");
        return 0;
    }
    std::printf("%d failure(s)\n", g_failures);
    return 1;
}
