// CharacterViewModel, creation: what the Builder offers, point buy and rolls, the draft and its saved copy, and the detail of each option.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "ui/CampaignViewModel.h"

using namespace grimoire;

// ── a new character ──────────────────────────────────────────────────────────────────────────────────────────────────────────

QVariantList CharacterViewModel::creationRulesets() const {
    // the rulesets a character can be made in (declared) that have the content to make one
    QVariantList out;
    for (const QVariant& declared : RulesetService::instance().playable()) {
        const QVariantMap row = declared.toMap();
        if (content().classesFor(row.value("id").toString().toStdString()).empty()) continue;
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

// the phone app's CASTER_TYPE: Full Caster, Half Caster or Martial
QString casterTypeOf(const std::string& id, const OrderedJson& record) {
    const std::string base = withoutRulesetSuffix(id);
    if (base == "bard" || base == "cleric" || base == "druid" || base == "sorcerer" || base == "wizard") return QStringLiteral("Full Caster");
    if (base == "paladin" || base == "ranger" || base == "warlock") return QStringLiteral("Half Caster");
    if (base == "barbarian" || base == "fighter" || base == "monk" || base == "rogue") return QStringLiteral("Martial");
    // a class of one's own: a casting ability makes it a caster
    return record.is_object() && record.contains("spellcastingAbility") && record["spellcastingAbility"].is_string() ? QStringLiteral("Full Caster")
                                                                                                                     : QStringLiteral("Martial");
}

QStringList featureNameList(const OrderedJson& record) {
    QStringList names;
    if (record.contains("features") && record["features"].is_array()) {
        for (const auto& f : record["features"]) {
            if (f.is_object() && f.contains("name") && f["name"].is_string()) names << QString::fromStdString(f["name"].get<std::string>());
        }
    }
    return names;
}

// the abilities a species or subrace raises, as "str", "dex", ...
QStringList bonusAbilityList(const OrderedJson& record) {
    QStringList out;
    if (!record.contains("features") || !record["features"].is_array()) return out;
    for (const auto& f : record["features"]) {
        if (!f.is_object() || !f.contains("effects") || !f["effects"].is_array()) continue;
        for (const auto& e : f["effects"]) {
            if (textMember(e, "type") != "stat_modifier" || textMember(e, "operation") != "add") continue;
            const QString target = QString::fromStdString(textMember(e, "target"));
            if ((target == "str" || target == "dex" || target == "con" || target == "int" || target == "wis" || target == "cha") && !out.contains(target))
                out << target;
        }
    }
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
            const QString skill = prettify(target.substr(6));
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

// "+2 DEX, +1 INT": what the stat modifiers of a species or subrace add to the scores
QString abilityBonusText(const OrderedJson& record) {
    QStringList parts;
    int sameAmount = 0, entries = 0;
    bool allSame = true;
    if (!record.contains("features") || !record["features"].is_array()) return QString();
    for (const auto& f : record["features"]) {
        if (!f.is_object() || !f.contains("effects") || !f["effects"].is_array()) continue;
        for (const auto& e : f["effects"]) {
            if (textMember(e, "type") != "stat_modifier" || textMember(e, "operation") != "add") continue;
            const std::string target = textMember(e, "target");
            if (target != "str" && target != "dex" && target != "con" && target != "int" && target != "wis" && target != "cha") continue;
            if (!e.contains("value") || !e["value"].is_number()) continue;
            const int amount = static_cast<int>(e["value"].get<double>());
            if (entries == 0) sameAmount = amount;
            else if (amount != sameAmount) allSame = false;
            ++entries;
            parts << QStringLiteral("%1%2 %3").arg(amount >= 0 ? "+" : "").arg(amount).arg(QString::fromStdString(target).toUpper());
        }
    }
    // every ability by the same amount (the human): one short phrase, not six of them
    if (entries >= 6 && allSame) return QStringLiteral("%1%2 to all").arg(sameAmount >= 0 ? "+" : "").arg(sameAmount);
    return parts.join(QStringLiteral(", "));
}

} // namespace

QVariantMap CharacterViewModel::creationOptions(const QString& rulesetId) const {
    const std::string ruleset = rulesetId.toStdString();
    auto nameOf = [](const OrderedJson& record, const std::string& id) {
        return record.contains("name") && record["name"].is_string() ? QString::fromStdString(record["name"].get<std::string>()) : prettify(id);
    };
    QVariantList species, classes, backgrounds;
    // where it comes from: the person's own, the SRD, or content outside the SRD
    const bool is2024 = ruleset == "dnd5e-2024";
    auto sourceOf = [&](const char* type, const OrderedJson& record, const std::string& id) {
        if (content().isHomebrew(type, id)) return QStringLiteral("Homebrew");
        const bool flaggedOut = record.is_object() && record.contains("srd") && record["srd"].is_boolean() && !record["srd"].get<bool>();
        const bool packOutside = record.is_object() && record.contains("provenance") && record["provenance"].is_object() &&
                                 textMember(record["provenance"], "sourceId").find("non-srd") != std::string::npos;
        if (flaggedOut || packOutside) return QStringLiteral("Non-SRD");
        return is2024 ? QStringLiteral("SRD 5.2") : QStringLiteral("SRD 5.1");
    };
    // the names of the first few features of a record, in a line
    auto featureNames = [](const OrderedJson& record, int most) {
        QStringList names;
        if (record.contains("features") && record["features"].is_array()) {
            for (const auto& f : record["features"]) {
                if (names.size() >= most) break;
                if (f.is_object() && f.contains("name") && f["name"].is_string()) names << QString::fromStdString(f["name"].get<std::string>());
            }
        }
        return names.join(QStringLiteral(" \u00b7 "));
    };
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
    for (const OrderedJson* r : content().recordsFor("race", ruleset)) {
        const std::string id = r->value("id", std::string());
        species.push_back(QVariantMap{
            {"id", QString::fromStdString(id)},
            {"name", nameOf(*r, id)},
            {"summary", featureNames(*r, 4)},
            {"bonus", abilityBonusText(*r)},
            {"source", sourceOf("race", *r, id)},
            {"imageUri", pictureIn(*r, "imageUri")},
            {"traits", featureNameList(*r)},
            {"bonusAbilities", bonusAbilityList(*r)},
            {"hasSubraces", !content().subracesOf(id).empty() || (r->contains("subraces") && (*r)["subraces"].is_array() && !(*r)["subraces"].empty())}});
    }
    for (const OrderedJson* r : content().recordsFor("background", ruleset)) {
        const std::string id = r->value("id", std::string());
        backgrounds.push_back(QVariantMap{{"id", QString::fromStdString(id)},
                                          {"name", nameOf(*r, id)},
                                          {"summary", firstDescription(*r)},
                                          {"source", sourceOf("background", *r, id)},
                                          {"imageUri", pictureIn(*r, "imageUri")},
                                          {"skills", grantedSkillList(*r)},
                                          {"tools", r->contains("toolProficiencies") && (*r)["toolProficiencies"].is_array() ? [&] {
                                               QStringList tools;
                                               for (const auto& t : (*r)["toolProficiencies"])
                                                   if (t.is_string()) tools << prettify(t.get<std::string>());
                                               return tools;
                                           }()
                                                                                                                             : QStringList()}});
    }
    for (const OrderedJson* c : content().classesFor(ruleset)) {
        const std::string id = c->value("id", std::string());
        const OrderedJson progression = classProgression(*c);
        int hitDie = 0;
        const int subclassLevel = subclassUnlockLevel(*c);
        if (progression.contains("entries") && progression["entries"].is_array()) {
            for (const auto& entry : progression["entries"]) {
                if (hitDie == 0 && entry.value("level", 0) == 1) hitDie = entry.value("hpDie", 0);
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
                                      {"source", sourceOf("class", *c, id)},
                                      {"casterType", casterTypeOf(id, *c)},
                                      {"imageUri", pictureIn(*c, "imageUri")},
                                      {"saves", [&] {
                                           QStringList lower;
                                           for (const auto& s : saves) lower << s.toLower();
                                           return lower;
                                       }()}});
    }
    return QVariantMap{{"species", species}, {"classes", classes}, {"backgrounds", backgrounds}};
}

QVariantList CharacterViewModel::subracesFor(const QString& raceId) const {
    QVariantList out;
    for (const OrderedJson* sr : content().subracesOf(raceId.toStdString())) {
        const std::string id = sr->value("id", std::string());
        const QString name = sr->contains("name") && (*sr)["name"].is_string() ? QString::fromStdString((*sr)["name"].get<std::string>()) : prettify(id);
        // what it gives, for the Builder to show under the choice: the ability bonuses and each trait with its text
        QVariantList traits;
        if (sr->contains("features") && (*sr)["features"].is_array()) {
            for (const auto& f : (*sr)["features"]) {
                if (!f.is_object() || !f.contains("name") || !f["name"].is_string()) continue;
                traits << QVariantMap{{"name", QString::fromStdString(f["name"].get<std::string>())},
                                      {"text", f.contains("description") && f["description"].is_string()
                                                   ? QString::fromStdString(f["description"].get<std::string>())
                                                   : QString()}};
            }
        }
        out.push_back(QVariantMap{{"id", QString::fromStdString(id)}, {"name", name}, {"bonus", abilityBonusText(*sr)}, {"traits", traits}});
    }
    return out;
}

QVariantList CharacterViewModel::subclassesFor(const QString& classId) const {
    QVariantList out;
    for (const OrderedJson* sub : content().subclassesOf(classId.toStdString())) {
        const std::string id = sub->value("id", std::string());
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
        out.push_back(QVariantMap{{"id", QString::fromStdString(id)}, {"name", name}, {"summary", features.join(QStringLiteral(", "))}});
    }
    return out;
}

grimoire::ContentAsk CharacterViewModel::campaignAsk() const {
    const auto allowAll = [](const std::string&, const std::string&) { return ContentPermission{}; };
    if (!document_ || !ContentService::instance().library()) return allowAll;
    const QString path = LiveSession::campaignsPath();
    if (path.isEmpty()) return allowAll;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return allowAll;
    try {
        CampaignBook book = CampaignBook::fromJson(OrderedJson::parse(in.readAll().toStdString()));
        auto installed = ContentService::instance().library()->listInstalledPackages();
        if (drafting_ && !creationCampaignId_.isEmpty()) {
            return [book, installed, campaign = creationCampaignId_.toStdString()](const std::string& type, const std::string& id) {
                return contentPermissionInCampaign(book, installed, campaign, type, id);
            };
        }
        return [book, installed, character = document_->id()](const std::string& type, const std::string& id) {
            return contentPermissionFor(book, installed, character, type, id);
        };
    } catch (const std::exception&) {
        return allowAll;   // an unreadable campaign file asks nothing
    }
}

grimoire::ContentPermission CharacterViewModel::campaignPermission(const std::string& type, const std::string& id) const { return campaignAsk()(type, id); }

QObject* CharacterViewModel::campaigns() const { return campaigns_; }
void CharacterViewModel::setCampaigns(QObject* campaigns) {
    campaigns_ = qobject_cast<CampaignViewModel*>(campaigns);
    emit changed();
}

QString CharacterViewModel::recordName(const std::string& type, const std::string& id) const {
    const std::string ruleset = document_ ? textMember(document_->entity(), "rulesetId") : std::string();
    const OrderedJson* record = type == "spell"   ? content().findSpell(id, ruleset)
                                : type == "feat"  ? content().findFeat(id, ruleset)
                                : type == "class" ? content().findClass(id)
                                : type == "item"  ? content().find(id)
                                                  : content().findRecord(type, id);
    return record ? QString::fromStdString(textMember(*record, "name", id)) : QString::fromStdString(id);
}

void CharacterViewModel::noteNotAllowed(const grimoire::ContentPermission& permission, const QString& contentName) {
    if (permission.allowed) return;
    message_ += (message_.isEmpty() ? QString() : QStringLiteral(" ")) + QStringLiteral("Not allowed by %1").arg(QString::fromStdString(permission.message));
    if (drafting_ || !campaigns_ || !document_) return;
    message_ += QStringLiteral(" The campaign's session log says so.");
    const QString line =
        QStringLiteral("%1 took %2, which this campaign's package rules do not allow.").arg(QString::fromStdString(document_->name()), contentName);
    for (const auto& id : permission.campaignIds) campaigns_->addSessionLogEntry(QString::fromStdString(id), QStringLiteral("note"), line);
}

QVariantList CharacterViewModel::roomPolicyIssues(const QString& characterId, const QVariantMap& roomPolicy) const {
    QVariantList out;
    if (roomPolicy.isEmpty() || !store_ || !ContentService::instance().library()) return out;
    const auto text = store_->load(characterId.toStdString());
    if (!text) return out;
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) return out;
    const OrderedJson policy = OrderedJson::parse(QJsonDocument::fromVariant(roomPolicy).toJson(QJsonDocument::Compact).toStdString());
    const OrderedJson issues = grimoire::roomPolicyIssues(parsed.document->entity(), policy, ContentService::instance().library()->listInstalledPackages());
    for (const auto& i : issues) {
        QVariantMap row = toVariant(i).toMap();
        row["name"] =
            QString::fromStdString(heldRecordName(content(), textMember(parsed.document->entity(), "rulesetId"), textMember(i, "type"), textMember(i, "id")));
        out << row;
    }
    return out;
}

void CharacterViewModel::setCreationCampaign(const QString& campaignId) {
    if (creationCampaignId_ == campaignId) return;
    creationCampaignId_ = campaignId;
    refresh();
}

namespace {

// what a set of house rules changes from the book, most telling first, for the Builder's card ("Ability scores up to 30 · Hit points rolled")
QString houseRuleSummary(const EffectiveRules& r) {
    const EffectiveRules book;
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
    if (r.fullHitDiceOnLongRest) bits << QStringLiteral("All hit dice back on a long rest");
    if (r.deathSavesPersist) bits << QStringLiteral("Death save failures carry over");
    if (r.lockPlayerFreeEdit) bits << QStringLiteral("Free Edit locked");
    return bits.isEmpty() ? QStringLiteral("Nothing changed from the book") : bits.join(QStringLiteral(" · "));
}

} // namespace

QVariantList CharacterViewModel::creationProfiles(const QString& rulesetId) const {
    QVariantList out;
    const std::vector<RuleProfile> profiles = allRuleProfiles();
    for (const auto& p : profiles) {
        if (!isRuleProfileCompatible(p, rulesetId.toStdString())) continue;
        const EffectiveRules rules = effectiveRulesFor(p.id, rulesetId.toStdString(), profiles, hpMode_.toStdString());
        out.push_back(QVariantMap{{"id", QString::fromStdString(p.id)},
                                  {"name", QString::fromStdString(p.name)},
                                  {"preset", isPresetProfileId(p.id)},
                                  {"summary", houseRuleSummary(rules)}});
    }
    return out;
}

QVariantMap CharacterViewModel::pointBuyFor(const QString& profileId, const QString& rulesetId) const {
    const PointBuyConfig config = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString()).pointBuy;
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

int CharacterViewModel::abilityModifierOf(int score) const { return abilityModifier(score); }

int CharacterViewModel::hitPointEstimate(int hitDie, int level, int abilityScore, const QString& profileId, const QString& rulesetId) const {
    const EffectiveRules rules = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString());
    return estimateHitPoints(hitDie, level, abilityModifier(abilityScore), rules.hpMode);
}

