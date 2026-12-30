// Making a character (CharacterCreation.h): what the Builder offers and the rules it works by, a new or sample character, and the draft the
// Builder works on with its saved copy.
#include "ui/CharacterCreation.h"
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/AbilityBonuses.h"
#include "core/ruleset/dnd5e/rules/BrowseFacts.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"

using namespace grimoire;

CharacterCreation::CharacterCreation(CharacterViewModel& vm) : QObject(&vm), vm_(vm) {}

QVariantList CharacterCreation::creationRulesets() const {
    // the rulesets a character can be made in (declared) that have the content to make one
    QVariantList out;
    for (const QVariant& declared : RulesetService::instance().playable()) {
        const QVariantMap row = declared.toMap();
        if (vm_.content().classesFor(row.value("id").toString().toStdString()).empty()) continue;
        out.push_back(row);
    }
    return out;
}

namespace {

// the id of a class or species without its ruleset suffix ("wizard_2024" is the wizard)
std::string withoutRulesetSuffix(std::string id) {
    for (const char* suffix : {"_2014", "_2024"}) {
        const std::string s = suffix;
        if (id.size() > s.size() && id.compare(id.size() - s.size(), s.size(), s) == 0) id.erase(id.size() - s.size());
    }
    return id;
}

// What the phone app says about the twelve classes of the SRD (src/content/classes/classBrowse.ts CLASS_META): a role, the main ability, how
// hard it is to play and a few lines of advice. A class that is not here gets a summary from its own record.
struct ClassMeta {
    const char* id;
    const char* role;
    const char* primary;
    const char* complexity;       // Easy | Moderate | Complex
    const char* shortDescription;
    std::vector<const char*> keyMechanics;
    const char* playstyle;
    const char* recommendation;
};
const std::vector<ClassMeta>& classMetaTable() {
    static const std::vector<ClassMeta> table = {
        {"barbarian",
         "Frontline Tank",
         "Strength",
         "Easy",
         "A relentless warrior fueled by primal rage, capable of absorbing punishment and dealing devastating melee damage.",
         {"Rage", "Reckless Attack", "Danger Sense", "Brutal Critical"},
         "High durability, aggressive melee combat, simple resource management.",
         "Make Strength your highest ability score, followed by Constitution, then Dexterity."},
        {"fighter",
         "Martial Striker / Defender",
         "Strength",
         "Easy",
         "A master of weapons and armor who adapts to any combat role through fighting styles and relentless attacks.",
         {"Fighting Style", "Second Wind", "Action Surge", "Extra Attack"},
         "Flexible weapon combat with the most attacks per turn of any class.",
         "Make Strength (or Dexterity for a finesse build) your highest score, then Constitution. The Soldier background fits most fighters."},
        {"rogue",
         "Skirmisher / Skill Expert",
         "Dexterity",
         "Moderate",
         "A nimble scoundrel who strikes from the shadows, excels at skills, and avoids danger with uncanny reflexes.",
         {"Sneak Attack", "Cunning Action", "Uncanny Dodge", "Evasion"},
         "Burst single-target damage, mobility, and out-of-combat utility.",
         "Make Dexterity your highest ability score, followed by Constitution, then Charisma or Wisdom. The Criminal background suits a rogue well."},
        {"wizard",
         "Arcane Controller",
         "Intelligence",
         "Complex",
         "A scholarly spellcaster with the broadest spell list in the game, shaping the battlefield with arcane power.",
         {"Spellcasting", "Arcane Recovery", "Spellbook", "Arcane Tradition"},
         "Versatile, prepares spells daily; powerful but fragile.",
         "Make Intelligence your highest ability score, followed by Constitution, then Dexterity. The Sage background fits a wizard."},
        {"cleric",
         "Divine Support / Healer",
         "Wisdom",
         "Moderate",
         "A divine agent who heals allies, smites foes, and channels the power of a deity through domain magic.",
         {"Spellcasting", "Channel Divinity", "Divine Domain", "Destroy Undead"},
         "Flexible support with strong healing and situational damage.",
         "Make Wisdom your highest ability score, followed by Constitution, then Strength. The Acolyte background suits a cleric."},
        {"ranger",
         "Martial / Nature Half-Caster",
         "Dexterity",
         "Moderate",
         "A wilderness warrior blending weapon skill with nature magic and unmatched tracking ability.",
         {"Favored Enemy", "Natural Explorer", "Spellcasting", "Extra Attack"},
         "Ranged or two-weapon combat with utility spells.",
         "Make Dexterity your highest ability score, followed by Wisdom, then Constitution."},
        {"paladin",
         "Divine Frontline Striker",
         "Strength",
         "Moderate",
         "A holy warrior bound by an oath, channeling divine power into devastating smites and protective auras.",
         {"Divine Smite", "Lay on Hands", "Auras", "Spellcasting"},
         "Durable melee with burst radiant damage and party support.",
         "Make Strength your highest ability score, followed by Charisma, then Constitution."},
        {"sorcerer",
         "Arcane Blaster",
         "Charisma",
         "Complex",
         "An innate spellcaster who bends magic with Metamagic, drawing power from a magical bloodline.",
         {"Spellcasting", "Sorcery Points", "Metamagic", "Sorcerous Origin"},
         "Focused spell list with flexible, on-the-fly spell modification.",
         "Make Charisma your highest ability score, followed by Constitution, then Dexterity."},
        {"warlock",
         "Arcane Striker",
         "Charisma",
         "Moderate",
         "A wielder of eldritch power granted by an otherworldly patron, recharging spell slots on a short rest.",
         {"Pact Magic", "Eldritch Invocations", "Pact Boon", "Eldritch Blast"},
         "Few but powerful spell slots, reliable at-will damage.",
         "Make Charisma your highest ability score, followed by Constitution, then Dexterity."},
        {"bard",
         "Support / Face",
         "Charisma",
         "Moderate",
         "A versatile performer who inspires allies, dabbles in any skill, and borrows magic from every class.",
         {"Spellcasting", "Bardic Inspiration", "Jack of All Trades", "Expertise"},
         "Flexible support, social powerhouse, broad utility.",
         "Make Charisma your highest ability score, followed by Dexterity, then Constitution."},
        {"druid",
         "Nature Caster / Shapeshifter",
         "Wisdom",
         "Complex",
         "A guardian of nature who casts primal magic and transforms into beasts via Wild Shape.",
         {"Spellcasting", "Wild Shape", "Druid Circle"},
         "Adaptable caster with a unique shapeshifting resource.",
         "Make Wisdom your highest ability score, followed by Constitution, then Dexterity."},
        {"monk",
         "Mobile Skirmisher",
         "Dexterity",
         "Complex",
         "A martial artist who channels ki for flurries of blows, supernatural mobility, and defensive tricks.",
         {"Martial Arts", "Ki", "Unarmored Movement", "Stunning Strike"},
         "Fast, mobile melee with many small attacks and control.",
         "Make Dexterity your highest ability score, followed by Wisdom, then Constitution."},
    };
    return table;
}

// the phone app's CASTER_TYPE: Full Caster, Half Caster, Pact Magic or Martial
QString casterTypeOf(const std::string& id, const OrderedJson& record) {
    const std::string base = withoutRulesetSuffix(id);
    if (base == "bard" || base == "cleric" || base == "druid" || base == "sorcerer" || base == "wizard") return QStringLiteral("Full Caster");
    if (base == "paladin" || base == "ranger") return QStringLiteral("Half Caster");
    if (base == "warlock") return QStringLiteral("Pact Magic");
    if (base == "barbarian" || base == "fighter" || base == "monk" || base == "rogue") return QStringLiteral("Martial");
    // any other class: the casting style its record states, and without one a casting ability makes it a caster
    const std::string style = textMember(record, "spellcastingStyle");
    if (style == "half") return QStringLiteral("Half Caster");
    if (style == "pact") return QStringLiteral("Pact Magic");
    return record.is_object() && record.contains("spellcastingAbility") && record["spellcastingAbility"].is_string() ? QStringLiteral("Full Caster")
                                                                                                                     : QStringLiteral("Martial");
}

QStringList wordList(const std::vector<std::string>& words) {
    QStringList out;
    for (const auto& w : words) out << QString::fromStdString(w);
    return out;
}

// the skills a record's features make the character proficient in
QStringList grantedSkillList(const OrderedJson& record) {
    QStringList out;
    if (!record.contains("features") || !record["features"].is_array()) return out;
    for (const auto& f : record["features"]) {
        if (!f.is_object() || !f.contains("effects") || !f["effects"].is_array()) continue;
        for (const auto& e : f["effects"]) {
            if (textMember(e, "type") != "grant_proficiency") continue;
            const std::string target = textMember(e, "target");
            if (target.rfind("skill:", 0) != 0) continue;
            const QString skill = QString::fromStdString(target.substr(6));
            if (!out.contains(skill)) out << skill;
        }
    }
    return out;
}

QString ordinalOf(int n) {
    const int v = n % 100;
    if (v >= 11 && v <= 13) return QStringLiteral("%1th").arg(n);
    switch (n % 10) {
    case 1: return QStringLiteral("%1st").arg(n);
    case 2: return QStringLiteral("%1nd").arg(n);
    case 3: return QStringLiteral("%1rd").arg(n);
    }
    return QStringLiteral("%1th").arg(n);
}

QString bonusText(const OrderedJson& record) { return QString::fromStdString(abilityBonusText(record)); }

// where a record comes from: the person's own, the SRD, or content outside the SRD
QString sourceName(const ItemCatalog& content, const char* type, const OrderedJson& record, bool is2024) {
    if (content.isHomebrew(type, textMember(record, "id"))) return QStringLiteral("Homebrew");
    const std::string sourceId = textMember(objectOrEmpty(record, "provenance"), "sourceId");
    // `srd` on a record means the 5.1 document only: what comes from the 5.2 one says so by its source
    if ((!flagMember(record, "srd", true) && sourceId.rfind("srd-", 0) != 0) || sourceId.find("non-srd") != std::string::npos) return QStringLiteral("Non-SRD");
    return is2024 ? QStringLiteral("SRD 5.2") : QStringLiteral("SRD 5.1");
}

// a species with its subraces, for what they give together
std::vector<OrderedJson> withSubraces(const ItemCatalog& content, const OrderedJson& species) {
    std::vector<OrderedJson> out = {species};
    for (const OrderedJson* subrace : content.subracesOf(textMember(species, "id"))) out.push_back(*subrace);
    return out;
}

QStringList textList(const OrderedJson& record, const char* key) {
    QStringList out;
    for (const auto& v : arrayOrEmpty(record, key))
        if (v.is_string()) out << QString::fromStdString(v.get<std::string>());
    return out;
}

} // namespace

