// The typing state machine, without Windows in it.
//
// A composition is the word the user is typing right now: the engine holds the
// raw keystrokes, `shown_` holds what the document holds of it so far. Every
// keystroke turns into an EditStep - erase this many UTF-16 units at the caret,
// then insert this text - and the host queues that step for injection.
//
// The bookkeeping only stays true while the caret has not moved. Anything that
// can move the caret from outside (a mouse click above all) must Drop() first:
// the composition is abandoned where it stands and the next keystroke starts a
// fresh one at the new caret. Rewriting a stale composition deletes text that
// is no longer ours, which is how a click into the middle of another word used
// to eat that word's letters.
//
// Pure logic and no platform calls, so the stress test can run thousands of
// keystrokes against a simulated document and check the invariants.

#pragma once

#include <string>

#include "../shared/engine_ffi.h"

namespace liyanasekara {

// What the host owes the document for one keystroke. `app_key` means the raw
// key belongs to the application and nothing is injected. `unstable` is set
// only on compose steps whose render a further keystroke could rewrite: the
// host may hold such a step briefly and merge it with the ones that follow,
// so the transient states of a fast typist never reach the document.
struct EditStep {
    size_t deletes = 0;
    std::wstring text;
    bool app_key = false;
    bool unstable = false;
};

// How much of `old_text` survives unchanged in front of `new_text`, in whole
// UTF-16 units. A surrogate pair is never split between what stays and what
// is replaced: the application removes one unit per backspace, but a lone
// half of a pair has no meaning on screen.
inline size_t CommonPrefixSafe(const std::wstring& old_text, const std::wstring& new_text) {
    size_t prefix = 0;
    while (prefix < old_text.size() && prefix < new_text.size() &&
           old_text[prefix] == new_text[prefix]) {
        ++prefix;
    }
    if (prefix > 0 && prefix < old_text.size() && old_text[prefix - 1] >= 0xD800 &&
        old_text[prefix - 1] <= 0xDBFF) {
        --prefix;
    }
    return prefix;
}

// Two consecutive edits describe one edit from the oldest base: the second's
// deletes eat into the first's typed text before anything older, and a delete
// aimed at text the first never typed is spent by truncating that text, never
// by erasing the base. Merging drops the intermediate state, which is the
// point - an application never sees the transient renders a fast typist
// immediately corrects. The result inherits the second step's unstable flag,
// since only the newest render says whether the state can still be rewritten.
inline EditStep MergeSteps(const EditStep& first, const EditStep& second) {
    EditStep merged{};
    if (second.deletes > first.text.size()) {
        merged.deletes = first.deletes + (second.deletes - first.text.size());
        merged.text = second.text;
    } else {
        merged.deletes = first.deletes;
        merged.text =
            first.text.substr(0, first.text.size() - second.deletes) + second.text;
    }
    merged.unstable = second.unstable;
    return merged;
}

class Composition {
  public:
    explicit Composition(Engine& engine) : engine_(&engine) {}

    // True while a word is being typed.
    bool Open() const { return engine_->has_composition() != 0 || !shown_.empty(); }

    // What the document holds of the open composition right now.
    const std::wstring& Shown() const { return shown_; }

    // One printable keystroke. Letters extend the word; anything else commits
    // it and rides along behind. With no composition open a non-letter is
    // typed as itself, so ASCII digits and punctuation stay ASCII.
    EditStep Feed(wchar_t ch) {
        const SinhalaResult result = engine_->feed(static_cast<std::uint32_t>(ch));
        if (result.kind == SA_PASSTHROUGH) {
            return EditStep{0, std::wstring(1, ch), false};
        }
        return Apply(result);
    }

    // Backspace retracts the last typed keystroke. With no composition open
    // the key belongs to the application and deletes committed text.
    EditStep Backspace() {
        if (engine_->has_composition() == 0) {
            return EditStep{0, std::wstring(), true};
        }
        return Apply(engine_->backspace());
    }

    // Commit the open word without a terminator, for caret keys, shortcuts and
    // focus loss: the word is never left half converted behind the cursor.
    EditStep Flush() {
        if (!Open()) {
            return EditStep{};
        }
        return Apply(engine_->flush());
    }

    // Abandon the composition where it stands. The characters already in the
    // document stay there; nothing is erased or typed, because the caret may
    // have already moved somewhere the pending edits would land wrong.
    void Drop() {
        engine_->reset();
        shown_.clear();
    }

  private:
    EditStep Apply(SinhalaResult result) {
        if (result.kind != SA_COMPOSE && result.kind != SA_COMMIT) {
            return EditStep{};
        }
        const std::wstring text(reinterpret_cast<const wchar_t*>(result.utf16), result.len);

        // Only the tail that actually changed is rewritten: a keystroke that
        // grows the word types one or two characters, and one that changes the
        // last letter removes one and types one, instead of rebuilding the
        // whole word. Applications remove one UTF-16 unit per backspace, even
        // inside a Sinhala cluster, so counting units keeps the removal exact.
        const size_t prefix = CommonPrefixSafe(shown_, text);
        const size_t deletes = shown_.size() - prefix;
        const std::wstring typed = text.substr(prefix);

        shown_ = result.kind == SA_COMMIT ? std::wstring() : text;
        return EditStep{deletes, typed, false,
                        result.kind == SA_COMPOSE && result.unstable != 0};
    }

    Engine* engine_;
    std::wstring shown_;
};

}  // namespace liyanasekara
