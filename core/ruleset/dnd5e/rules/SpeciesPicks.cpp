#include "core/ruleset/dnd5e/rules/SpeciesPicks.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <algorithm>

namespace grimoire {

namespace {

// the id of the choice that keeps a "no"
std::string declinedId(const std::string& raceId) { return "race_choice_declined_" + raceId; }

void giveFeature(OrderedJson& entity, const OrderedJson& feature, const ItemCatalog& catalog) {
    OrderedJson copy = feature;
    copy["isActive"] = true;
    applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", copy}}, intMember(feature, "level"), "", nullptr, &catalog);
}

const OrderedJson& ancestriesOf(const OrderedJson& species, const OrderedJson* subrace) {
    return arrayOrEmpty(objectOrEmpty(speciesAsking(species, subrace, "ancestryChoice"), "ancestryChoice"), "options");
}

// the character's species and subrace, as the installed packs have them
struct OwnSpecies {
    const OrderedJson* species = nullptr;
    const OrderedJson* subrace = nullptr;
};
OwnSpecies ownSpecies(const OrderedJson& entity, const ItemCatalog& catalog) {
    const OrderedJson& identity = objectOrEmpty(entity, "identity");
    const std::string raceId = textMember(identity, "raceId"), subraceId = textMember(identity, "subRaceId");
    OwnSpecies own{catalog.findRecord("race", raceId)};
    for (const OrderedJson* s : catalog.subracesOf(raceId))
        if (textMember(*s, "id") == subraceId) own.subrace = s;
    return own;
}

}   // namespace

const OrderedJson* ancestryOf(const OrderedJson& species, const OrderedJson* subrace, const std::string& ancestryId) {
    const OrderedJson& options = ancestriesOf(species, subrace);
    const auto it = std::find_if(options.begin(), options.end(), [&](const OrderedJson& o) { return textMember(o, "id") == ancestryId; });
    return it == options.end() ? nullptr : &*it;
}

void applySpeciesPicks(OrderedJson& entity, const OrderedJson& species, const OrderedJson* subrace, const SpeciesPicks& picks,
                       std::optional<int> maxAbilityScore, const ItemCatalog& catalog) {
    if (const OrderedJson* ancestry = picks.ancestryId.empty() ? nullptr : ancestryOf(species, subrace, picks.ancestryId)) {
        const OrderedJson &feature = objectOrEmpty(*ancestry, "feature"), &question = objectOrEmpty(*ancestry, "pendingChoice");
        if (!feature.empty()) giveFeature(entity, feature, catalog);
        for (const auto& more : arrayOrEmpty(*ancestry, "features")) giveFeature(entity, more, catalog);   // the spells of later levels
        if (!question.empty()) queueChoice(entity, question, 0, "", nullptr);
    }
    if (const auto raises = flexibleBonusOf(speciesAsking(species, subrace, "flexibleAsi")); raises && !picks.abilities.empty())
        giveFeature(entity, flexibleBonusFeature(entity, "race", textMember(species, "id"), *raises, picks.abilities, maxAbilityScore), catalog);
}

SpeciesMisses speciesMisses(const OrderedJson& entity, const ItemCatalog& catalog) {
    SpeciesMisses out;
    const OwnSpecies own = ownSpecies(entity, catalog);
    if (!own.species) return out;
    const std::string raceId = textMember(*own.species, "id");
    const auto named = [](const OrderedJson& list, const std::string& id) {
        return std::any_of(list.begin(), list.end(), [&](const OrderedJson& x) { return textMember(x, "id") == id; });
    };
    const auto asked = [&](const std::string& id) {
        const OrderedJson& choices = arrayOrEmpty(entity, "choices");
        return std::any_of(choices.begin(), choices.end(), [&](const OrderedJson& c) { return textMember(objectOrEmpty(c, "definition"), "id") == id; });
    };
    const OrderedJson &features = arrayOrEmpty(entity, "features"), &off = arrayOrEmpty(entity, "takenOff");
    // held, or taken off by hand since
    const auto had = [&](const std::string& id) {
        return !id.empty() && (named(features, id) || std::find(off.begin(), off.end(), OrderedJson(id)) != off.end());
    };
    if (asked(declinedId(raceId))) return out;

    const OrderedJson& options = ancestriesOf(*own.species, own.subrace);
    out.ancestry = !options.empty() && std::none_of(options.begin(), options.end(), [&](const OrderedJson& o) {
        const OrderedJson& more = arrayOrEmpty(o, "features");
        const std::string question = textMember(objectOrEmpty(o, "pendingChoice"), "id");
        return had(textMember(objectOrEmpty(o, "feature"), "id")) || (!question.empty() && asked(question)) ||
               std::any_of(more.begin(), more.end(), [&](const OrderedJson& f) { return had(textMember(f, "id")); });
    });
    out.abilities = flexibleBonusOf(speciesAsking(*own.species, own.subrace, "flexibleAsi")).has_value() && !had(raceId + "_flexible_asi");
    return out;
}

bool giveSpeciesMisses(CharacterDocument& character, const SpeciesPicks& picks, std::optional<int> maxAbilityScore, const ItemCatalog& catalog) {
    OrderedJson& entity = character.entity();
    const SpeciesMisses misses = speciesMisses(entity, catalog);
    if (!misses.ancestry && !misses.abilities) return false;
    const OwnSpecies own = ownSpecies(entity, catalog);
    SpeciesPicks wanted;   // only what is missing: the rest was answered before
    if (misses.ancestry) {
        if (!ancestryOf(*own.species, own.subrace, picks.ancestryId)) return false;
        wanted.ancestryId = picks.ancestryId;
    }
    if (misses.abilities) {
        if (!isWholeAnswer(*flexibleBonusOf(speciesAsking(*own.species, own.subrace, "flexibleAsi")), picks.abilities)) return false;
        wanted.abilities = picks.abilities;
    }
    applySpeciesPicks(entity, *own.species, own.subrace, wanted, maxAbilityScore, catalog);
    reconcileEntity(character, &catalog);
    return true;
}

bool declineSpeciesMisses(CharacterDocument& character, const ItemCatalog& catalog) {
    OrderedJson& entity = character.entity();
    const SpeciesMisses misses = speciesMisses(entity, catalog);
    if (!misses.ancestry && !misses.abilities) return false;
    const OrderedJson& species = *ownSpecies(entity, catalog).species;
    const std::string raceId = textMember(species, "id");
    const GrantSource source{"race", raceId, ""};
    queueChoice(entity,
                OrderedJson{{"id", declinedId(raceId)},
                            {"kind", "custom"},
                            {"count", 0},
                            {"pool", OrderedJson::array()},
                            {"grants", OrderedJson::array()},
                            {"required", false},
                            {"resolved", true},
                            {"prompt", "What " + textMember(species, "name") + " also lets you choose"}},
                0, "", &source);
    entity["choices"].back()["resolved"] = true;
    return true;
}

}   // namespace grimoire