QVariantMap CharacterCreation::creationOptions(const QString& rulesetId) const {
    const std::string ruleset = rulesetId.toStdString();
    auto nameOf = [](const OrderedJson& record, const std::string& id) {
        return record.contains("name") && record["name"].is_string() ? QString::fromStdString(record["name"].get<std::string>()) : prettify(id);
    };
    QVariantList species, classes, backgrounds;
    const bool is2024 = ruleset == "dnd5e-2024";
    const ItemCatalog& content = vm_.content();
    auto firstDescription = [](const OrderedJson& record) {
        if (record.contains("features") && record["features"].is_array()) {
            for (const auto& f : record["features"]) {
                if (f.is_object() && f.contains("description") && f["description"].is_string()) {
                    QString text = QString::fromStdString(f["description"].get<std::string>()).simplified();
                    if (text.size() > 96) text = text.left(93).trimmed() + QStringLiteral("\u2026");
                    return text;
                }
            }
        }
        return QString();
    };
    for (const OrderedJson* r : vm_.content().recordsFor("race", ruleset)) {
        const std::string id = textMember(*r, "id");
        species.push_back(QVariantMap{
            {"id", QString::fromStdString(id)},
            {"name", nameOf(*r, id)},
            {"summary", wordList(otherFeatureNames(*r)).mid(0, 4).join(QStringLiteral(" \u00b7 "))},
            {"bonus", bonusText(*r)},
            {"source", sourceName(content, "race", *r, is2024)},
            {"imageUri", pictureIn(*r, "imageUri")},
            {"bonusAbilities", wordList(abilitiesRaised(withSubraces(content, *r)))},
            {"gives", wordList(speciesGives(withSubraces(content, *r)))},
            {"size", QString::fromStdString(textMember(*r, "size"))},
            {"movement", wordList(movementTypesOf(*r))},
            {"darkvision", givesDarkvision(*r)},
            {"hasSubraces", !vm_.content().subracesOf(id).empty() || (r->contains("subraces") && (*r)["subraces"].is_array() && !(*r)["subraces"].empty())}});
    }
    for (const OrderedJson* r : vm_.content().recordsFor("background", ruleset)) {
        const std::string id = textMember(*r, "id");
        backgrounds.push_back(QVariantMap{{"id", QString::fromStdString(id)},
                                          {"name", nameOf(*r, id)},
                                          {"summary", firstDescription(*r)},
                                          {"bonus", bonusText(*r)},
                                          {"source", sourceName(content, "background", *r, is2024)},
                                          {"imageUri", pictureIn(*r, "imageUri")},
                                          {"skills", grantedSkillList(*r)},
                                          {"bonusAbilities", wordList(abilitiesRaised({*r}))},
                                          {"tools", r->contains("toolProficiencies") && (*r)["toolProficiencies"].is_array() ? [&] {
                                               QStringList tools;
                                               for (const auto& t : (*r)["toolProficiencies"])
                                                   if (t.is_string()) tools << prettify(t.get<std::string>());
                                               return tools;
                                           }()
                                                                                                                             : QStringList()}});
    }
    for (const OrderedJson* c : vm_.content().classesFor(ruleset)) {
        const std::string id = textMember(*c, "id");
        const OrderedJson progression = classProgression(*c);
        int hitDie = 0;
        const int subclassLevel = subclassUnlockLevel(*c);
        if (progression.contains("entries") && progression["entries"].is_array()) {
            for (const auto& entry : progression["entries"]) {
                if (hitDie == 0 && intMember(entry, "level") == 1) hitDie = intMember(entry, "hpDie");
            }
        }
        QStringList saves;
        if (c->contains("savingThrows") && (*c)["savingThrows"].is_array()) {
            for (const auto& s : (*c)["savingThrows"])
                if (s.is_string()) saves << QString::fromStdString(s.get<std::string>()).toUpper();
        }
        QString summary;
        if (hitDie > 0) summary = QStringLiteral("d%1 hit die").arg(hitDie);
        if (!saves.isEmpty())
            summary += (summary.isEmpty() ? QString() : QStringLiteral(" \u00b7 ")) + QStringLiteral("saves ") + saves.join(QStringLiteral(", "));
        classes.push_back(QVariantMap{{"id", QString::fromStdString(id)},
                                      {"name", nameOf(*c, id)},
                                      {"hitDie", hitDie},
                                      {"subclassLevel", subclassLevel},
                                      {"summary", summary},
                                      {"source", sourceName(content, "class", *c, is2024)},
                                      {"casterType", casterTypeOf(id, *c)},
                                      {"armor", textList(*c, "armorProfs")},
                                      {"weapons", textList(*c, "weaponProfs")},
                                      {"imageUri", pictureIn(*c, "imageUri")},
                                      {"saves", [&] {
                                           QStringList lower;
                                           for (const auto& s : saves) lower << s.toLower();
                                           return lower;
                                       }()}});
    }
    // what a person made or imported for other rules, by kind: the lists say that it is there and why it is not shown
    QVariantMap otherRules;
    for (const char* type : {"race", "background", "class"}) {
        const auto listed = [&](const std::string& of) { return std::string(type) == "class" ? content.classesFor(of) : content.recordsFor(type, of); };
        const std::vector<const OrderedJson*> here = listed(ruleset);
        QVariantList rows;
        for (const QVariant& declared : RulesetService::instance().playable()) {
            const QVariantMap other = declared.toMap();
            const std::string otherId = other["id"].toString().toStdString();
            if (otherId == ruleset) continue;
            const std::vector<const OrderedJson*> there = listed(otherId);
            const auto count = std::count_if(there.begin(), there.end(), [&](const OrderedJson* r) {
                return std::find(here.begin(), here.end(), r) == here.end() && !sourceName(content, type, *r, false).startsWith(QStringLiteral("SRD"));
            });
            if (count > 0) rows.push_back(QVariantMap{{"count", static_cast<int>(count)}, {"label", other["label"]}});
        }
        otherRules[type] = rows;
    }
    return QVariantMap{{"species", species}, {"classes", classes}, {"backgrounds", backgrounds}, {"otherRules", otherRules}};
}

