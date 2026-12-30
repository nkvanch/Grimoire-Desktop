// How the open character grows (CharacterProgression.h): levelling up, pending choices, feats, multiclassing, pool options, changing background.
#include "ui/CharacterProgression.h"
#include "ui/CharacterViewModelParts.h"
#include "ui/RulesetService.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/SpeciesPicks.h"

using namespace grimoire;

CharacterProgression::CharacterProgression(CharacterViewModel& vm) : QObject(&vm), vm_(vm) {
    connect(&vm, &CharacterViewModel::changed, this, &CharacterProgression::changed);
}

void CharacterProgression::levelUp(const QString& classId, int roll) { levelUpWith(classId, roll, false); }

void CharacterProgression::levelUpOverruling(const QString& classId, int roll) { levelUpWith(classId, roll, true); }

void CharacterProgression::levelUpWith(const QString& classId, int roll, bool overrule) {
    if (!vm_.document_) return;
    const ContentPermission permission = vm_.campaignPermission("class", classId.toStdString());   // the campaign's package rules: told, never refused
    const EffectiveRules effective = resolveEffectiveRules(vm_.document_->entity(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    const LevelRules rules = levelRulesFor(vm_.document_->entity(), effective);
    mechanics::OverruleSet decision;   // the person's decision, and only about the abilities: a table without multiclassing still refuses
    if (overrule) decision.add(restriction::kMulticlassRequirements);
    const LevelUpResult result = vm_.stepResult<LevelUpResult>(
        overrule ? "Level up (requirements overruled)" : "Level up", "features", {"dnd5e.level_up", "dnd5e.hit_point_gain", "dnd5e.proficiency_bonus"}, false,
        [&](CharacterDocument& working) {
            return levelUpClass(working, vm_.ids_, classId.toStdString(), vm_.content(), rules, roll > 0 ? std::optional<int>(roll) : std::nullopt, decision);
        });
    if (result.done) {
        vm_.message_ = QStringLiteral("Level %1. %2 more to choose.")
                           .arg(result.characterLevel)
                           .arg(std::max(0, static_cast<int>(describePendingChoices(*vm_.document_, vm_.content()).size())));
        if (!result.overruled.empty()) vm_.message_ += QStringLiteral(" Overruled: the abilities for multiclassing.");
        vm_.noteNotAllowed(permission, vm_.recordName("class", classId.toStdString()));
    } else {
        vm_.message_ = QString::fromStdString(result.note);
    }
    vm_.refresh();
}

void CharacterProgression::resolvePending(const QString& choiceId, const QString& mode, const QStringList& selections, const QStringList& overruled) {
    if (!vm_.document_) return;
    // the options the campaign's package rules do not allow are taken all the same, and told (decision 8): which they are, from the marked options
    std::vector<std::pair<ContentPermission, QString>> notAllowed;
    for (const QVariant& row : pendingChoices_) {
        const QVariantMap c = row.toMap();
        if (c.value("id").toString() != choiceId) continue;
        for (const QVariant& o : c.value("options").toList()) {
            const QVariantMap option = o.toMap();
            if (!selections.contains(option.value("id").toString()) || !option.contains("campaignRefusal")) continue;
            ContentPermission permission;
            permission.allowed = false;
            permission.message = option.value("campaignRefusal").toString().toStdString();
            for (const QVariant& campaign : option.value("campaignIds").toList()) permission.campaignIds.push_back(campaign.toString().toStdString());
            notAllowed.emplace_back(permission, option.value("label", option.value("name", option.value("id"))).toString());
        }
    }
    const std::string id = choiceId.toStdString();
    const auto list = toStdList(selections);
    const std::string skillOverlapMode = vm_.effectiveRules().skillOverlapMode;
    mechanics::OverruleSet decision;
    for (const QString& r : overruled) decision.add(r.toStdString());
    const ChoiceResult result = vm_.stepResult<ChoiceResult>(
        overruled.isEmpty() ? "Choice made" : "Choice made (overruled)", "features", {"dnd5e.choice_resolution"}, false, [&](CharacterDocument& working) {
            ChoiceResult r;
            if (mode == QStringLiteral("pick")) r = resolveChoice(working, vm_.ids_, id, list, vm_.content(), skillOverlapMode);
            else if (mode == QStringLiteral("pool")) r = applyPoolChoice(working, id, list, vm_.content(), decision);
            else if (mode == QStringLiteral("allocate")) r = applyAllocation(working, id, list, vm_.content());
            else if (mode == QStringLiteral("spell"))
                r = applySpellChoices(working, choiceGroupMembersIn(working, id), list, vm_.content());   // one choice, or a group of them
            else if (mode == QStringLiteral("infusion")) r = applyInfusionChoice(working, id, list, vm_.content());
            else if (mode == QStringLiteral("expertise")) r = applyExpertise(working, id, list, vm_.content());
            else if (mode == QStringLiteral("tool") || mode == QStringLiteral("language"))
                r = applyProficiencyChoice(working, id, mode.toStdString(), list, vm_.content());
            else if (mode == QStringLiteral("subclass") && list.size() == 1) {
            // a multiclass character names the class the subclass belongs to
                std::string owner;
                const OrderedJson& entity = working.entity();
                if (entity["identity"].contains("classes") && entity["identity"]["classes"].is_array() && entity["identity"]["classes"].size() > 1) {
                    for (const auto& c : entity["choices"]) {
                        if (textMember(c, "id") == id && c.contains("definition")) owner = textMember(c["definition"], "forClassId");
                    }
                }
                r = applySubclass(working, vm_.ids_, id, list[0], owner, vm_.content());
            } else {
                r.note = QStringLiteral("This kind of choice cannot be taken here yet.").toStdString();
            }
            return r;
        });
    vm_.message_ = result.done ? QStringLiteral("Choice made.") : QString::fromStdString(result.note);
    if (result.done && !result.overruled.empty()) vm_.message_ += QStringLiteral(" Overruled: a prerequisite.");
    if (result.done)
        for (const auto& [permission, name] : notAllowed) vm_.noteNotAllowed(permission, name);
    if (!result.done &&
        !result.blockedBy.empty()) {   // the Builder's panel sets a row aside before picking it; here it is offered after, as a refused action is
        QStringList ids = overruled;
        for (const auto& b : result.blockedBy) {
            if (!ids.contains(QString::fromStdString(b.id))) ids << QString::fromStdString(b.id);
        }
        vm_.offerOverrule(result.blockedBy, [this, choiceId, mode, selections, ids] { resolvePending(choiceId, mode, selections, ids); });
    }
    vm_.refresh();
}

void CharacterProgression::takeAsi(const QString& choiceId, const QStringList& abilities) { takeAsiWith(choiceId, abilities, false); }

// `overruleCap`: the person chose Overrule on the cap (decision 10), for this improvement only
void CharacterProgression::takeAsiWith(const QString& choiceId, const QStringList& abilities, bool overruleCap) {
    if (!vm_.document_) return;
    std::vector<std::pair<std::string, int>> increases;
    for (const auto& a : abilities) {
        const std::string key = a.toStdString();
        auto it = std::find_if(increases.begin(), increases.end(), [&](const auto& p) { return p.first == key; });
        if (it == increases.end()) increases.emplace_back(key, 1);
        else it->second += 1;
    }
    const auto cap = vm_.effectiveRules().maxAbilityScore;
    mechanics::OverruleSet decision;
    if (overruleCap) decision.add(restriction::kAbilityCap);
    const ChoiceResult result = vm_.stepResult<ChoiceResult>(
        overruleCap ? "Ability scores raised past the cap (overruled)" : "Ability scores raised", "features", {"dnd5e.ability_score_improvement"}, false,
        [&](CharacterDocument& working) {
            return applyAsi(working, choiceId.toStdString(), increases, cap, vm_.content(),
                            operationRevisionAtLeast(working.entity(), "dnd5e.ability_score_improvement", kAsiCheckedRevision),
                            operationRevisionAtLeast(working.entity(), "dnd5e.ability_score_improvement", kAsiCapAskedRevision), decision);
        });
    vm_.message_ = result.done ? QStringLiteral("Ability scores raised.") : QString::fromStdString(result.note);
    if (result.done && !result.overruled.empty()) vm_.message_ += QStringLiteral(" Overruled: the ability cap.");
    if (!result.done && !result.blockedBy.empty()) {
        vm_.offerOverrule(result.blockedBy, [this, choiceId, abilities] { takeAsiWith(choiceId, abilities, true); });   // offered, not done: the person decides
        // or the cap raised to what the improvement needs, for this character from now on (decision 1, widened; the phone's words)
        const int needed = abilityCapNeeded(*vm_.document_, increases, vm_.content());
        vm_.capRaise_ = planCapRaise(vm_.document_->entity(), vm_.document_->name(), needed, vm_.allRuleProfiles(),
                                     !vm_.rules_->otherProfileUsers(textMember(vm_.document_->entity(), "customRuleProfileId")).isEmpty());
        if (vm_.capRaise_) {
            vm_.capRaiseChoice_ = choiceId;
            vm_.capRaiseAbilities_ = abilities;
            const QString label = QStringLiteral("Raise the cap to %1").arg(needed);
            vm_.overrulable_["raiseCap"] = QVariantMap{
                {"label", label}, {"title", QString::fromStdString(vm_.capRaise_->title)}, {"warning", QString::fromStdString(vm_.capRaise_->warning)}};
            vm_.message_ += QStringLiteral(" ") + label +
                            QStringLiteral(" for this character from now on, or Overrule it for this improvement only. The history says which.");
        }
    }
    vm_.refresh();
}

void CharacterProgression::raiseCapAndRetry() {
    if (!vm_.document_ || !vm_.capRaise_) return;
    CapRaise plan = *vm_.capRaise_;
    const QString choiceId = vm_.capRaiseChoice_;
    const QStringList abilities = vm_.capRaiseAbilities_;
    // the rules first: if they cannot be kept, nothing is taken
    if (plan.movesOut) plan.profile.id = itemInstanceId(vm_.ids_);
    if (const QString error = vm_.rules_->storeRuleProfile(plan.profile); !error.isEmpty()) {
        vm_.message_ = error;
        vm_.refresh();
        return;
    }
    std::vector<std::pair<std::string, int>> increases;
    for (const auto& a : abilities) {
        const std::string key = a.toStdString();
        auto it = std::find_if(increases.begin(), increases.end(), [&](const auto& p) { return p.first == key; });
        if (it == increases.end()) increases.emplace_back(key, 1);
        else it->second += 1;
    }
    const std::vector<RuleProfile> profiles = vm_.allRuleProfiles();
    const ChoiceResult result =
        vm_.stepResult<ChoiceResult>(plan.historyLabel, "features", {"dnd5e.ability_score_improvement"}, false, [&](CharacterDocument& working) {
            if (plan.movesOut && !setCharacterRuleProfile(working, plan.profile.id, profiles)) {
                ChoiceResult refused;
                refused.note = "The new rules could not be given to this character.";
                return refused;
            }
            return applyAsi(working, choiceId.toStdString(), increases, plan.toCap, vm_.content(), true, true);
        });
    vm_.message_ = result.done ? QStringLiteral("Ability scores raised. The ability cap is now %1.").arg(plan.toCap) : QString::fromStdString(result.note);
    vm_.refresh();
}

void CharacterProgression::takeFeat(const QString& choiceId, const QString& featId, const QString& ability, const QVariantMap& skills) {
    if (!vm_.document_) return;
    const ContentPermission permission = vm_.campaignPermission("feat", featId.toStdString());   // told, never refused (decision 8)
    FeatPick pick;
    pick.featId = featId.toStdString();
    pick.ability = ability.toStdString();
    for (auto it = skills.begin(); it != skills.end(); ++it) pick.skills[it.key().toStdString()] = it.value().toString().toStdString();
    const EffectiveRules rules = vm_.effectiveRules();
    const ChoiceResult result =
        vm_.stepResult<ChoiceResult>("Feat taken", "features", {"dnd5e.ability_score_improvement"}, false, [&](CharacterDocument& working) {
            return applyFeat(working, choiceId.toStdString(), pick, rules.maxAbilityScore, vm_.content(), rules.featsEnabled);
        });
    vm_.message_ = result.done ? QStringLiteral("Feat taken.") : QString::fromStdString(result.note);
    if (result.done) vm_.noteNotAllowed(permission, vm_.recordName("feat", featId.toStdString()));
    vm_.refresh();
}

QString CharacterProgression::addFeat(const QString& featId, const QString& ability, const QVariantMap& skills) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const ContentPermission permission = vm_.campaignPermission("feat", featId.toStdString());   // told, never refused (decision 8)
    const std::string choiceId = "extra_feat_" + QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    FeatPick pick;
    pick.featId = featId.toStdString();
    pick.ability = ability.toStdString();
    for (auto it = skills.begin(); it != skills.end(); ++it) pick.skills[it.key().toStdString()] = it.value().toString().toStdString();
    const EffectiveRules rules = vm_.effectiveRules();
    // the choice that holds the feat and taking it are one step: if the feat is refused the choice was never added
    const ChoiceResult result =
        vm_.stepResult<ChoiceResult>("Feat added", "features", {"dnd5e.ability_score_improvement"}, false, [&](CharacterDocument& working) {
            OrderedJson& entity = working.entity();
            OrderedJson choice = OrderedJson::object();
            choice["id"] = choiceId;
            choice["definition"] = OrderedJson{{"kind", "asi"}, {"prompt", "An extra feat."}};
            choice["grantedAt"] = characterLevel(entity, 1);
            choice["resolved"] = false;
            if (!entity.contains("choices") || !entity["choices"].is_array()) entity["choices"] = OrderedJson::array();
            entity["choices"].push_back(choice);
            return applyFeat(working, choiceId, pick, rules.maxAbilityScore, vm_.content(), rules.featsEnabled);
        });
    if (!result.done) {
        vm_.refresh();
        return QString::fromStdString(result.note);
    }
    vm_.message_ = QStringLiteral("Feat taken.");
    vm_.noteNotAllowed(permission, vm_.recordName("feat", featId.toStdString()));
    vm_.refresh();
    return {};
}

QString CharacterProgression::removeFeat(const QString& choiceId) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const std::string id = choiceId.toStdString();
    if (id.rfind("extra_feat_", 0) != 0) return QStringLiteral("That is not a feat you added here.");
    if (!vm_.document_->entity().contains("choices") || !vm_.document_->entity()["choices"].is_array())
        return QStringLiteral("That choice is not on this character.");

    const auto result = vm_.step(
        "Feat removed", "features", {"dnd5e.ability_score_improvement"},
        [&](CharacterDocument& working) {
            OrderedJson& entity = working.entity();
            std::string featId;
            bool found = false;
            OrderedJson kept = OrderedJson::array();
            for (const auto& c : entity["choices"]) {
                if (!found && textMember(c, "id") == id && flagMember(c, "resolved", false)) {
                    found = true;
                    if (c.contains("selections") && c["selections"].is_array() && !c["selections"].empty() && c["selections"][0].is_string()) {
                        const std::string sel = c["selections"][0].get<std::string>();
                        featId = sel.rfind("feat:", 0) == 0 ? sel.substr(5) : sel;
                    }
                    continue;
                }
                kept.push_back(c);
            }
            if (!found) return grimoire::state::OperationResult{false, "That is not a feat you added here."};
            entity["choices"] = kept;
            if (!featId.empty()) removeFeaturesFromSource(entity, "feat", featId);
            reconcileEntity(working, &vm_.content());
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    if (result.refused) return QString::fromStdString(result.note);
    vm_.message_ = QStringLiteral("Feat removed.");
    vm_.refresh();
    return {};
}

QVariantList CharacterProgression::multiclassLacks() const {
    QVariantList out;
    if (!vm_.document_) return out;
    for (const auto& lack : grimoire::multiclassLacks(*vm_.document_, std::string(), vm_.content())) {
        out.push_back(QVariantMap{{"classId", QString::fromStdString(lack.classId)}, {"text", QString::fromStdString(lack.text)}});
    }
    return out;
}

QVariantList CharacterProgression::featList() const {
    if (!vm_.document_) return {};
    OrderedJson feats = describeFeats(*vm_.document_, vm_.content());
    markCampaignRefusedFeats(feats, vm_.campaignAsk());
    QVariantList rows;
    for (auto& f : feats) {
        addPicture(f, vm_.content(), "feat");
        QVariantMap row = toVariant(f).toMap();
        if (const OrderedJson* record = vm_.content().findRecord("feat", textMember(f, "id"))) row["origin"] = ContentService::originOf(*record);
        rows << row;
    }
    return rows;
}

QVariantMap CharacterProgression::projectLevels(const QStringList& classIds) const {
    QVariantMap out;
    if (!vm_.document_) {
        out["ok"] = false;
        out["note"] = QStringLiteral("No character is open.");
        return out;
    }
    const EffectiveRules effective = resolveEffectiveRules(vm_.document_->entity(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    std::vector<std::string> ids;
    for (const QString& id : classIds) ids.push_back(id.toStdString());
    const Projection plan = grimoire::projectLevels(*vm_.document_, ids, vm_.content(), levelRulesFor(vm_.document_->entity(), effective));
    QVariantList steps;
    for (const auto& s : plan.steps) {
        QVariantMap m;
        m["characterLevel"] = s.characterLevel;
        m["classId"] = QString::fromStdString(s.classId);
        m["className"] = classNameOf(vm_.content(), s.classId);
        m["classLevel"] = s.classLevel;
        QStringList features;
        for (const auto& f : s.newFeatures) features << QString::fromStdString(f);
        m["newFeatures"] = features;
        m["newChoices"] = s.newChoices;
        steps << m;
    }
    out["ok"] = plan.ok;
    out["note"] = QString::fromStdString(plan.note);
    out["steps"] = steps;
    out["rows"] = toVariantRows(plan.rows);
    return out;
}

QVariantMap CharacterProgression::previewLevelUp(const QString& classId, int roll, bool overrule) const {
    grimoire::CountingIds previewIds;   // the preview's copy is thrown away: its ids are never kept
    QVariantMap out;
    if (!vm_.document_) {
        out["ok"] = false;
        out["note"] = QStringLiteral("No character is open.");
        return out;
    }
    // what the campaign's package rules say of the class, shown before a roll is asked for; never a refusal (decision 8)
    if (const ContentPermission permission = vm_.campaignPermission("class", classId.toStdString()); !permission.allowed)
        out["campaignNotice"] = QStringLiteral("Not allowed by %1").arg(QString::fromStdString(permission.message));
    const EffectiveRules effective = resolveEffectiveRules(vm_.document_->entity(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    LevelRules rules = levelRulesFor(vm_.document_->entity(), effective);
    QString note;
    if (rules.hpMode == "rolled" && roll <= 0) {   // nothing rolled yet: show the average, which is what the fixed mode takes
        rules.hpMode = "fixed";
        note = QStringLiteral("Hit points use the average roll.");
    }
    mechanics::OverruleSet decision;
    if (overrule) decision.add(restriction::kMulticlassRequirements);
    LevelUpResult step;
    const SimulationResult result = simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) {
        step = levelUpClass(doc, previewIds, classId.toStdString(), vm_.content(), rules, roll > 0 ? std::optional<int>(roll) : std::nullopt, decision);
    });
    out["ok"] = step.done;
    out["note"] = step.done ? note : QString::fromStdString(step.note);
    if (step.done) out["rows"] = toVariantRows(buildLevelUpPreviewRows(result, &vm_.content()));
    return out;
}

QString CharacterProgression::replacePoolOption(const QString& choiceId, const QString& oldOptionId, const QString& newOptionId, const QStringList& overruled) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    mechanics::OverruleSet decision;
    for (const QString& r : overruled) decision.add(r.toStdString());
    const ChoiceResult result = vm_.stepResult<ChoiceResult>(overruled.isEmpty() ? "Option replaced" : "Option replaced (overruled)", "features",
                                                             {"dnd5e.choice_resolution"}, true, [&](CharacterDocument& working) {
                                                                 return grimoire::replacePoolOption(working, choiceId.toStdString(), oldOptionId.toStdString(),
                                                                                                    newOptionId.toStdString(), vm_.content(), decision);
                                                             });
    vm_.message_ = result.done ? QStringLiteral("Option replaced.") : QString::fromStdString(result.note);
    if (result.done && !result.overruled.empty()) vm_.message_ += QStringLiteral(" Overruled: a prerequisite.");
    if (!result.done && !result.blockedBy.empty()) {   // refused for a prerequisite the swap itself takes away: offered, so the dialog can say so
        QStringList ids = overruled;
        for (const auto& b : result.blockedBy) {
            if (!ids.contains(QString::fromStdString(b.id))) ids << QString::fromStdString(b.id);
        }
        vm_.offerOverrule(result.blockedBy, [this, choiceId, oldOptionId, newOptionId, ids] { replacePoolOption(choiceId, oldOptionId, newOptionId, ids); });
    }
    vm_.refresh();
    return result.done ? QString() : QString::fromStdString(result.note);
}

QVariantList CharacterProgression::replaceablePoolOptions() const {
    QVariantList out;
    if (!vm_.document_) return out;
    const OrderedJson& entity = vm_.document_->entity();
    if (!entity.contains("choices") || !entity["choices"].is_array()) return out;
    for (const auto& c : entity["choices"]) {
        if (!flagMember(c, "resolved", false)) continue;
        if (!c.contains("definition") || !c["definition"].is_object()) continue;
        const OrderedJson& def = c["definition"];
        if (textMember(def, "kind") != "feature_pool" || !def.contains("replace") || !def["replace"].is_object()) continue;
        if (!def.contains("pool") || !def["pool"].is_array()) continue;
        if (!c.contains("selections") || !c["selections"].is_array()) continue;
        const std::string choiceId = textMember(c, "id");
        const std::string rule = textMember(def["replace"], "rule");
        for (const auto& sel : c["selections"]) {
            if (!sel.is_string()) continue;
            const std::string optionId = sel.get<std::string>();
            std::string label = optionId;
            for (const auto& o : def["pool"]) {
                if (textMember(o, "id") == optionId && !textMember(o, "label").empty()) {
                    label = textMember(o, "label");
                    break;
                }
            }
            const auto blockers = dependentsOf(entity, optionId);
            QVariantMap row;
            row["choiceId"] = QString::fromStdString(choiceId);
            row["optionId"] = QString::fromStdString(optionId);
            row["label"] = QString::fromStdString(label);
            row["rule"] = QString::fromStdString(rule);
            row["blockedBy"] = blockers.empty() ? QString() : QString::fromStdString(blockers.front());
            out.push_back(row);
        }
    }
    return out;
}

QVariantList CharacterProgression::poolOptionCandidates(const QString& choiceId, const QString& oldOptionId) const {
    QVariantList out;
    if (!vm_.document_) return out;
    const OrderedJson rows = grimoire::poolOptionCandidates(*vm_.document_, choiceId.toStdString(), oldOptionId.toStdString(), vm_.content());
    for (const auto& r : rows) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(r, "id"));
        row["label"] = QString::fromStdString(textMember(r, "label"));
        row["homebrew"] = flagMember(r, "homebrew", false);
        QStringList unmet;
        if (r.contains("unmet") && r["unmet"].is_array()) {
            for (const auto& u : r["unmet"]) {
                if (u.is_string()) unmet << QString::fromStdString(u.get<std::string>());
            }
        }
        row["unmet"] = unmet;
        QVariantList blocks;   // the restriction a person may overrule to take it anyway
        if (r.contains("blockedBy") && r["blockedBy"].is_array()) {
            for (const auto& b : r["blockedBy"]) {
                blocks.push_back(QVariantMap{{"id", QString::fromStdString(textMember(b, "id"))}, {"reason", QString::fromStdString(textMember(b, "reason"))}});
            }
        }
        row["blockedBy"] = blocks;
        out.push_back(row);
    }
    return out;
}

namespace {

std::vector<std::string> toStdStringVector(const QStringList& list) {
    std::vector<std::string> out;
    for (const auto& s : list) out.push_back(s.toStdString());
    return out;
}

std::map<std::string, bool> toSkillOverrideMap(const QVariantMap& map) {
    std::map<std::string, bool> out;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) out[it.key().toStdString()] = it.value().toBool();
    return out;
}

}   // namespace

