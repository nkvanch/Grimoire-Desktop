#pragma once

#include <set>
#include <string>
#include <vector>

namespace grimoire::mechanics {

// Overruling, a reusable mechanic (layer 2): a rule can stop an attempt, and the person at the table can decide to go ahead anyway. The rule says what stopped
// it, as a Restriction with a stable id and the reason in words; the person's decision is an OverruleSet naming those ids and no others; the attempt asks a
// Gate at each place a rule could stop it. Nothing is overruled unless it was named, and what was set aside is told back, so it can be shown and recorded.
//
// What it means to go ahead anyway (the cost not paid, the count not changed) is the rule's: the mechanic keeps the decision and the record, not the game.

struct Restriction {
    std::string id;       // stable and namespaced by the ruleset that owns it: "<ruleset>.<name>"
    std::string reason;   // in words, for the person
};

// The restrictions a person chose to set aside for one attempt. Empty: none.
class OverruleSet {
public:
    OverruleSet() = default;
    static OverruleSet of(const std::vector<std::string>& ids);
    void add(const std::string& id);   // an empty id is ignored
    bool permits(const std::string& id) const;
    bool empty() const { return ids_.empty(); }
    const std::set<std::string>& ids() const { return ids_; }

private:
    std::set<std::string> ids_;
};

// Collects what an attempt meets. Each restriction is passed through `pass`: it is let through when the person overruled it (and is recorded as overruled), and
// otherwise it stands (and is recorded as blocking). Every restriction is passed, none stops the checking, so that a refusal can name all that stand at once.
class Gate {
public:
    explicit Gate(const OverruleSet& overruled) : overruled_(overruled) {}
    bool pass(const Restriction& restriction);   // true: the attempt may go on past this one
    bool open() const { return blocked_.empty(); }
    const std::vector<Restriction>& blocked() const { return blocked_; }
    const std::vector<Restriction>& overruled() const { return passed_; }
    // The reasons that stand, in the order they were met, joined by `separator`; empty when the gate is open.
    std::string reasons(const std::string& separator = " ") const;

private:
    OverruleSet overruled_;   // a copy: a gate does not outlive the decision it was made with, but it should not depend on it
    std::vector<Restriction> blocked_;
    std::vector<Restriction> passed_;
};

}   // namespace grimoire::mechanics