QVariantList CharacterCreation::subracesFor(const QString& raceId) const {
    QVariantList out;
    // a subrace kept in its species' record comes from where the species does
    const OrderedJson* species = vm_.content().findRecord("race", raceId.toStdString());
    const QString speciesSource = species ? sourceName(vm_.content(), "race", *species, textMember(*species, "rulesetId") == "dnd5e-2024") : QString();
    for (const OrderedJson* sr : vm_.content().subracesOf(raceId.toStdString())) {
        const std::string id = textMember(*sr, "id");
        const QString name = sr->contains("name") && (*sr)["name"].is_string() ? QString::fromStdString((*sr)["name"].get<std::string>()) : prettify(id);
        // what it gives, for the Builder to show under the choice: the ability bonuses and each trait with its text
        QVariantList traits;
        if (sr->contains("features") && (*sr)["features"].is_array()) {
            for (const auto& f : (*sr)["features"]) {
                if (!f.is_object() || !f.contains("name") || !f["name"].is_string() || onlyRaisesAbilities(f)) continue;
                traits << QVariantMap{{"name", QString::fromStdString(f["name"].get<std::string>())},
                                      {"text", f.contains("description") && f["description"].is_string()
                                                   ? QString::fromStdString(f["description"].get<std::string>())
                                                   : QString()}};
            }
        }
        out.push_back(QVariantMap{{"id", QString::fromStdString(id)},
                                  {"name", name},
                                  {"bonus", bonusText(*sr)},
                                  {"traits", traits},
                                  {"source", vm_.content().isHomebrew("subrace", id) || sr->contains("provenance")
                                                 ? sourceName(vm_.content(), "subrace", *sr, textMember(*sr, "rulesetId") == "dnd5e-2024")
                                                 : speciesSource},
                                  {"gives", wordList(subraceOwnTraits(*sr))}});
    }
    return out;
}

namespace {

// the abilities of a record the player raises, as the pages read them; nothing when it asks for none
QVariant raisesOf(const OrderedJson& record) {
    const auto asked = flexibleBonusOf(record);
    if (!asked) return {};
    QStringList abilities;
    for (const auto& a : asked->abilities) abilities << QString::fromStdString(a);
    QVariantList ways;
    for (const auto& way : asked->ways) ways.push_back(QVariantList(way.begin(), way.end()));
    return QVariantMap{{"prompt", QString::fromStdString(asked->prompt)}, {"abilities", abilities}, {"ways", ways}};
}

}   // namespace

QVariantMap CharacterCreation::speciesAsks(const QString& raceId, const QString& subraceId) const {
    QVariantMap out;
    const OrderedJson* species = vm_.content().findRecord("race", raceId.toStdString());
    if (!species) return out;
    const OrderedJson* subrace = nullptr;
    for (const OrderedJson* s : vm_.content().subracesOf(raceId.toStdString())) {
        if (textMember(*s, "id") == subraceId.toStdString()) subrace = s;
    }
    if (const QVariant raises = raisesOf(speciesAsking(*species, subrace, "flexibleAsi")); raises.isValid()) out["raises"] = raises;
    if (const OrderedJson* ancestry = objectMember(speciesAsking(*species, subrace, "ancestryChoice"), "ancestryChoice")) {
        QVariantList options;
        for (const auto& o : arrayOrEmpty(*ancestry, "options")) {
            options.push_back(QVariantMap{{"id", QString::fromStdString(textMember(o, "id"))},
                                          {"name", QString::fromStdString(textMember(o, "name"))},
                                          {"text", QString::fromStdString(textMember(o, "blurb"))}});
        }
        out["ancestry"] = QVariantMap{{"prompt", QString::fromStdString(textMember(*ancestry, "prompt"))}, {"options", options}};
    }
    return out;
}

QVariantMap CharacterCreation::backgroundAsks(const QString& backgroundId) const {
    QVariantMap out;
    const OrderedJson* background = vm_.content().findRecord("background", backgroundId.toStdString());
    if (!background) return out;
    if (const QVariant raises = raisesOf(*background); raises.isValid()) out["raises"] = raises;
    return out;
}

QVariantList CharacterCreation::subclassesFor(const QString& classId) const {
    QVariantList out;
    for (const OrderedJson* sub : vm_.content().subclassesOf(classId.toStdString())) {
        const std::string id = textMember(*sub, "id");
        const QString name = sub->contains("name") && (*sub)["name"].is_string() ? QString::fromStdString((*sub)["name"].get<std::string>()) : prettify(id);
        // what it gives, as the first few features it grants by name: enough to tell the subclasses apart in a list
        QStringList features;
        if (sub->contains("entries") && (*sub)["entries"].is_array()) {
            for (const auto& entry : (*sub)["entries"]) {
                if (!entry.contains("grants") || !entry["grants"].is_array()) continue;
                for (const auto& grant : entry["grants"]) {
                    if (textMember(grant, "kind") != "feature" || !grant.contains("value") || !grant["value"].is_object()) continue;
                    const std::string featureName = textMember(grant["value"], "name");
                    if (!featureName.empty() && features.size() < 3) features << QString::fromStdString(featureName);
                }
            }
        }
        out.push_back(QVariantMap{{"id", QString::fromStdString(id)},
                                  {"name", name},
                                  {"summary", features.join(QStringLiteral(", "))},
                                  {"source", sourceName(vm_.content(), "subclass", *sub, textMember(*sub, "rulesetId") == "dnd5e-2024")},
                                  {"adds", wordList(subclassAdditions(*sub))}});
    }
    return out;
}

