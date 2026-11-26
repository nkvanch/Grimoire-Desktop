#include "core/ruleset/KnownRulesets.h"

namespace grimoire {

namespace {

OrderedJson tag(const char* id, const char* label, const char* gameId, const char* gameLabel) {
    return OrderedJson{{"id", id}, {"label", label}, {"gameId", gameId}, {"gameLabel", gameLabel}, {"playable", false}};
}

} // namespace

std::vector<OrderedJson> taggableRulesetDocuments() {
    return {
        tag("dnd4e", "D&D 4th Edition", "dnd", "Dungeons & Dragons"),
        tag("dnd3.5e", "D&D 3.5", "dnd", "Dungeons & Dragons"),
        tag("adnd1e", "AD&D 1st Edition", "dnd", "Dungeons & Dragons"),
        tag("adnd2e", "AD&D 2nd Edition", "dnd", "Dungeons & Dragons"),
        tag("pf1e", "Pathfinder 1e", "pathfinder", "Pathfinder"),
        tag("pf2e", "Pathfinder 2e", "pathfinder", "Pathfinder"),
        tag("ose", "Old-School Essentials", "ose", "Old-School Essentials"),
    };
}

} // namespace grimoire
