// CharacterViewModel, progression: levelling up, pending choices, feats, multiclassing, pool options, changing background.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

void CharacterViewModel::levelUp(const QString& classId, int roll) { levelUpWith(classId, roll, false); }

void CharacterViewModel::levelUpOverruling(const QString& classId, int roll) { levelUpWith(classId, roll, true); }

void CharacterViewModel::levelUpWith(const QString& classId, int roll, bool overrule) {
    if (!document_) return;
    const ContentPermission permission = campaignPermission("class", classId.toStdString());   // the campaign's package rules: told, never refused
    const EffectiveRules effective = resolveEffectiveRules(document_->entity(), allRuleProfiles(), hpMode_.toStdString());
    const LevelRules rules = levelRulesFor(document_->entity(), effective);
    mechanics::OverruleSet decision;   // the person's decision, and only about the abilities: a table without multiclassing still refuses
    if (overrule) decision.add(restriction::kMulticlassRequirements);
    const LevelUpResult result = stepResult<LevelUpResult>(
        overrule ? "Level up (requirements overruled)" : "Level up", "features", {"dnd5e.level_up", "dnd5e.hit_point_gain", "dnd5e.proficiency_bonus"}, false,
        [&](CharacterDocument& working) {
            return levelUpClass(working, ids_, classId.toStdString(), content(), rules, roll > 0 ? std::optional<int>(roll) : std::nullopt, decision);
        });
    if (result.done) {
        message_ = QStringLiteral("Level %1. %2 more to choose.")
                       .arg(result.characterLevel)
                       .arg(std::max(0, static_cast<int>(describePendingChoices(*document_, content()).size())));
        if (!result.overruled.empty()) message_ += QStringLiteral(" Overruled: the abilities for multiclassing.");
        noteNotAllowed(permission, recordName("class", classId.toStdString()));
    } else {
        message_ = QString::fromStdString(result.note);
    }
    refresh();
}

void CharacterViewModel::resolvePending(const QString& choiceId, const QString& mode, const QStringList& selections, const QStringList& overruled) {
    if (!document_) return;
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
    const std::string skillOverlapMode = effectiveRules().skillOverlapMode;
    mechanics::OverruleSet decision;
    for (const QString& r : overruled) decision.add(r.toStdString());
    const ChoiceResult result = stepResult<ChoiceResult>(
        overruled.isEmpty() ? "Choice made" : "Choice made (overruled)", "features", {"dnd5e.choice_resolution"}, false, [&](CharacterDocument& working) {
            ChoiceResult r;
            if (mode == QStringLiteral("pick")) r = resolveChoice(working, ids_, id, list, content(), skillOverlapMode);
            else if (mode == QStringLiteral("pool")) r = applyPoolChoice(working, id, list, content(), decision);
            else if (mode == QStringLiteral("allocate")) r = applyAllocation(working, id, list, content());
            else if (mode == QStringLiteral("spell"))
                r = applySpellChoices(working, choiceGroupMembersIn(working, id), list, content());   // one choice, or a group of them
            else if (mode == QStringLiteral("expertise")) r = applyExpertise(working, id, list, content());
            else if (mode == QStringLiteral("tool") || mode == QStringLiteral("language"))
                r = applyProficiencyChoice(working, id, mode.toStdString(), list, content());
            else if (mode == QStringLiteral("subclass") && list.size() == 1) {
            // a multiclass character names the class the subclass belongs to
                std::string owner;
                const OrderedJson& entity = working.entity();
                if (entity["identity"].contains("classes") && entity["identity"]["classes"].is_array() && entity["identity"]["classes"].size() > 1) {
                    for (const auto& c : entity["choices"]) {
                        if (textMember(c, "id") == id && c.contains("definition")) owner = textMember(c["definition"], "forClassId");
                    }
                }
                r = applySubclass(working, ids_, id, list[0], owner, content());
            } else {
                r.note = QStringLiteral("This kind of choice cannot be taken here yet.").toStdString();
            }
            return r;
        });
    message_ = result.done ? QStringLiteral("Choice made.") : QString::fromStdString(result.note);
    if (result.done && !result.overruled.empty()) message_ += QStringLiteral(" Overruled: a prerequisite.");
    if (result.done)
        for (const auto& [permission, name] : notAllowed) noteNotAllowed(permission, name);
    if (!result.done &&
        !result.blockedBy.empty()) {   // the Builder's panel sets a row aside before picking it; here it is offered after, as a refused action is
        QStringList ids = overruled;
        for (const auto& b : result.blockedBy) {
            if (!ids.contains(QString::fromStdString(b.id))) ids << QString::fromStdString(b.id);
        }
        offerOverrule(result.blockedBy, [this, choiceId, mode, selections, ids] { resolvePending(choiceId, mode, selections, ids); });
    }
    refresh();
}