namespace {

// what a set of house rules changes from the book, most telling first, for the Builder's card ("Ability scores up to 30 · Hit points rolled");
// `book` is the same edition with no house rules (a 2024 long rest already gives back every hit die)
QString houseRuleSummary(const EffectiveRules& r, const EffectiveRules& book) {
    QStringList bits;
    if (r.maxAbilityScore != book.maxAbilityScore)
        bits << (r.maxAbilityScore ? QStringLiteral("Ability scores up to %1").arg(*r.maxAbilityScore) : QStringLiteral("No cap on ability scores"));
    if (r.hpMode == "rolled") bits << QStringLiteral("Hit points rolled");
    else if (r.hpMode == "max") bits << QStringLiteral("Maximum hit points");
    if (r.hpMinHalfDie) bits << QStringLiteral("Hit point rolls never below half");
    if (r.abilityGenerationMode == "pointbuy") bits << QStringLiteral("Scores by point buy");
    else if (r.abilityGenerationMode == "roll") bits << QStringLiteral("Scores rolled");
    else if (r.abilityGenerationMode == "manual") bits << QStringLiteral("Scores typed in");
    if (r.pointBuy.budget != book.pointBuy.budget) bits << QStringLiteral("Point buy of %1").arg(r.pointBuy.budget);
    if (!r.featsEnabled) bits << QStringLiteral("No feats");
    else if (r.featAtCreation) bits << QStringLiteral("A feat at creation");
    if (r.bonusFeatEveryLevel) bits << QStringLiteral("Bonus feats");
    if (r.asiMode == "asi_only") bits << QStringLiteral("Improvements give scores only");
    else if (r.asiMode == "feat_only") bits << QStringLiteral("Improvements give feats only");
    else if (r.asiMode == "both") bits << QStringLiteral("Improvements give scores and a feat");
    if (!r.allowMulticlass) bits << QStringLiteral("One class only");
    else if (!r.multiclassPrerequisites) bits << QStringLiteral("Any class may be added");
    if (r.fullHitDiceOnLongRest && !book.fullHitDiceOnLongRest) bits << QStringLiteral("All hit dice back on a long rest");
    if (r.deathSavesPersist) bits << QStringLiteral("Death save failures carry over");
    if (r.lockPlayerFreeEdit) bits << QStringLiteral("Free Edit locked");
    return bits.isEmpty() ? QStringLiteral("Nothing changed from the book") : bits.join(QStringLiteral(" · "));
}

} // namespace

QVariantList CharacterCreation::creationProfiles(const QString& rulesetId) const {
    QVariantList out;
    const std::vector<RuleProfile> profiles = vm_.allRuleProfiles();
    for (const auto& p : profiles) {
        if (!isRuleProfileCompatible(p, rulesetId.toStdString())) continue;
        const EffectiveRules rules = effectiveRulesFor(p.id, rulesetId.toStdString(), profiles, vm_.rules_->hpMode().toStdString());
        out.push_back(QVariantMap{{"id", QString::fromStdString(p.id)},
                                  {"name", QString::fromStdString(p.name)},
                                  {"preset", isPresetProfileId(p.id)},
                                  {"summary", houseRuleSummary(rules, effectiveRulesFor(std::string(), rulesetId.toStdString(), {}, "fixed"))}});
    }
    return out;
}

QVariantMap CharacterCreation::pointBuyFor(const QString& profileId, const QString& rulesetId) const {
    const PointBuyConfig config =
        effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString()).pointBuy;
    QVariantMap costs;
    for (const auto& [score, cost] : config.costs) costs.insert(QString::number(score), cost);
    return QVariantMap{{"budget", config.budget}, {"minimum", config.minimum}, {"maximum", config.maximum}, {"costs", costs}};
}

namespace {

std::map<std::string, int> scoresOf(const QVariantMap& map) {
    std::map<std::string, int> out;
    for (auto it = map.begin(); it != map.end(); ++it) out[it.key().toStdString()] = it.value().toInt();
    return out;
}

QVariantMap scoreVariantsOf(const std::map<std::string, int>& scores) {
    QVariantMap out;
    for (const auto& [ability, score] : scores) out.insert(QString::fromStdString(ability), score);
    return out;
}

} // namespace

int CharacterCreation::abilityModifierOf(int score) const { return abilityModifier(score); }

int CharacterCreation::hitPointEstimate(int hitDie, int level, int abilityScore, const QString& profileId, const QString& rulesetId) const {
    const EffectiveRules rules = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    return estimateHitPoints(hitDie, level, abilityModifier(abilityScore), rules.hpMode);
}

QVariantMap CharacterCreation::pointBuyStart(const QString& profileId, const QString& rulesetId) const {
    const PointBuyConfig config =
        effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString()).pointBuy;
    return scoreVariantsOf(minimumPointBuyScores(config));
}

QVariantMap CharacterCreation::pointBuyStatus(const QVariantMap& scores, const QString& profileId, const QString& rulesetId) const {
    const PointBuyConfig config =
        effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString()).pointBuy;
    const PointBuyResult result = validatePointBuy(scoresOf(scores), config);
    return QVariantMap{{"valid", result.valid}, {"spent", result.spent}, {"remaining", result.remaining}, {"reason", QString::fromStdString(result.reason)}};
}

QVariantMap CharacterCreation::pointBuyStep(const QVariantMap& scores, const QString& ability, int delta, const QString& profileId,
                                            const QString& rulesetId) const {
    const PointBuyConfig config =
        effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString()).pointBuy;
    return scoreVariantsOf(adjustPointBuy(scoresOf(scores), ability.toStdString(), delta, config));
}

QVariantMap CharacterCreation::creationRules(const QString& profileId, const QString& rulesetId) const {
    const EffectiveRules rules = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    return QVariantMap{{"featAtCreation", rules.featAtCreation},
                       {"featsEnabled", rules.featsEnabled},
                       {"freeFeat", rules.featAtCreation && rules.featsEnabled},
                       {"abilityMode", QString::fromStdString(rules.abilityGenerationMode)},
                       {"rollsHitPoints", rules.hpMode == "rolled"},
                       {"allowMulticlass", rules.allowMulticlass},
                       {"maxAbilityScore", rules.maxAbilityScore ? QVariant(*rules.maxAbilityScore) : QVariant::fromValue(nullptr)}};   // null: no cap
}

QVariantList CharacterCreation::rollAbilityScores() {
    QVariantList out;
    for (int value : rollAbilityScoreSet(vm_.rng_)) out.push_back(value);   // this window's own generator, so a roll is not meant to repeat
    return out;
}

bool CharacterCreation::rollSetValid(const QVariantMap& scores, const QVariantList& rolled) const {
    std::map<std::string, int> have;
    for (auto it = scores.begin(); it != scores.end(); ++it) have[it.key().toStdString()] = it.value().toInt();
    std::vector<int> want;
    for (const QVariant& v : rolled) want.push_back(v.toInt());
    return rolledScoresMatch(have, want);
}

CharacterSpec creationSpecFrom(const QVariantMap& values) {
    CharacterSpec spec;
    spec.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    spec.name = values.value("name").toString().trimmed().toStdString();
    spec.rulesetId = values.value("rulesetId", QStringLiteral("dnd5e-2014")).toString().toStdString();
    spec.classId = values.value("classId").toString().toStdString();
    spec.raceId = values.value("raceId").toString().toStdString();
    spec.backgroundId = values.value("backgroundId").toString().toStdString();
    spec.level = values.value("level", 1).toInt();
    spec.subclassId = values.value("subclassId").toString().toStdString();
    spec.subraceId = values.value("subraceId").toString().toStdString();
    spec.ancestryId = values.value("ancestryId").toString().toStdString();
    for (const QString& a : values.value("speciesAbilities").toStringList()) spec.speciesAbilities.push_back(a.toStdString());
    for (const QString& a : values.value("backgroundAbilities").toStringList()) spec.backgroundAbilities.push_back(a.toStdString());
    const QVariantMap stats = values.value("stats").toMap();
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        spec.stats[ability] = stats.value(QString::fromLatin1(ability), 10).toInt();
    }
    spec.scoreMethod = values.value("scoreMethod").toString().toStdString();
    for (const QVariant& extra : values.value("extraClasses").toList()) {
        const QVariantMap m = extra.toMap();
        spec.extraClasses.push_back({m.value("classId").toString().toStdString(), m.value("level", 1).toInt(), m.value("subclassId").toString().toStdString()});
    }
    for (const QVariant& roll : values.value("hpRolls").toList()) spec.hpRolls.push_back(roll.toInt());
    return spec;
}