QVariantMap CharacterViewModel::pointBuyStart(const QString& profileId, const QString& rulesetId) const {
    const PointBuyConfig config = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString()).pointBuy;
    return scoreVariantsOf(minimumPointBuyScores(config));
}

QVariantMap CharacterViewModel::pointBuyStatus(const QVariantMap& scores, const QString& profileId, const QString& rulesetId) const {
    const PointBuyConfig config = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString()).pointBuy;
    const PointBuyResult result = validatePointBuy(scoresOf(scores), config);
    return QVariantMap{{"valid", result.valid}, {"spent", result.spent}, {"remaining", result.remaining}, {"reason", QString::fromStdString(result.reason)}};
}

QVariantMap CharacterViewModel::pointBuyStep(const QVariantMap& scores, const QString& ability, int delta, const QString& profileId,
                                             const QString& rulesetId) const {
    const PointBuyConfig config = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString()).pointBuy;
    return scoreVariantsOf(adjustPointBuy(scoresOf(scores), ability.toStdString(), delta, config));
}

QVariantMap CharacterViewModel::creationRules(const QString& profileId, const QString& rulesetId) const {
    const EffectiveRules rules = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString());
    return QVariantMap{{"featAtCreation", rules.featAtCreation},
                       {"featsEnabled", rules.featsEnabled},
                       {"freeFeat", rules.featAtCreation && rules.featsEnabled},
                       {"abilityMode", QString::fromStdString(rules.abilityGenerationMode)},
                       {"rollsHitPoints", rules.hpMode == "rolled"},
                       {"allowMulticlass", rules.allowMulticlass},
                       {"maxAbilityScore", rules.maxAbilityScore ? QVariant(*rules.maxAbilityScore) : QVariant::fromValue(nullptr)}};   // null: no cap
}