void CharacterViewModel::takeAsi(const QString& choiceId, const QStringList& abilities) { takeAsiWith(choiceId, abilities, false); }

// `overruleCap`: the person chose Overrule on the cap (decision 10), for this improvement only
void CharacterViewModel::takeAsiWith(const QString& choiceId, const QStringList& abilities, bool overruleCap) {
    if (!document_) return;
    std::vector<std::pair<std::string, int>> increases;
    for (const auto& a : abilities) {
        const std::string key = a.toStdString();
        auto it = std::find_if(increases.begin(), increases.end(), [&](const auto& p) { return p.first == key; });
        if (it == increases.end()) increases.emplace_back(key, 1);
        else it->second += 1;
    }
    const auto cap = effectiveRules().maxAbilityScore;
    mechanics::OverruleSet decision;
    if (overruleCap) decision.add(restriction::kAbilityCap);
    const ChoiceResult result = stepResult<ChoiceResult>(
        overruleCap ? "Ability scores raised past the cap (overruled)" : "Ability scores raised", "features", {"dnd5e.ability_score_improvement"}, false,
        [&](CharacterDocument& working) {
            return applyAsi(working, choiceId.toStdString(), increases, cap, content(),
                            operationRevisionAtLeast(working.entity(), "dnd5e.ability_score_improvement", kAsiCheckedRevision),
                            operationRevisionAtLeast(working.entity(), "dnd5e.ability_score_improvement", kAsiCapAskedRevision), decision);
        });
    message_ = result.done ? QStringLiteral("Ability scores raised.") : QString::fromStdString(result.note);
    if (result.done && !result.overruled.empty()) message_ += QStringLiteral(" Overruled: the ability cap.");
    if (!result.done && !result.blockedBy.empty()) {
        offerOverrule(result.blockedBy, [this, choiceId, abilities] { takeAsiWith(choiceId, abilities, true); });   // offered, not done: the person decides
        // or the cap raised to what the improvement needs, for this character from now on (decision 1, widened; the phone's words)
        const int needed = abilityCapNeeded(*document_, increases, content());
        capRaise_ = planCapRaise(document_->entity(), document_->name(), needed, allRuleProfiles(),
                                 profileUsedByOthers(textMember(document_->entity(), "customRuleProfileId")));
        if (capRaise_) {
            capRaiseChoice_ = choiceId;
            capRaiseAbilities_ = abilities;
            const QString label = QStringLiteral("Raise the cap to %1").arg(needed);
            overrulable_["raiseCap"] =
                QVariantMap{{"label", label}, {"title", QString::fromStdString(capRaise_->title)}, {"warning", QString::fromStdString(capRaise_->warning)}};
            message_ += QStringLiteral(" ") + label +
                        QStringLiteral(" for this character from now on, or Overrule it for this improvement only. The history says which.");
        }
    }
    refresh();
}

void CharacterViewModel::raiseCapAndRetry() {
    if (!document_ || !capRaise_) return;
    CapRaise plan = *capRaise_;
    const QString choiceId = capRaiseChoice_;
    const QStringList abilities = capRaiseAbilities_;
    // the rules first: if they cannot be kept, nothing is taken
    if (plan.movesOut) plan.profile.id = itemInstanceId(ids_);
    if (const QString error = storeRuleProfile(plan.profile); !error.isEmpty()) {
        message_ = error;
        refresh();
        return;
    }
    std::vector<std::pair<std::string, int>> increases;
    for (const auto& a : abilities) {
        const std::string key = a.toStdString();
        auto it = std::find_if(increases.begin(), increases.end(), [&](const auto& p) { return p.first == key; });
        if (it == increases.end()) increases.emplace_back(key, 1);
        else it->second += 1;
    }
    const std::vector<RuleProfile> profiles = allRuleProfiles();
    const ChoiceResult result =
        stepResult<ChoiceResult>(plan.historyLabel, "features", {"dnd5e.ability_score_improvement"}, false, [&](CharacterDocument& working) {
            if (plan.movesOut && !setCharacterRuleProfile(working, plan.profile.id, profiles)) {
                ChoiceResult refused;
                refused.note = "The new rules could not be given to this character.";
                return refused;
            }
            return applyAsi(working, choiceId.toStdString(), increases, plan.toCap, content(), true, true);
        });
    message_ = result.done ? QStringLiteral("Ability scores raised. The ability cap is now %1.").arg(plan.toCap) : QString::fromStdString(result.note);
    refresh();
}