QVariantList CharacterCreation::creationLevels(const QVariantMap& values) const {
    QVariantList out;
    const OrderedJson plan = describeCreationLevelsUnderProfile(creationSpecFrom(values), values.value("ruleProfileId").toString().toStdString(),
                                                                vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString(), vm_.content());
    for (const auto& row : plan) {
        QStringList features, choices;
        for (const auto& f : row["features"]) features << QString::fromStdString(f.get<std::string>());
        for (const auto& c : row["choices"]) choices << QString::fromStdString(c.get<std::string>());
        out.push_back(QVariantMap{{"level", intMember(row, "level")},
                                  {"classId", QString::fromStdString(textMember(row, "classId"))},
                                  {"classLevel", intMember(row, "classLevel")},
                                  {"hitPoints", intMember(row, "hitPoints")},
                                  {"features", features},
                                  {"choices", choices}});
    }
    return out;
}

int CharacterCreation::rollHitDie(int die) { return grimoire::rollHitDie(die, vm_.rng_); }

namespace {

// A class's role in words ("Divine Support / Healer") is also kept as groups, so that a page can colour them: a spellcaster is one colour wherever it is shown. The order is the
// order of the groups below, not of the words.
QVariantList roleTagsOf(const QString& role) {
    struct Group {
        const char* key;
        const char* label;
        std::vector<const char*> words;
    };
    static const std::vector<Group> groups = {
        {"spellcaster", "Spellcaster", {"arcane", "divine", "caster"}}, {"frontline", "Frontline", {"frontline", "tank", "defender"}},
        {"damage", "Damage", {"striker", "blaster", "martial"}},        {"support", "Support", {"support", "healer", "face"}},
        {"control", "Control", {"controller", "shapeshifter"}},         {"utility", "Utility", {"skirmisher", "skill expert"}},
    };
    QVariantList out;
    const QString lower = role.toLower();
    for (const auto& g : groups) {
        for (const char* w : g.words) {
            if (lower.contains(QString::fromLatin1(w))) {
                out << QVariantMap{{"group", QString::fromLatin1(g.key)}, {"label", QString::fromLatin1(g.label)}};
                break;
            }
        }
    }
    return out;
}

// "Strength", "Dexterity & Wisdom" -> [{name, key}], the key being the ability's short form
QVariantList primaryAbilitiesOf(const QString& primary) {
    static const QMap<QString, QString> keys = {{"strength", "str"}, {"dexterity", "dex"}, {"constitution", "con"}, {"intelligence", "int"},
                                                {"wisdom", "wis"},   {"charisma", "cha"},  {"str", "str"},          {"dex", "dex"},
                                                {"con", "con"},      {"int", "int"},       {"wis", "wis"},          {"cha", "cha"}};
    static const QMap<QString, QString> names = {{"str", "Strength"},     {"dex", "Dexterity"}, {"con", "Constitution"},
                                                 {"int", "Intelligence"}, {"wis", "Wisdom"},    {"cha", "Charisma"}};
    QVariantList out;
    for (const QString& part : primary.split(QRegularExpression(QStringLiteral("\\s*(?:&|/|,|\\band\\b|\\bor\\b)\\s*")), Qt::SkipEmptyParts)) {
        const QString key = keys.value(part.trimmed().toLower());
        if (key.isEmpty()) continue;
        out << QVariantMap{{"name", names.value(key)}, {"key", key}};
    }
    return out;
}

// What a species' traits do, from their effects, in the words a detail page shows: its speed, senses, resistances and immunities, and what it is proficient in. Official records
// keep these in the traits' effects and not in fields of the record.
struct SpeciesEffects {
    QString speed, senses, resistances, immunities, proficiencies;
};
SpeciesEffects effectsOfSpecies(const OrderedJson& record) {
    SpeciesEffects out;
    QStringList senses, resistances, immunities, proficiencies;
    if (!record.contains("features") || !record["features"].is_array()) return out;
    for (const auto& f : record["features"]) {
        if (!f.is_object() || !f.contains("effects") || !f["effects"].is_array()) continue;
        for (const auto& e : f["effects"]) {
            if (!e.is_object()) continue;
            const std::string type = textMember(e, "type");
            const std::string target = textMember(e, "target");
            if (type == "stat_modifier" && target == "speed" && e.contains("value") && e["value"].is_number()) {
                const int v = static_cast<int>(e["value"].get<double>());
                out.speed = textMember(e, "operation") == "set" ? QStringLiteral("%1 feet").arg(v) : QStringLiteral("%1%2 feet").arg(v >= 0 ? "+" : "").arg(v);
            } else if (type == "grant_sense") {
                const QString range = e.contains("senseRange") && e["senseRange"].is_number()
                                          ? QStringLiteral(" %1 ft").arg(static_cast<int>(e["senseRange"].get<double>()))
                                          : QString();
                senses << prettify(textMember(e, "senseType")) + range;
            } else if (type == "grant_resistance") {
                resistances << prettify(target);
            } else if (type == "grant_immunity") {
                immunities << prettify(target);
            } else if (type == "grant_proficiency") {
                const size_t colon = target.find(':');
                proficiencies << prettify(colon == std::string::npos ? target : target.substr(colon + 1));
            }
        }
    }
    senses.removeDuplicates();
    resistances.removeDuplicates();
    immunities.removeDuplicates();
    proficiencies.removeDuplicates();
    out.senses = senses.join(QStringLiteral(", "));
    out.resistances = resistances.join(QStringLiteral(", "));
    out.immunities = immunities.join(QStringLiteral(", "));
    out.proficiencies = proficiencies.join(QStringLiteral(", "));
    return out;
}

// a member that is a string, else empty
QString str(const OrderedJson& o, const char* key) {
    return o.is_object() && o.contains(key) && o[key].is_string() ? QString::fromStdString(o[key].get<std::string>()) : QString();
}

}   // namespace