QVariantList CharacterViewModel::rollAbilityScores() {
    QVariantList out;
    for (int value : rollAbilityScoreSet(rng_)) out.push_back(value);   // this window's own generator, so a roll is not meant to repeat
    return out;
}

bool CharacterViewModel::rollSetValid(const QVariantMap& scores, const QVariantList& rolled) const {
    std::map<std::string, int> have;
    for (auto it = scores.begin(); it != scores.end(); ++it) have[it.key().toStdString()] = it.value().toInt();
    std::vector<int> want;
    for (const QVariant& v : rolled) want.push_back(v.toInt());
    return rolledScoresMatch(have, want);
}

QString CharacterViewModel::createNew(const QVariantMap& values) { return makeFrom(values, false); }

QString CharacterViewModel::beginDraft(const QVariantMap& values) { return makeFrom(values, true); }

CharacterSpec CharacterViewModel::specFrom(const QVariantMap& values) const {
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

QVariantList CharacterViewModel::creationLevels(const QVariantMap& values) const {
    QVariantList out;
    const OrderedJson plan = describeCreationLevelsUnderProfile(specFrom(values), values.value("ruleProfileId").toString().toStdString(), allRuleProfiles(),
                                                                hpMode_.toStdString(), content());
    for (const auto& row : plan) {
        QStringList features, choices;
        for (const auto& f : row["features"]) features << QString::fromStdString(f.get<std::string>());
        for (const auto& c : row["choices"]) choices << QString::fromStdString(c.get<std::string>());
        out.push_back(QVariantMap{{"level", row.value("level", 0)},
                                  {"classId", QString::fromStdString(textMember(row, "classId"))},
                                  {"classLevel", row.value("classLevel", 0)},
                                  {"hitPoints", row.value("hitPoints", 0)},
                                  {"features", features},
                                  {"choices", choices}});
    }
    return out;
}

int CharacterViewModel::rollHitDie(int die) { return grimoire::rollHitDie(die, rng_); }

QString CharacterViewModel::createSampleCharacter() {
    CreationResult made = buildSampleCharacter(ids_, content(), LevelRules{}, QDateTime::currentMSecsSinceEpoch());
    if (!made.character) return QString::fromStdString(made.error);
    dropDraft();
    attachLock(*made.character, lockForKeeping(made.character->entity()));   // kept like any new character (ADR-005)
    document_ = std::move(made.character);
    clearHistory();
    message_ = QStringLiteral("%1 is ready. Choose what is waiting.").arg(QString::fromStdString(document_->name()));
    persist();
    refresh();
    return {};
}

QString CharacterViewModel::makeFrom(const QVariantMap& values, bool asDraft) {
    CharacterSpec spec = specFrom(values);

    // the table's rules, the refusals and the hit point mode are core's (createCharacterUnderProfile)
    const QString exportedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    CreationResult made = createCharacterUnderProfile(spec, ids_, values.value("ruleProfileId").toString().toStdString(), allRuleProfiles(),
                                                      hpMode_.toStdString(), content(), exportedAt.toStdString());
    if (!made.character) return QString::fromStdString(made.error);

    if (asDraft) {
        // held as the open character, kept nowhere: the sheet's own choice functions work on it
        if (!drafting_) savedDocument_ = std::move(document_);
        document_ = std::move(made.character);
        drafting_ = true;
        message_.clear();
    } else {
        dropDraft();
        // a character that is kept is pinned to what it was made with (ADR-005)
        attachLock(*made.character, lockForKeeping(made.character->entity()));
        recordRequiredPacks(made.character->entity(), content());
        document_ = std::move(made.character);
        clearHistory();
        message_ = QStringLiteral("%1 is ready. Choose what is waiting.").arg(QString::fromStdString(document_->name()));
        persist();
    }
    refresh();
    return {};
}

void CharacterViewModel::dropDraft() {
    if (!drafting_) return;
    document_ = std::move(savedDocument_);
    savedDocument_.reset();
    drafting_ = false;
}

QString CharacterViewModel::commitDraft() {
    if (!drafting_ || !document_) return QStringLiteral("There is no character being built.");
    drafting_ = false;   // let the save actually attempt; persist() no-ops while drafting_ is true
    // the character is pinned to what it was made with as it is kept (ADR-005); the draft itself is untouched until the save has worked
    CharacterDocument kept = *document_;
    attachLock(kept, lockForKeeping(kept.entity()));
    if (store_) {
        try {
            store_->save(kept.id(), kept.name(), kept.level(), kept.serialize());
            emit storedChanged();
        } catch (const std::exception& e) {
            drafting_ = true;   // roll back to a live draft; savedDocument_ is still the pre-draft fallback
            message_ = QStringLiteral("Could not save: %1").arg(e.what());
            refresh();
            return message_;
        }
    }
    document_ = std::move(kept);
    savedDocument_.reset();
    clearHistory();
    message_ = QStringLiteral("%1 is ready.").arg(QString::fromStdString(document_->name()));
    refresh();
    return {};
}

void CharacterViewModel::discardDraft() {
    if (!drafting_) return;
    dropDraft();
    if (document_) refresh();
    else {
        name_.clear();
        subtitle_.clear();
        emit changed();
    }
}

void CharacterViewModel::setDraftName(const QString& name) {
    if (!drafting_ || !document_) return;
    step(
        "Name", "other", {},
        [&](CharacterDocument& working) {
            working.entity()["identity"]["name"] = name.trimmed().toStdString();
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    refresh();
}

QString CharacterViewModel::setDraftScores(const QVariantMap& values, const QVariantMap& previous) {
    if (!drafting_ || !document_) return QStringLiteral("There is no character being built.");
    const CharacterSpec spec = specFrom(values);
    std::map<std::string, int> was;
    for (auto it = previous.begin(); it != previous.end(); ++it) was[it.key().toStdString()] = it.value().toInt();
    std::string why;
    step(
        "Scores", "other", {},
        [&](CharacterDocument& working) {
            const CreationResult r = setDraftScoresUnderProfile(working, spec, was, values.value("ruleProfileId").toString().toStdString(), allRuleProfiles(),
                                                                hpMode_.toStdString(), content());
            why = r.error;
            return grimoire::state::OperationResult{r.error.empty(), r.error};
        },
        false);
    refresh();
    return QString::fromStdString(why);
}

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

}   // namespace

QVariantMap CharacterViewModel::creationDetail(const QString& kind, const QString& id) const {
    QVariantMap out;
    QVariantList facts, sections;
    auto str = [](const OrderedJson& o, const char* key) {
        return o.is_object() && o.contains(key) && o[key].is_string() ? QString::fromStdString(o[key].get<std::string>()) : QString();
    };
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
    auto abilityBonuses = [&](const OrderedJson& record) { return abilityBonusText(record); };
    auto addFeatures = [&](const OrderedJson& record, const QString& prefix) {
        if (!record.contains("features") || !record["features"].is_array()) return;
        for (const auto& f : record["features"]) {
            if (!f.is_object()) continue;
            section(prefix + str(f, "name"), str(f, "description"));
        }
    };

    if (kind == QStringLiteral("species")) {
        const OrderedJson* r = content().findRecord("race", id.toStdString());
        if (!r) return out;
        out["title"] = str(*r, "name");
        out["description"] = str(*r, "description");
        const SpeciesEffects effects = effectsOfSpecies(*r);
        fact(QStringLiteral("Ability scores"), abilityBonuses(*r));
        fact(QStringLiteral("Size"), str(*r, "size"));
        fact(QStringLiteral("Speed"), effects.speed);
        if (r->contains("languages")) fact(QStringLiteral("Languages"), joined((*r)["languages"]));
        fact(QStringLiteral("Senses"), effects.senses);
        fact(QStringLiteral("Resistances"), effects.resistances);
        fact(QStringLiteral("Immunities"), effects.immunities);
        fact(QStringLiteral("Proficiencies"), effects.proficiencies);
        addFeatures(*r, QString());
        QStringList subraceNames;
        for (const OrderedJson* sub : content().subracesOf(id.toStdString())) {
            const QString name = str(*sub, "name");
            subraceNames << name;
            const QString bonus = abilityBonuses(*sub);
            if (!bonus.isEmpty()) section(name, QStringLiteral("Ability scores: ") + bonus);
            addFeatures(*sub, name + QStringLiteral(" \u00b7 "));
        }
        out["subtitle"] = subraceNames.isEmpty() ? QString() : QStringLiteral("Subraces: ") + subraceNames.join(QStringLiteral(", "));
    } else if (kind == QStringLiteral("background")) {
        const OrderedJson* r = content().findRecord("background", id.toStdString());
        if (!r) return out;
        out["title"] = str(*r, "name");
        if (r->contains("toolProficiencies")) fact(QStringLiteral("Tools"), joined((*r)["toolProficiencies"]));
        addFeatures(*r, QString());
    } else if (kind == QStringLiteral("class")) {
        const OrderedJson* c = content().findClass(id.toStdString());
        if (!c) return out;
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
            std::sort(entries.begin(), entries.end(), [](const OrderedJson* a, const OrderedJson* b) { return a->value("level", 0) < b->value("level", 0); });
            QStringList improvementLevels;
            int subclassAt = 0;
            for (const OrderedJson* e : entries) {
                const int level = e->value("level", 0);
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

    // ── the layers: a summary, the features one at a time, and for a class the table of levels ──
    auto featureList = [&](const OrderedJson& record) {
        QVariantList list;
        if (record.contains("features") && record["features"].is_array()) {
            for (const auto& f : record["features"]) {
                if (!f.is_object() || str(f, "name").isEmpty()) continue;
                list << QVariantMap{{"name", str(f, "name")}, {"text", str(f, "description")}, {"tags", tagsOfFeature(str(f, "description"))}};
            }
        }
        return list;
    };
    if (kind == QStringLiteral("species")) {
        if (const OrderedJson* r = content().findRecord("race", id.toStdString())) {
            out["traits"] = featureList(*r);
            QVariantList subs;
            for (const OrderedJson* sub : content().subracesOf(id.toStdString())) {
                subs << QVariantMap{{"name", str(*sub, "name")}, {"bonus", abilityBonusText(*sub)}, {"traits", featureList(*sub)}};
            }
            out["subraces"] = subs;
        }
    } else if (kind == QStringLiteral("background")) {
        if (const OrderedJson* r = content().findRecord("background", id.toStdString())) out["traits"] = featureList(*r);
    } else if (kind == QStringLiteral("class")) {
        if (const OrderedJson* c = content().findClass(id.toStdString())) {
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
                          [](const OrderedJson* a, const OrderedJson* b) { return a->value("level", 0) < b->value("level", 0); });
                for (const OrderedJson* e : entries) {
                    const int level = e->value("level", 0);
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
                    const std::vector<int> row = classSpellSlotsAtLevel(id.toStdString(), level, &content());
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
    // the record's large picture, else its icon (photos plan)
    if (const OrderedJson* record = content().findRecord(kind == QStringLiteral("species") ? "race" : kind.toStdString(), id.toStdString())) {
        const QString icon = pictureIn(*record, "imageUri"), large = pictureIn(*record, "imageDetailUri");
        out["imageDetailUri"] = icon.isEmpty() ? QString() : (large.isEmpty() ? icon : large);   // no icon, no picture: a detail picture left behind is stale
    }
    return out;
}

// ── the unfinished character of the Builder ─────────────────────────────────────────────────────────────────────────────────

QString CharacterViewModel::builderDraftPath() const {
    const QString override = qEnvironmentVariable("GRIMOIRE_BUILDER_DRAFT_FILE");
    if (!override.isEmpty()) return override;
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/builder-draft.json");
}

void CharacterViewModel::saveBuilderDraft(const QString& stateJson) {
    QJsonObject object;
    object["state"] = stateJson;
    object["document"] = (drafting_ && document_) ? QString::fromStdString(document_->serialize()) : QString();
    object["name"] = (drafting_ && document_) ? QString::fromStdString(document_->name()) : QString();
    const QString path = builderDraftPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);   // written whole and then moved into place, so a crash in between leaves the earlier one
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
    out.commit();
}

QVariantMap CharacterViewModel::savedBuilderDraft() const {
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

bool CharacterViewModel::restoreSavedDraftDocument() {
    QFile in(builderDraftPath());
    if (!in.open(QIODevice::ReadOnly)) return false;
    const QJsonDocument doc = QJsonDocument::fromJson(in.readAll());
    if (!doc.isObject()) return false;
    const QString text = doc.object().value("document").toString();
    if (text.isEmpty()) return false;
    auto parsed = CharacterDocument::parse(text.toStdString());
    if (!parsed.ok()) return false;
    if (!drafting_) savedDocument_ = std::move(document_);
    document_ = std::move(parsed.document);
    drafting_ = true;
    message_.clear();
    refresh();
    return true;
}

void CharacterViewModel::clearSavedBuilderDraft() { QFile::remove(builderDraftPath()); }