QVariantList CharacterProgression::changeableBackgrounds() const {
    QVariantList out;
    if (!vm_.document_) return out;
    const std::string ruleset =
        textMember(vm_.document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(vm_.document_->entity(), "rulesetId");
    for (const OrderedJson* r : vm_.content().recordsFor("background", ruleset)) {
        const std::string id = textMember(*r, "id");
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = QString::fromStdString(textMember(*r, "name", id));
        out.push_back(row);
    }
    return out;
}

QVariantList CharacterProgression::backgroundSkillRetrainChecklist() const {
    QVariantList out;
    if (!vm_.document_) return out;
    for (const auto& skill : backgroundSkillRetrainSuggestions(vm_.document_->entity())) {
        QVariantMap row;
        row["skill"] = QString::fromStdString(skill);
        row["label"] = RulesetService::instance().skillLabel(QString::fromStdString(skill));
        row["suggested"] = true;
        out.push_back(row);
    }
    return out;
}

QVariantList CharacterProgression::previewBackgroundSwap(const QString& newBackgroundId, const QStringList& flexAsiPicks,
                                                         const QVariantMap& skillRetrainOverrides) const {
    if (!vm_.document_) return {};
    const std::vector<std::string> picks = toStdStringVector(flexAsiPicks);
    const std::map<std::string, bool> overrides = toSkillOverrideMap(skillRetrainOverrides);
    const EffectiveRules effective = resolveEffectiveRules(vm_.document_->entity(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    const std::string targetId = newBackgroundId.toStdString();
    const SimulationResult result = simulate(*vm_.document_, &vm_.content(), [&](CharacterDocument& doc) {
        (void)swapBackground(doc, targetId, picks, overrides, effective.maxAbilityScore,
                             vm_.content());   // a preview: a swap that is refused changes nothing, so it shows no rows
    });
    QVariantList out;
    for (const auto& row : buildBackgroundSwapPreviewRows(result)) {
        out.push_back(QVariantMap{
            {"label", QString::fromStdString(row.label)}, {"before", QString::fromStdString(row.before)}, {"after", QString::fromStdString(row.after)}});
    }
    return out;
}

QString CharacterProgression::changeBackground(const QString& newBackgroundId, const QStringList& flexAsiPicks, const QVariantMap& skillRetrainOverrides) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    const EffectiveRules effective = resolveEffectiveRules(vm_.document_->entity(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    const BackgroundSwapResult result =
        vm_.stepResult<BackgroundSwapResult>("Background changed", "features", {"dnd5e.background_swap"}, true, [&](CharacterDocument& working) {
            return swapBackground(working, newBackgroundId.toStdString(), toStdStringVector(flexAsiPicks), toSkillOverrideMap(skillRetrainOverrides),
                                  effective.maxAbilityScore, vm_.content());
        });
    vm_.message_ = result.done ? QStringLiteral("Background changed.") : QString::fromStdString(result.note);
    vm_.refresh();
    return result.done ? QString() : QString::fromStdString(result.note);
}

void CharacterProgression::answerBackgroundMisses(bool take) {
    if (!vm_.document_) return;
    const std::vector<std::string> operations = take ? std::vector<std::string>{"dnd5e.background_swap"} : std::vector<std::string>{};
    vm_.step(take ? "Added what the background gives" : "Left out what the background also gives", "features", operations, [&](CharacterDocument& working) {
        const bool done = take ? giveBackgroundMisses(working, vm_.content()) : declineBackgroundMisses(working, vm_.content());
        return grimoire::state::OperationResult{done, std::string()};
    });
    vm_.refresh();
}

void CharacterProgression::takeSpeciesMisses(const QString& ancestryId, const QStringList& abilities) {
    if (!vm_.document_) return;
    const EffectiveRules effective = resolveEffectiveRules(vm_.document_->entity(), vm_.allRuleProfiles(), vm_.rules_->hpMode().toStdString());
    const SpeciesPicks picks{ancestryId.toStdString(), toStdStringVector(abilities)};
    vm_.step("Added what the species lets you choose", "features", {"dnd5e.choice_resolution"}, [&](CharacterDocument& working) {
        return grimoire::state::OperationResult{giveSpeciesMisses(working, picks, effective.maxAbilityScore, vm_.content()), std::string()};
    });
    vm_.refresh();
}

void CharacterProgression::declineSpeciesMisses() {
    if (!vm_.document_) return;
    vm_.step("Left out what the species also lets you choose", "features", {}, [&](CharacterDocument& working) {
        return grimoire::state::OperationResult{grimoire::declineSpeciesMisses(working, vm_.content()), std::string()};
    });
    vm_.refresh();
}

// ── choices by group, and what a species, a class or a background is ────────────────────────────────────────────────────────

namespace {

// the step of the builder a kind of choice belongs to
QString groupOfKind(const std::string& kind) {
    if (kind == "skill" || kind == "expertise" || kind == "tool" || kind == "language") return QStringLiteral("skills");
    if (kind == "equipment") return QStringLiteral("equipment");
    if (kind == "spell" || kind == "spellcasting_ability") return QStringLiteral("spells");
    if (kind == "asi") return QStringLiteral("feats");
    return QStringLiteral("features");   // a subclass, a pool of features, anything else
}

}   // namespace

QVariantMap CharacterProgression::choiceProgress() const {
    QVariantMap out;
    for (const char* g : {"skills", "equipment", "spells", "features", "feats"}) out.insert(QString::fromLatin1(g), QVariantMap{{"total", 0}, {"done", 0}});
    if (!vm_.document_) return out;
    const OrderedJson& entity = vm_.document_->entity();
    if (!entity.contains("choices") || !entity["choices"].is_array()) return out;
    for (const auto& state : entity["choices"]) {
        if (!state.is_object() || !state.contains("definition") || !state["definition"].is_object()) continue;
        const QString group = groupOfKind(textMember(state["definition"], "kind"));
        QVariantMap entry = out.value(group).toMap();
        entry["total"] = entry.value("total").toInt() + 1;
        if (flagMember(state, "resolved", false)) entry["done"] = entry.value("done").toInt() + 1;
        out[group] = entry;
    }
    // a class's spell choices owed level by level count as the one choice they are shown as
    for (const auto& g : mergedSpellChoices(*vm_.document_, vm_.content())) {
        QVariantMap entry = out.value(groupOfKind("spell")).toMap();
        const int extra = static_cast<int>(g.ids.size()) - 1;
        entry["total"] = entry.value("total").toInt() - extra;
        if (g.resolved) entry["done"] = entry.value("done").toInt() - extra;
        out[groupOfKind("spell")] = entry;
    }
    return out;
}

QVariantList CharacterProgression::choicesOf(const QString& group) const {
    QVariantList out;
    if (!vm_.document_) return out;
    const OrderedJson& entity = vm_.document_->entity();
    if (!entity.contains("choices") || !entity["choices"].is_array()) return out;
    for (const auto& state : entity["choices"]) {
        if (!state.is_object() || !state.contains("definition") || !state["definition"].is_object()) continue;
        const OrderedJson& def = state["definition"];
        const std::string kind = textMember(def, "kind");
        if (groupOfKind(kind) != group) continue;
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(state, "id"));
        row["prompt"] = QString::fromStdString(textMember(def, "prompt"));
        row["kind"] = QString::fromStdString(kind);
        row["group"] = QString::fromStdString(textMember(def, "equipmentGroup"));   // which part of the starting gear an equipment choice is
        const bool resolved = flagMember(state, "resolved", false);
        row["resolved"] = resolved;
        QStringList picked;
        if (resolved && state.contains("selections") && state["selections"].is_array()) {
            for (const auto& s : state["selections"]) {
                if (!s.is_string()) continue;
                QString text = QString::fromStdString(s.get<std::string>());
                if (text.startsWith(QStringLiteral("feat:"))) text = text.mid(5);
                picked << prettify(text.toStdString());
            }
        }
        const bool skipped = resolved && flagMember(state, "skipped", false);
        row["skipped"] = skipped;
        row["picked"] = skipped ? QStringLiteral("Skipped") : picked.join(QStringLiteral(", "));
        // an equipment choice can be taken back unless it also granted something other than items
        row["canReopen"] = resolved && kind == "equipment" && !(def.contains("grants") && def["grants"].is_array() && !def["grants"].empty());
        out << row;
    }
    // a class's spell choices owed level by level are one row, made or not: the first member's row stands for the group, with every member's picks
    if (group == groupOfKind("spell")) {
        for (const auto& g : mergedSpellChoices(*vm_.document_, vm_.content())) {
            QVariantList kept;
            int first = -1;
            QStringList picked;
            for (const QVariant& v : out) {
                const QVariantMap row = v.toMap();
                const std::string id = row.value("id").toString().toStdString();
                if (std::find(g.ids.begin(), g.ids.end(), id) == g.ids.end()) {
                    kept << v;
                    continue;
                }
                if (!row.value("picked").toString().isEmpty()) picked << row.value("picked").toString();
                if (first < 0) {
                    first = kept.size();
                    kept << v;
                }
            }
            if (first < 0) continue;
            QVariantMap row = kept[first].toMap();
            row["id"] = QString::fromStdString(choiceGroupId(g.ids));
            row["prompt"] = QString::fromStdString(g.prompt);
            row["picked"] = picked.join(QStringLiteral(", "));
            kept[first] = row;
            out = kept;
        }
    }
    return out;
}

namespace {

struct HeldClass {
    std::string classId, subclassId;
    int level;
};
std::vector<HeldClass> heldClasses(const OrderedJson& entity) {
    std::vector<HeldClass> held;
    const OrderedJson& identity = entity["identity"];
    if (identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) {
            held.push_back({textMember(c, "classId"),
                            c.contains("subclassId") && c["subclassId"].is_string() ? c["subclassId"].get<std::string>() : std::string(),
                            intMember(c, "level")});
        }
    } else if (!textMember(identity, "classId").empty()) {
        held.push_back({textMember(identity, "classId"),
                        identity.contains("subclassId") && identity["subclassId"].is_string() ? identity["subclassId"].get<std::string>() : std::string(),
                        characterLevel(entity)});
    }
    return held;
}

bool hasLevel(const OrderedJson& entries, int level) {
    return entries.is_array() && std::any_of(entries.begin(), entries.end(), [&](const OrderedJson& e) { return intMember(e, "level") == level; });
}

int dieAt(const OrderedJson& entries, int level) {
    if (!entries.is_array()) return 0;
    for (const auto& e : entries) {
        if (intMember(e, "level") == level) return intMember(e, "hpDie");
    }
    return 0;
}

QString nameOfClass(const OrderedJson* def, const std::string& id) {
    return def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : prettify(id);
}

}   // namespace

QVariantList CharacterProgression::addableClasses() const {
    if (addableClasses_) return *addableClasses_;
    QVariantList out;
    if (!vm_.document_) return out;
    const OrderedJson& entity = vm_.document_->entity();
    const std::vector<HeldClass> held = heldClasses(entity);
    const EffectiveRules tableRules = vm_.effectiveRules();
    // a table of single-class characters offers no other class to take a level in
    if (!held.empty() && tableRules.allowMulticlass) {
        for (const OrderedJson* def : vm_.content().classesFor(textMember(entity, "rulesetId", "dnd5e-2014"))) {   // an old character has no tag: a 2014 one
            const std::string id = textMember(*def, "id");
            if (std::any_of(held.begin(), held.end(), [&](const HeldClass& h) { return h.classId == id; })) continue;
            const int die = dieAt(classProgression(*def)["entries"], 1);
            if (die == 0) continue;
            QVariantMap row;
            row["classId"] = QString::fromStdString(id);
            row["name"] = nameOfClass(def, id);
            row["hpDie"] = die;
            // what taking this class asks of the character's abilities, when the table asks (the class it would leave counts as much as this one)
            QStringList needs;
            if (tableRules.multiclassPrerequisites) {
                for (const auto& lack : grimoire::multiclassLacks(*vm_.document_, id, vm_.content())) needs << QString::fromStdString(lack.text);
            }
            row["needs"] = needs.join(QStringLiteral("; "));
            out.push_back(row);
        }
    }
    addableClasses_ = out;
    return out;
}

// levelling: what each class can do next, and the choices waiting
void CharacterProgression::refresh(const OrderedJson& entity, const EffectiveRules& tableRules) {
    levelTargets_.clear();
    addableClasses_.reset();
    pendingChoices_.clear();
    for (const auto& h : heldClasses(entity)) {
        QVariantMap row;
        row["classId"] = QString::fromStdString(h.classId);
        row["name"] = nameOfClass(vm_.content().findClass(h.classId), h.classId);
        row["level"] = h.level;
        row["next"] = h.level + 1;
        QString reason;
        int die = 0;
        const OrderedJson* def = vm_.content().findClass(h.classId);
        if (!def) {
            reason = QStringLiteral("This class is not in the installed content packs.");
        } else {
            // a pack class has its full progression; a homebrew class's is made from the fields its builder wrote
            const OrderedJson progression = classProgression(*def);
            die = dieAt(progression["entries"], h.level + 1);
            if (!h.subclassId.empty()) {
                const OrderedJson* sub = vm_.content().findSubclass(h.classId, h.subclassId);
                if (!sub) reason = QStringLiteral("Its subclass is not in the installed content packs.");
                else if (die == 0 && hasLevel(arrayOrEmpty(*sub, "entries"), h.level + 1)) die = intMember(*def, "hitDie");   // a level only its subclass has
            }
            if (reason.isEmpty() && die == 0) reason = QStringLiteral("Highest level reached.");
        }
        row["hpDie"] = die;
        row["reason"] = reason;
        row["canLevel"] = reason.isEmpty();
        levelTargets_.push_back(row);
    }
    OrderedJson pending = describePendingChoices(*vm_.document_, vm_.content(), tableRules.featsEnabled, tableRules.skillOverlapMode);
    foldSpellGroups(pending, mergedSpellChoices(*vm_.document_, vm_.content()));
    markCampaignRefusals(pending, vm_.campaignAsk());   // what the campaign's package rules do not allow is shown, and cannot be taken
    addOptionPictures(pending, vm_.content());
    pendingChoices_ = toVariant(pending).toList();
    backgroundMisses_.clear();
    for (const auto& line : grimoire::backgroundMisses(entity, vm_.content())) backgroundMisses_ << QString::fromStdString(line);
    speciesMisses_.clear();
    if (const grimoire::SpeciesMisses misses = grimoire::speciesMisses(entity, vm_.content()); misses.ancestry || misses.abilities) {
        const OrderedJson& identity = objectOrEmpty(entity, "identity");
        speciesMisses_ =
            vm_.creation()->speciesAsks(QString::fromStdString(textMember(identity, "raceId")), QString::fromStdString(textMember(identity, "subRaceId")));
        if (!misses.ancestry) speciesMisses_.remove("ancestry");
        if (!misses.abilities) speciesMisses_.remove("raises");
    }
}