// the summary of a species, background or class: its title, facts and sections; false when there is no such record
bool CharacterCreation::creationSummary(const QString& kind, const QString& id, QVariantMap& out) const {
    QVariantList facts, sections;
    auto fact = [&](const QString& label, const QString& value) {
        if (!value.trimmed().isEmpty()) facts << QVariantMap{{"label", label}, {"value", value}};
    };
    auto section = [&](const QString& title, const QString& text) {
        if (!text.trimmed().isEmpty()) sections << QVariantMap{{"title", title}, {"text", text.trimmed()}};
    };
    auto joined = [](const OrderedJson& list) {
        QStringList parts;
        if (list.is_array()) {
            for (const auto& v : list)
                if (v.is_string()) parts << prettify(v.get<std::string>());
        }
        return parts.join(QStringLiteral(", "));
    };
    // "+2 DEX, +1 INT" from the features' stat modifiers
    auto addFeatures = [&](const OrderedJson& record, const QString& prefix) {
        if (!record.contains("features") || !record["features"].is_array()) return;
        for (const auto& f : record["features"]) {
            if (!f.is_object()) continue;
            section(prefix + str(f, "name"), str(f, "description"));
        }
    };

    if (kind == QStringLiteral("species")) {
        const OrderedJson* r = vm_.content().findRecord("race", id.toStdString());
        if (!r) return false;
        out["title"] = str(*r, "name");
        out["description"] = str(*r, "description");
        const SpeciesEffects effects = effectsOfSpecies(*r);
        fact(QStringLiteral("Ability scores"), bonusText(*r));
        fact(QStringLiteral("Size"), str(*r, "size"));
        fact(QStringLiteral("Speed"), effects.speed);
        if (r->contains("languages")) fact(QStringLiteral("Languages"), joined((*r)["languages"]));
        fact(QStringLiteral("Senses"), effects.senses);
        fact(QStringLiteral("Resistances"), effects.resistances);
        fact(QStringLiteral("Immunities"), effects.immunities);
        fact(QStringLiteral("Proficiencies"), effects.proficiencies);
        addFeatures(*r, QString());
        QStringList subraceNames;
        for (const OrderedJson* sub : vm_.content().subracesOf(id.toStdString())) {
            const QString name = str(*sub, "name");
            subraceNames << name;
            const QString bonus = bonusText(*sub);
            if (!bonus.isEmpty()) section(name, QStringLiteral("Ability scores: ") + bonus);
            if (sub->contains("languages")) section(name, QStringLiteral("Languages: ") + joined((*sub)["languages"]));
            addFeatures(*sub, name + QStringLiteral(" \u00b7 "));
        }
        out["subtitle"] = subraceNames.isEmpty() ? QString() : QStringLiteral("Subraces: ") + subraceNames.join(QStringLiteral(", "));
    } else if (kind == QStringLiteral("background")) {
        const OrderedJson* r = vm_.content().findRecord("background", id.toStdString());
        if (!r) return false;
        out["title"] = str(*r, "name");
        fact(QStringLiteral("Ability scores"), bonusText(*r));
        if (r->contains("toolProficiencies")) fact(QStringLiteral("Tools"), joined((*r)["toolProficiencies"]));
        OrderedJson languages = backgroundLanguages(*r);
        for (const auto& pick : arrayOrEmpty(*r, "pendingChoices")) {
            if (textMember(pick, "kind") == "language") languages.push_back(textMember(pick, "prompt"));
        }
        fact(QStringLiteral("Languages"), joined(languages));
        addFeatures(*r, QString());
    } else if (kind == QStringLiteral("class")) {
        const OrderedJson* c = vm_.content().findClass(id.toStdString());
        if (!c) return false;
        out["title"] = str(*c, "name");
        const int die =
            c->contains("hitDie") ? (c->at("hitDie").is_number() ? c->at("hitDie").get<int>() : std::atoi(str(*c, "hitDie").toUtf8().constData())) : 0;
        if (die > 0) fact(QStringLiteral("Hit die"), QStringLiteral("d%1").arg(die));
        if (c->contains("savingThrows") && (*c)["savingThrows"].is_array()) {
            QStringList saves;
            for (const auto& s : (*c)["savingThrows"])
                if (s.is_string()) saves << QString::fromStdString(s.get<std::string>()).toUpper();
            fact(QStringLiteral("Saving throws"), saves.join(QStringLiteral(", ")));
        }
        if (c->contains("armorProfs")) fact(QStringLiteral("Armor"), joined((*c)["armorProfs"]));
        if (c->contains("weaponProfs")) fact(QStringLiteral("Weapons"), joined((*c)["weaponProfs"]));
        if (c->contains("toolProfs")) fact(QStringLiteral("Tools"), joined((*c)["toolProfs"]));
        const QString casting = str(*c, "spellcastingAbility");
        if (!casting.isEmpty()) fact(QStringLiteral("Spellcasting"), casting.toUpper());
        out["subtitle"] = QStringLiteral("What it gives, level by level");
        const OrderedJson progression = classProgression(*c);
        if (progression.contains("entries") && progression["entries"].is_array()) {
            std::vector<const OrderedJson*> entries;
            for (const auto& e : progression["entries"]) entries.push_back(&e);
            std::sort(entries.begin(), entries.end(),
                      [](const OrderedJson* a, const OrderedJson* b) { return intMember(*a, "level") < intMember(*b, "level"); });
            QStringList improvementLevels;
            int subclassAt = 0;
            for (const OrderedJson* e : entries) {
                const int level = intMember(*e, "level");
                if (e->contains("choices") && (*e)["choices"].is_array()) {
                    for (const auto& ch : (*e)["choices"]) {
                        const std::string choiceKind = textMember(ch, "kind");
                        if (choiceKind == "asi") improvementLevels << QString::number(level);
                        else if (choiceKind == "subclass" && subclassAt == 0) subclassAt = level;
                    }
                }
                if (!e->contains("grants") || !(*e)["grants"].is_array()) continue;
                for (const auto& g : (*e)["grants"]) {
                    if (textMember(g, "kind") != "feature" || !g.contains("value")) continue;
                    section(QStringLiteral("Level %1 \u00b7 %2").arg(level).arg(str(g["value"], "name")), str(g["value"], "description"));
                }
                // the skills it offers at the first level
                if (level == 1 && e->contains("choices") && (*e)["choices"].is_array()) {
                    for (const auto& ch : (*e)["choices"]) {
                        if (textMember(ch, "kind") == "skill") fact(QStringLiteral("Skills"), str(ch, "prompt"));
                    }
                }
            }
            if (subclassAt > 0) fact(QStringLiteral("Subclass"), QStringLiteral("at level %1").arg(subclassAt));
            if (!improvementLevels.isEmpty())
                fact(QStringLiteral("Ability improvements"), QStringLiteral("levels ") + improvementLevels.join(QStringLiteral(", ")));
        }
    }
    out["facts"] = facts;
    out["sections"] = sections;
    return true;
}

