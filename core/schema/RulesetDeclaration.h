#pragma once

#include "core/io/CharacterDocument.h"
#include "core/schema/DmSide.h"
#include "core/schema/Result.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// A ruleset as something it declares about itself (MIG-019, RST-03, RST-09): its name, the game it belongs to, what it calls things, and the
// stages through which a character of it is created. The application reads these instead of testing a ruleset id, so a ruleset that is added
// as data shows its own words and its own creation stages without a change to the interface. This is the declaration only; the policies,
// schemas and mechanics a ruleset selects are separate (a ruleset module, MIG-015).
struct CreationStage {
    std::string id;
    std::string label;
    std::string group;                          // a stage that settles pending choices names the group of them ("skills", "spells", ...)
    std::string accent;                         // a colour token the interface maps (not a colour)
    std::string title;                          // the heading of the stage
    std::string intro;                          // one line under it
    std::string
        when;   // empty: always offered. Otherwise the name of a condition the interface knows ("subclassUnlocked"); a stage whose condition it does not know is not offered
    std::map<std::string, std::string> introWhen;   // the same line when a table rule is on: key is the rule ("freeFeat"), value the line
};

struct RulesetDeclaration {
    std::string id;   // "dnd5e-2014"
    std::string label;   // "5e (2014 rules)"
    std::string gameId;   // the game it is an edition of: "dnd"
    std::string gameLabel;
    std::string description;   // one line a person reads when choosing it
    std::string revision = "1";   // changes when the ruleset's own rules change; a character's lock records it (ADR-005)
    std::string accent;   // a colour token
    bool playable = true;   // false: a record can be tagged with it, but this build runs no characters of it
    std::map<std::string, std::string> terminology;   // what this ruleset calls its concepts: "origin" -> "Species", "origins" -> "species"
    std::vector<CreationStage> creationStages;
    // The game's own facts a page lists, so no page writes them out (backlog 3/06). Empty or 0 when the ruleset does not say.
    std::vector<std::string> abilities;   // the ability ids, in the order they are shown: "str", "dex", ...
    std::vector<int> standardArray;   // the scores a character may assign instead of rolling
    int maxLevel = 0;   // the highest level a character reaches
    // The ruleset's own facts, read by its rules module; the kernel carries them unread. {} when the declaration has none.
    OrderedJson facts = OrderedJson::object();
    // What the DM keeps from players, what a stand-in is and what session prep holds (D7 Task 6). None: this game has no DM side, so a room
    // runs but session prep cannot be sent.
    std::optional<DmSide> dmSide;

    // The word for a concept, or `fallback` when the ruleset does not name it.
    std::string term(const std::string& key, const std::string& fallback = std::string()) const;

    static Result<RulesetDeclaration> fromJson(const OrderedJson& json);
    OrderedJson toJson() const;
};

// The rulesets this build knows, in the order they were added. A declaration that cannot be used (malformed, a repeated id) is refused with the
// reason and never half-added.
class RulesetCatalog {
public:
    Result<void> add(RulesetDeclaration declaration);
    const RulesetDeclaration* find(const std::string& id) const;
    const std::vector<RulesetDeclaration>& all() const { return declarations_; }
    // the games the rulesets belong to, once each, in order: {id, label}
    std::vector<std::pair<std::string, std::string>> games() const;

private:
    std::vector<RulesetDeclaration> declarations_;
};

}   // namespace grimoire