void CharacterViewModel::takeFeat(const QString& choiceId, const QString& featId, const QString& ability, const QVariantMap& skills) {
    if (!document_) return;
    const ContentPermission permission = campaignPermission("feat", featId.toStdString());   // told, never refused (decision 8)
    FeatPick pick;
    pick.featId = featId.toStdString();
    pick.ability = ability.toStdString();
    for (auto it = skills.begin(); it != skills.end(); ++it) pick.skills[it.key().toStdString()] = it.value().toString().toStdString();
    const EffectiveRules rules = effectiveRules();
    const ChoiceResult result = stepResult<ChoiceResult>("Feat taken", "features", {"dnd5e.ability_score_improvement"}, false, [&](CharacterDocument& working) {
        return applyFeat(working, choiceId.toStdString(), pick, rules.maxAbilityScore, content(), rules.featsEnabled);
    });
    message_ = result.done ? QStringLiteral("Feat taken.") : QString::fromStdString(result.note);
    if (result.done) noteNotAllowed(permission, recordName("feat", featId.toStdString()));
    refresh();
}

QString CharacterViewModel::addFeat(const QString& featId, const QString& ability, const QVariantMap& skills) {
    if (!document_) return QStringLiteral("No character is open.");
    const ContentPermission permission = campaignPermission("feat", featId.toStdString());   // told, never refused (decision 8)
    const std::string choiceId = "extra_feat_" + QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    FeatPick pick;
    pick.featId = featId.toStdString();
    pick.ability = ability.toStdString();
    for (auto it = skills.begin(); it != skills.end(); ++it) pick.skills[it.key().toStdString()] = it.value().toString().toStdString();
    const EffectiveRules rules = effectiveRules();
    // the choice that holds the feat and taking it are one step: if the feat is refused the choice was never added
    const ChoiceResult result = stepResult<ChoiceResult>("Feat added", "features", {"dnd5e.ability_score_improvement"}, false, [&](CharacterDocument& working) {
        OrderedJson& entity = working.entity();
        OrderedJson choice = OrderedJson::object();
        choice["id"] = choiceId;
        choice["definition"] = OrderedJson{{"kind", "asi"}, {"prompt", "An extra feat."}};
        choice["grantedAt"] = characterLevel(entity, 1);
        choice["resolved"] = false;
        if (!entity.contains("choices") || !entity["choices"].is_array()) entity["choices"] = OrderedJson::array();
        entity["choices"].push_back(choice);
        return applyFeat(working, choiceId, pick, rules.maxAbilityScore, content(), rules.featsEnabled);
    });
    if (!result.done) {
        refresh();
        return QString::fromStdString(result.note);
    }
    message_ = QStringLiteral("Feat taken.");
    noteNotAllowed(permission, recordName("feat", featId.toStdString()));
    refresh();
    return {};
}