// the layers: a summary, the features one at a time, and for a class the table of levels
void CharacterCreation::creationLayers(const QString& kind, const QString& id, QVariantMap& out) const {
    auto featureList = [&](const OrderedJson& record) {
        QVariantList list;
        if (record.contains("features") && record["features"].is_array()) {
            for (const auto& f : record["features"]) {
                if (!f.is_object() || str(f, "name").isEmpty()) continue;
                list << QVariantMap{{"name", str(f, "name")},
                                    {"text", str(f, "description")},
                                    {"tags", tagsOfFeature(str(f, "description"))},
                                    {"onlyAbilities", onlyRaisesAbilities(f)}};
            }
        }
        return list;
    };
    if (kind == QStringLiteral("species")) {
        if (const OrderedJson* r = vm_.content().findRecord("race", id.toStdString())) {
            out["traits"] = featureList(*r);
            QVariantList subs;
            for (const OrderedJson* sub : vm_.content().subracesOf(id.toStdString())) {
                subs << QVariantMap{{"name", str(*sub, "name")}, {"bonus", bonusText(*sub)}, {"traits", featureList(*sub)}};
            }
            out["subraces"] = subs;
        }
    } else if (kind == QStringLiteral("background")) {
        if (const OrderedJson* r = vm_.content().findRecord("background", id.toStdString())) out["traits"] = featureList(*r);
    } else if (kind == QStringLiteral("class")) {
        if (const OrderedJson* c = vm_.content().findClass(id.toStdString())) {
            const std::string base = withoutRulesetSuffix(id.toStdString());
            const ClassMeta* authored = nullptr;
            for (const auto& m : classMetaTable())
                if (base == m.id) authored = &m;
            const OrderedJson progression = classProgression(*c);
            QVariantList featuresOut, tableOut;
            QStringList firstNames;
            if (progression.contains("entries") && progression["entries"].is_array()) {
                std::vector<const OrderedJson*> entries;
                for (const auto& e : progression["entries"]) entries.push_back(&e);
                std::sort(entries.begin(), entries.end(),
                          [](const OrderedJson* a, const OrderedJson* b) { return intMember(*a, "level") < intMember(*b, "level"); });
                for (const OrderedJson* e : entries) {
                    const int level = intMember(*e, "level");
                    QStringList names;
                    bool improvement = false;
                    if (e->contains("grants") && (*e)["grants"].is_array()) {
                        for (const auto& g : (*e)["grants"]) {
                            if (textMember(g, "kind") != "feature" || !g.contains("value")) continue;
                            const QString name = str(g["value"], "name");
                            if (name.isEmpty()) continue;
                            names << name;
                            if (firstNames.size() < 4) firstNames << name;
                            featuresOut << QVariantMap{{"name", name},
                                                       {"level", level},
                                                       {"text", str(g["value"], "description")},
                                                       {"tags", tagsOfFeature(str(g["value"], "description"))}};
                        }
                    }
                    if (e->contains("choices") && (*e)["choices"].is_array()) {
                        for (const auto& ch : (*e)["choices"])
                            if (textMember(ch, "kind") == "asi") improvement = true;
                    }
                    // the spell slots at this level, every tier: "4 \u00d7 1st, 2 \u00d7 2nd" in words, and the numbers by tier for a table of columns (1st, 2nd, ...)
                    QStringList slotWords;   // not "slots": that is a Qt keyword
                    QVariantList slotTiers;
                    const std::vector<int> row = classSpellSlotsAtLevel(id.toStdString(), level, &vm_.content());
                    int highest = 0;
                    for (int tier = 1; tier <= static_cast<int>(row.size()); ++tier) {
                        if (row[static_cast<size_t>(tier - 1)] > 0) highest = tier;
                    }
                    for (int tier = 1; tier <= highest; ++tier) {
                        const int count = row[static_cast<size_t>(tier - 1)];
                        slotTiers << count;
                        if (count > 0) slotWords << QStringLiteral("%1 \u00d7 %2").arg(count).arg(ordinalOf(tier));
                    }
                    tableOut << QVariantMap{{"level", level},
                                            {"features", names},
                                            {"improvement", improvement},
                                            {"slots", slotWords.join(QStringLiteral(", "))},
                                            {"slotTiers", slotTiers}};
                }
            }
            out["features"] = featuresOut;
            out["progression"] = tableOut;
            QVariantMap meta;
            if (authored) {
                QStringList mech;
                for (const char* m : authored->keyMechanics) mech << QString::fromUtf8(m);
                meta = QVariantMap{{"role", QString::fromUtf8(authored->role)},
                                   {"primary", QString::fromUtf8(authored->primary)},
                                   {"complexity", QString::fromUtf8(authored->complexity)},
                                   {"description", QString::fromUtf8(authored->shortDescription)},
                                   {"keyMechanics", mech},
                                   {"playstyle", QString::fromUtf8(authored->playstyle)},
                                   {"recommendation", QString::fromUtf8(authored->recommendation)}};
            } else {
                // a class the phone app has no words for: what can be said from its own record
                const bool caster = casterTypeOf(id.toStdString(), *c) != QStringLiteral("Martial");
                const int die =
                    c->contains("hitDie") ? (c->at("hitDie").is_number() ? c->at("hitDie").get<int>() : std::atoi(str(*c, "hitDie").toUtf8().constData())) : 0;
                QString primary = str(*c, "spellcastingAbility");
                if (primary.isEmpty() && c->contains("savingThrows") && (*c)["savingThrows"].is_array() && !(*c)["savingThrows"].empty() &&
                    (*c)["savingThrows"][0].is_string()) {
                    primary = QString::fromStdString((*c)["savingThrows"][0].get<std::string>());
                }
                static const QMap<QString, QString> names = {{"str", "Strength"},     {"dex", "Dexterity"}, {"con", "Constitution"},
                                                             {"int", "Intelligence"}, {"wis", "Wisdom"},    {"cha", "Charisma"}};
                meta = QVariantMap{
                    {"role", caster ? QStringLiteral("Spellcaster") : (die >= 10 ? QStringLiteral("Frontline Martial") : QStringLiteral("Martial"))},
                    {"primary", names.value(primary, primary)},
                    {"complexity", caster ? QStringLiteral("Complex") : (die >= 12 ? QStringLiteral("Easy") : QStringLiteral("Moderate"))},
                    {"description", str(*c, "description").isEmpty() ? QStringLiteral("A %1 class.").arg(str(*c, "name")) : str(*c, "description")},
                    {"keyMechanics", firstNames},
                    {"playstyle", caster ? QStringLiteral("Spell-focused play with resource management.") : QStringLiteral("Weapon-focused martial combat.")},
                    {"recommendation", QString()}};
            }
            meta["roleTags"] = roleTagsOf(meta.value("role").toString());
            meta["primaryAbilities"] = primaryAbilitiesOf(meta.value("primary").toString());
            out["meta"] = meta;
        }
    }
}

QVariantMap CharacterCreation::creationDetail(const QString& kind, const QString& id) const {
    QVariantMap out;
    if (!creationSummary(kind, id, out)) return out;

    creationLayers(kind, id, out);
    if (const OrderedJson* record = vm_.content().findRecord(kind == QStringLiteral("species") ? "race" : kind.toStdString(), id.toStdString())) {
        out["origin"] = ContentService::originOf(*record);
        // the record's large picture, else its icon (photos plan)
        const QString icon = pictureIn(*record, "imageUri"), large = pictureIn(*record, "imageDetailUri");
        out["imageDetailUri"] = icon.isEmpty() ? QString() : (large.isEmpty() ? icon : large);   // no icon, no picture: a detail picture left behind is stale
    }
    return out;
}

QVariantMap CharacterCreation::scoresWithOrigin(const QVariantMap& values) const {
    QVariantMap out;
    grimoire::CountingIds previewIds;
    CreationResult made = createCharacterUnderProfile(creationSpecFrom(values), previewIds, values.value("ruleProfileId").toString().toStdString(),
                                                      vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString(), vm_.content(), std::string());
    if (!made.character) return values.value("stats").toMap();   // parts that do not go together yet: the scores as they were set
    const OrderedJson scores = recomputeDerived(*made.character, &vm_.content()).abilityScores;
    for (const auto& [ability, score] : scores.items()) out[QString::fromStdString(ability)] = score.get<int>();
    return out;
}

QVariantList CharacterCreation::multiclassLacksFor(const QVariantMap& values) const {
    QVariantList out;
    const QString exportedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    grimoire::CountingIds previewIds;   // the check's character is thrown away: its ids are never kept
    const CreationResult made = createCharacterUnderProfile(creationSpecFrom(values), previewIds, values.value("ruleProfileId").toString().toStdString(),
                                                            vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString(), vm_.content(), exportedAt.toStdString());
    if (!made.character) return out;
    for (const auto& lack : grimoire::multiclassLacks(*made.character, std::string(), vm_.content())) {
        out.push_back(QVariantMap{{"classId", QString::fromStdString(lack.classId)}, {"text", QString::fromStdString(lack.text)}});
    }
    return out;
}

int CharacterCreation::improvementsAhead(const QString& classId, int level, const QString& profileId, const QString& rulesetId) const {
    const EffectiveRules rules = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    return improvementChoicesAhead(classId.toStdString(), level, vm_.content(), toLevelRules(rules));
}

// ── a new character, and the draft the Builder works on ──────────────────────────────────────────────────────────────────────

void CharacterCreation::setCreationCampaign(const QString& campaignId) {
    if (vm_.creationCampaignId_ == campaignId) return;
    vm_.creationCampaignId_ = campaignId;
    vm_.refresh();
}

QString CharacterCreation::createNew(const QVariantMap& values) { return makeFrom(values, false); }

QString CharacterCreation::beginDraft(const QVariantMap& values) { return makeFrom(values, true); }

QString CharacterCreation::createSampleCharacter() {
    CreationResult made = buildSampleCharacter(vm_.ids_, vm_.content(), LevelRules{}, QDateTime::currentMSecsSinceEpoch());
    if (!made.character) return QString::fromStdString(made.error);
    vm_.dropDraft();
    attachLock(*made.character, vm_.lockForKeeping(made.character->entity()));   // kept like any new character (ADR-005)
    vm_.document_ = std::move(made.character);
    vm_.clearHistory();
    vm_.message_ = QStringLiteral("%1 is ready. Choose what is waiting.").arg(QString::fromStdString(vm_.document_->name()));
    vm_.persist();
    vm_.refresh();
    return {};
}

QString CharacterCreation::makeFrom(const QVariantMap& values, bool asDraft) {
    CharacterSpec spec = creationSpecFrom(values);

    // the table's rules, the refusals and the hit point mode are core's (createCharacterUnderProfile)
    const QString exportedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    CreationResult made = createCharacterUnderProfile(spec, vm_.ids_, values.value("ruleProfileId").toString().toStdString(), vm_.allRuleProfiles(),
                                                      vm_.rules_->hpMode().toStdString(), vm_.content(), exportedAt.toStdString());
    if (!made.character) return QString::fromStdString(made.error);

    if (asDraft) {
        // held as the open character, kept nowhere: the sheet's own choice functions work on it
        if (!vm_.drafting_) vm_.savedDocument_ = std::move(vm_.document_);
        vm_.document_ = std::move(made.character);
        vm_.drafting_ = true;
        vm_.message_.clear();
    } else {
        vm_.dropDraft();
        // a character that is kept is pinned to what it was made with (ADR-005)
        attachLock(*made.character, vm_.lockForKeeping(made.character->entity()));
        recordRequiredPacks(made.character->entity(), vm_.content());
        vm_.document_ = std::move(made.character);
        vm_.clearHistory();
        vm_.message_ = QStringLiteral("%1 is ready. Choose what is waiting.").arg(QString::fromStdString(vm_.document_->name()));
        vm_.persist();
    }
    vm_.refresh();
    return {};
}

QString CharacterCreation::commitDraft() {
    if (!vm_.drafting_ || !vm_.document_) return QStringLiteral("There is no character being built.");
    vm_.drafting_ = false;   // let the save actually attempt; vm_.persist() no-ops while vm_.drafting_ is true
    // the character is pinned to what it was made with as it is kept (ADR-005); the draft itself is untouched until the save has worked
    CharacterDocument kept = *vm_.document_;
    attachLock(kept, vm_.lockForKeeping(kept.entity()));
    if (vm_.store_) {
        try {
            vm_.store_->save(kept.id(), kept.name(), kept.level(), kept.serialize());
            emit vm_.kept_->storedChanged();
        } catch (const std::exception& e) {
            vm_.drafting_ = true;   // roll back to a live draft; vm_.savedDocument_ is still the pre-draft fallback
            vm_.message_ = QStringLiteral("Could not save: %1").arg(e.what());
            vm_.refresh();
            return vm_.message_;
        }
    }
    vm_.document_ = std::move(kept);
    vm_.savedDocument_.reset();
    vm_.clearHistory();
    vm_.message_ = QStringLiteral("%1 is ready.").arg(QString::fromStdString(vm_.document_->name()));
    vm_.refresh();
    return {};
}

void CharacterCreation::discardDraft() {
    if (!vm_.drafting_) return;
    vm_.dropDraft();
    if (vm_.document_) vm_.refresh();
    else {
        vm_.name_.clear();
        vm_.subtitle_.clear();
        emit vm_.changed();
    }
}

void CharacterCreation::setDraftName(const QString& name) {
    if (!vm_.drafting_ || !vm_.document_) return;
    vm_.step(
        "Name", "other", {},
        [&](CharacterDocument& working) {
            working.entity()["identity"]["name"] = name.trimmed().toStdString();
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    vm_.refresh();
}

QString CharacterCreation::setDraftScores(const QVariantMap& values, const QVariantMap& previous) {
    if (!vm_.drafting_ || !vm_.document_) return QStringLiteral("There is no character being built.");
    const CharacterSpec spec = creationSpecFrom(values);
    std::map<std::string, int> was;
    for (auto it = previous.begin(); it != previous.end(); ++it) was[it.key().toStdString()] = it.value().toInt();
    std::string why;
    vm_.step(
        "Scores", "other", {},
        [&](CharacterDocument& working) {
            const CreationResult r = setDraftScoresUnderProfile(working, spec, was, values.value("ruleProfileId").toString().toStdString(),
                                                                vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString(), vm_.content());
            why = r.error;
            return grimoire::state::OperationResult{r.error.empty(), r.error};
        },
        false);
    vm_.refresh();
    return QString::fromStdString(why);
}

QString CharacterCreation::builderDraftPath() const {
    const QString override = qEnvironmentVariable("GRIMOIRE_BUILDER_DRAFT_FILE");
    if (!override.isEmpty()) return override;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/builder-draft.json");
}

void CharacterCreation::saveBuilderDraft(const QString& stateJson) {
    QJsonObject object;
    object["state"] = stateJson;
    object["document"] = (vm_.drafting_ && vm_.document_) ? QString::fromStdString(vm_.document_->serialize()) : QString();
    object["name"] = (vm_.drafting_ && vm_.document_) ? QString::fromStdString(vm_.document_->name()) : QString();
    const QString path = builderDraftPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);   // written whole and then moved into place, so a crash in between leaves the earlier one
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    out.commit();
}

QVariantMap CharacterCreation::savedBuilderDraft() const {
    QVariantMap out;
    out["exists"] = false;
    QFile in(builderDraftPath());
    if (!in.open(QIODevice::ReadOnly)) return out;
    const QJsonDocument doc = QJsonDocument::fromJson(in.readAll());
    if (!doc.isObject()) return out;
    const QJsonObject object = doc.object();
    out["exists"] = true;
    out["state"] = object.value("state").toString();
    out["hasDocument"] = !object.value("document").toString().isEmpty();
    QString name = object.value("name").toString();
    if (name.isEmpty()) {
        const QJsonDocument state = QJsonDocument::fromJson(object.value("state").toString().toUtf8());
        if (state.isObject()) name = state.object().value("name").toString();
    }
    out["name"] = name;
    return out;
}

bool CharacterCreation::restoreSavedDraftDocument() {
    QFile in(builderDraftPath());
    if (!in.open(QIODevice::ReadOnly)) return false;
    const QJsonDocument doc = QJsonDocument::fromJson(in.readAll());
    if (!doc.isObject()) return false;
    const QString text = doc.object().value("document").toString();
    if (text.isEmpty()) return false;
    auto parsed = CharacterDocument::parse(text.toStdString());
    if (!parsed.ok()) return false;
    if (!vm_.drafting_) vm_.savedDocument_ = std::move(vm_.document_);
    vm_.document_ = std::move(parsed.document);
    vm_.drafting_ = true;
    vm_.message_.clear();
    vm_.refresh();
    return true;
}

void CharacterCreation::clearSavedBuilderDraft() { QFile::remove(builderDraftPath()); }