QString CharacterViewModel::removeFeat(const QString& choiceId) {
    if (!document_) return QStringLiteral("No character is open.");
    const std::string id = choiceId.toStdString();
    if (id.rfind("extra_feat_", 0) != 0) return QStringLiteral("That is not a feat you added here.");
    if (!document_->entity().contains("choices") || !document_->entity()["choices"].is_array()) return QStringLiteral("That choice is not on this character.");

    const auto result = step(
        "Feat removed", "features", {"dnd5e.ability_score_improvement"},
        [&](CharacterDocument& working) {
            OrderedJson& entity = working.entity();
            std::string featId;
            bool found = false;
            OrderedJson kept = OrderedJson::array();
            for (const auto& c : entity["choices"]) {
                if (!found && textMember(c, "id") == id && c.value("resolved", false)) {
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
            reconcileEntity(working, &content());
            return grimoire::state::OperationResult{true, std::string()};
        },
        false);
    if (result.refused) return QString::fromStdString(result.note);
    message_ = QStringLiteral("Feat removed.");
    refresh();
    return {};
}

QVariantList CharacterViewModel::multiclassLacks() const {
    QVariantList out;
    if (!document_) return out;
    for (const auto& lack : grimoire::multiclassLacks(*document_, std::string(), content())) {
        out.push_back(QVariantMap{{"classId", QString::fromStdString(lack.classId)}, {"text", QString::fromStdString(lack.text)}});
    }
    return out;
}

QVariantList CharacterViewModel::multiclassLacksFor(const QVariantMap& values) const {
    QVariantList out;
    const QString exportedAt = QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);
    grimoire::CountingIds previewIds;   // the check's character is thrown away: its ids are never kept
    const CreationResult made = createCharacterUnderProfile(specFrom(values), previewIds, values.value("ruleProfileId").toString().toStdString(),
                                                            allRuleProfiles(), hpMode_.toStdString(), content(), exportedAt.toStdString());
    if (!made.character) return out;
    for (const auto& lack : grimoire::multiclassLacks(*made.character, std::string(), content())) {
        out.push_back(QVariantMap{{"classId", QString::fromStdString(lack.classId)}, {"text", QString::fromStdString(lack.text)}});
    }
    return out;
}

QVariantList CharacterViewModel::featList() const {
    if (!document_) return {};
    OrderedJson feats = describeFeats(*document_, content());
    markCampaignRefusedFeats(feats, campaignAsk());
    if (feats.is_array())
        for (auto& f : feats) addPicture(f, content(), "feat");
    return toVariant(feats).toList();
}

QVariantMap CharacterViewModel::projectLevels(const QStringList& classIds) const {
    QVariantMap out;
    if (!document_) {
        out["ok"] = false;
        out["note"] = QStringLiteral("No character is open.");
        return out;
    }
    const EffectiveRules effective = resolveEffectiveRules(document_->entity(), allRuleProfiles(), hpMode_.toStdString());
    std::vector<std::string> ids;
    for (const QString& id : classIds) ids.push_back(id.toStdString());
    const Projection plan = grimoire::projectLevels(*document_, ids, content(), levelRulesFor(document_->entity(), effective));
    QVariantList steps;
    for (const auto& s : plan.steps) {
        QVariantMap m;
        m["characterLevel"] = s.characterLevel;
        m["classId"] = QString::fromStdString(s.classId);
        m["className"] = classNameOf(content(), s.classId);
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

QVariantMap CharacterViewModel::previewLevelUp(const QString& classId, int roll, bool overrule) const {
    grimoire::CountingIds previewIds;   // the preview's copy is thrown away: its ids are never kept
    QVariantMap out;
    if (!document_) {
        out["ok"] = false;
        out["note"] = QStringLiteral("No character is open.");
        return out;
    }
    // what the campaign's package rules say of the class, shown before a roll is asked for; never a refusal (decision 8)
    if (const ContentPermission permission = campaignPermission("class", classId.toStdString()); !permission.allowed)
        out["campaignNotice"] = QStringLiteral("Not allowed by %1").arg(QString::fromStdString(permission.message));
    const EffectiveRules effective = resolveEffectiveRules(document_->entity(), allRuleProfiles(), hpMode_.toStdString());
    LevelRules rules = levelRulesFor(document_->entity(), effective);
    QString note;
    if (rules.hpMode == "rolled" && roll <= 0) {   // nothing rolled yet: show the average, which is what the fixed mode takes
        rules.hpMode = "fixed";
        note = QStringLiteral("Hit points use the average roll.");
    }
    mechanics::OverruleSet decision;
    if (overrule) decision.add(restriction::kMulticlassRequirements);
    LevelUpResult step;
    const SimulationResult result = simulate(*document_, &content(), [&](CharacterDocument& doc) {
        step = levelUpClass(doc, previewIds, classId.toStdString(), content(), rules, roll > 0 ? std::optional<int>(roll) : std::nullopt, decision);
    });
    out["ok"] = step.done;
    out["note"] = step.done ? note : QString::fromStdString(step.note);
    if (step.done) out["rows"] = toVariantRows(buildLevelUpPreviewRows(result, &content()));
    return out;
}

QString CharacterViewModel::replacePoolOption(const QString& choiceId, const QString& oldOptionId, const QString& newOptionId, const QStringList& overruled) {
    if (!document_) return QStringLiteral("No character is open.");
    mechanics::OverruleSet decision;
    for (const QString& r : overruled) decision.add(r.toStdString());
    const ChoiceResult result = stepResult<ChoiceResult>(overruled.isEmpty() ? "Option replaced" : "Option replaced (overruled)", "features",
                                                         {"dnd5e.choice_resolution"}, true, [&](CharacterDocument& working) {
                                                             return grimoire::replacePoolOption(working, choiceId.toStdString(), oldOptionId.toStdString(),
                                                                                                newOptionId.toStdString(), content(), decision);
                                                         });
    message_ = result.done ? QStringLiteral("Option replaced.") : QString::fromStdString(result.note);
    if (result.done && !result.overruled.empty()) message_ += QStringLiteral(" Overruled: a prerequisite.");
    if (!result.done && !result.blockedBy.empty()) {   // refused for a prerequisite the swap itself takes away: offered, so the dialog can say so
        QStringList ids = overruled;
        for (const auto& b : result.blockedBy) {
            if (!ids.contains(QString::fromStdString(b.id))) ids << QString::fromStdString(b.id);
        }
        offerOverrule(result.blockedBy, [this, choiceId, oldOptionId, newOptionId, ids] { replacePoolOption(choiceId, oldOptionId, newOptionId, ids); });
    }
    refresh();
    return result.done ? QString() : QString::fromStdString(result.note);
}

QVariantList CharacterViewModel::replaceablePoolOptions() const {
    QVariantList out;
    if (!document_) return out;
    const OrderedJson& entity = document_->entity();
    if (!entity.contains("choices") || !entity["choices"].is_array()) return out;
    for (const auto& c : entity["choices"]) {
        if (!c.value("resolved", false)) continue;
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

QVariantList CharacterViewModel::poolOptionCandidates(const QString& choiceId, const QString& oldOptionId) const {
    QVariantList out;
    if (!document_) return out;
    const OrderedJson rows = grimoire::poolOptionCandidates(*document_, choiceId.toStdString(), oldOptionId.toStdString(), content());
    for (const auto& r : rows) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(r, "id"));
        row["label"] = QString::fromStdString(textMember(r, "label"));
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

} // namespace

QVariantList CharacterViewModel::changeableBackgrounds() const {
    QVariantList out;
    if (!document_) return out;
    const std::string ruleset = textMember(document_->entity(), "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(document_->entity(), "rulesetId");
    for (const OrderedJson* r : content().recordsFor("background", ruleset)) {
        const std::string id = r->value("id", std::string());
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["name"] = QString::fromStdString(r->value("name", id));
        out.push_back(row);
    }
    return out;
}

QVariantMap CharacterViewModel::backgroundFlexAsiFor(const QString& backgroundId) const {
    QVariantMap out;
    out["flexibleAsi"] = QVariant();
    const OrderedJson* r = content().findRecord("background", backgroundId.toStdString());
    if (!r || !r->contains("flexibleAsi") || !(*r)["flexibleAsi"].is_object()) return out;
    const OrderedJson& flex = (*r)["flexibleAsi"];
    const OrderedJson& mode = flex.contains("mode") && flex["mode"].is_object() ? flex["mode"] : OrderedJson::object();
    if (textMember(mode, "kind") != "two_one_or_three_one") return out;   // the only mode this build compiles
    QVariantMap info;
    info["prompt"] = QString::fromStdString(textMember(flex, "prompt"));
    QStringList restrictTo;
    if (mode.contains("restrictTo") && mode["restrictTo"].is_array()) {
        for (const auto& a : mode["restrictTo"]) {
            if (a.is_string()) restrictTo << QString::fromStdString(a.get<std::string>());
        }
    }
    info["restrictTo"] = restrictTo;
    out["flexibleAsi"] = info;
    return out;
}

QVariantList CharacterViewModel::backgroundSkillRetrainChecklist() const {
    QVariantList out;
    if (!document_) return out;
    for (const auto& skill : backgroundSkillRetrainSuggestions(document_->entity())) {
        QVariantMap row;
        row["skill"] = QString::fromStdString(skill);
        row["label"] = prettify(skill);
        row["suggested"] = true;
        out.push_back(row);
    }
    return out;
}

QVariantList CharacterViewModel::previewBackgroundSwap(const QString& newBackgroundId, const QStringList& flexAsiPicks,
                                                       const QVariantMap& skillRetrainOverrides) const {
    if (!document_) return {};
    const std::vector<std::string> picks = toStdStringVector(flexAsiPicks);
    const std::map<std::string, bool> overrides = toSkillOverrideMap(skillRetrainOverrides);
    const EffectiveRules effective = resolveEffectiveRules(document_->entity(), allRuleProfiles(), hpMode_.toStdString());
    const std::string targetId = newBackgroundId.toStdString();
    const SimulationResult result = simulate(*document_, &content(), [&](CharacterDocument& doc) {
        (void)swapBackground(doc, targetId, picks, overrides, effective.maxAbilityScore,
                             content());   // a preview: a swap that is refused changes nothing, so it shows no rows
    });
    QVariantList out;
    for (const auto& row : buildBackgroundSwapPreviewRows(result)) {
        out.push_back(QVariantMap{
            {"label", QString::fromStdString(row.label)}, {"before", QString::fromStdString(row.before)}, {"after", QString::fromStdString(row.after)}});
    }
    return out;
}

QString CharacterViewModel::changeBackground(const QString& newBackgroundId, const QStringList& flexAsiPicks, const QVariantMap& skillRetrainOverrides) {
    if (!document_) return QStringLiteral("No character is open.");
    const EffectiveRules effective = resolveEffectiveRules(document_->entity(), allRuleProfiles(), hpMode_.toStdString());
    const BackgroundSwapResult result =
        stepResult<BackgroundSwapResult>("Background changed", "features", {"dnd5e.background_swap"}, true, [&](CharacterDocument& working) {
            return swapBackground(working, newBackgroundId.toStdString(), toStdStringVector(flexAsiPicks), toSkillOverrideMap(skillRetrainOverrides),
                                  effective.maxAbilityScore, content());
        });
    message_ = result.done ? QStringLiteral("Background changed.") : QString::fromStdString(result.note);
    refresh();
    return result.done ? QString() : QString::fromStdString(result.note);
}

int CharacterViewModel::improvementsAhead(const QString& classId, int level, const QString& profileId, const QString& rulesetId) const {
    const EffectiveRules rules = effectiveRulesFor(profileId.toStdString(), rulesetId.toStdString(), allRuleProfiles(), hpMode_.toStdString());
    return improvementChoicesAhead(classId.toStdString(), level, content(), toLevelRules(rules));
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

} // namespace

QVariantMap CharacterViewModel::choiceProgress() const {
    QVariantMap out;
    for (const char* g : {"skills", "equipment", "spells", "features", "feats"}) out.insert(QString::fromLatin1(g), QVariantMap{{"total", 0}, {"done", 0}});
    if (!document_) return out;
    const OrderedJson& entity = document_->entity();
    if (!entity.contains("choices") || !entity["choices"].is_array()) return out;
    for (const auto& state : entity["choices"]) {
        if (!state.is_object() || !state.contains("definition") || !state["definition"].is_object()) continue;
        const QString group = groupOfKind(textMember(state["definition"], "kind"));
        QVariantMap entry = out.value(group).toMap();
        entry["total"] = entry.value("total").toInt() + 1;
        if (state.value("resolved", false)) entry["done"] = entry.value("done").toInt() + 1;
        out[group] = entry;
    }
    // a class's spell choices owed level by level count as the one choice they are shown as
    for (const auto& g : mergedSpellChoices(*document_, content())) {
        QVariantMap entry = out.value(groupOfKind("spell")).toMap();
        const int extra = static_cast<int>(g.ids.size()) - 1;
        entry["total"] = entry.value("total").toInt() - extra;
        if (g.resolved) entry["done"] = entry.value("done").toInt() - extra;
        out[groupOfKind("spell")] = entry;
    }
    return out;
}

QVariantList CharacterViewModel::choicesOf(const QString& group) const {
    QVariantList out;
    if (!document_) return out;
    const OrderedJson& entity = document_->entity();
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
        const bool resolved = state.value("resolved", false);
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
        const bool skipped = resolved && state.value("skipped", false);
        row["skipped"] = skipped;
        row["picked"] = skipped ? QStringLiteral("Skipped") : picked.join(QStringLiteral(", "));
        // an equipment choice can be taken back unless it also granted something other than items
        row["canReopen"] = resolved && kind == "equipment" && !(def.contains("grants") && def["grants"].is_array() && !def["grants"].empty());
        out << row;
    }
    // a class's spell choices owed level by level are one row, made or not: the first member's row stands for the group, with every member's picks
    if (group == groupOfKind("spell")) {
        for (const auto& g : mergedSpellChoices(*document_, content())) {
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
