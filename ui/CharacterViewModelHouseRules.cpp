// CharacterViewModel, house rules: overrides, rule profiles, custom features and rulings, changing ruleset, the hit-point checks.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

void CharacterViewModel::applyCharacterOverride(const QString& stat, const QString& operation, double value, const QString& label) {
    if (!document_) return;
    const EffectiveRules rules = effectiveRules();
    OverrideSpec spec;
    spec.stat = stat.toStdString();
    spec.operation = operation.toStdString();
    spec.value = value;
    spec.label = label.toStdString();
    // the table's lock is core's to enforce: a refused edit leaves the sheet and the history as they were
    const auto result = state_.run(*document_, "Free Edit: " + label.toStdString(), "other", [&](CharacterDocument& working) {
        const OverrideResult applied = applyFreeEdit(working, ids_, spec, rules, &content());
        return grimoire::state::OperationResult{applied.done, applied.note};
    });
    message_ = result.refused ? QString::fromStdString(result.note) : QStringLiteral("%1 overridden.").arg(label);
    if (result.committed) persist();
    refresh();
}

void CharacterViewModel::cancelCharacterOverride(const QString& overrideId) {
    if (!document_) return;
    const EffectiveRules rules = effectiveRules();
    const auto result = state_.run(*document_, "Free Edit cancelled", "other", [&](CharacterDocument& working) {
        const OverrideResult cancelled = cancelFreeEdit(working, overrideId.toStdString(), rules, &content());
        return grimoire::state::OperationResult{cancelled.done, cancelled.note};
    });
    message_ = result.refused ? QString::fromStdString(result.note) : QStringLiteral("Override cancelled.");
    if (result.committed) persist();
    refresh();
}

QVariantList CharacterViewModel::characterOverrides() const {
    QVariantList out;
    if (!document_) return out;
    for (const auto& o : activeCharacterOverrides(document_->entity())) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(o, "id"));
        row["stat"] = QString::fromStdString(textMember(o, "stat"));
        row["operation"] = QString::fromStdString(textMember(o, "operation"));
        row["value"] = o.value("value", 0.0);
        row["label"] = QString::fromStdString(textMember(o, "label"));
        out.push_back(row);
    }
    return out;
}

void CharacterViewModel::setHpMode(const QString& mode) {
    if (mode != QStringLiteral("fixed") && mode != QStringLiteral("max") && mode != QStringLiteral("rolled")) return;
    hpMode_ = mode;
    QSettings settings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
    settings.setValue(QStringLiteral("hpMode"), mode);
    emit changed();
}

// ── custom rule profiles (G03) ──

namespace {

QVariant jsonScalarToVariant(const OrderedJson& v) {
    if (v.is_boolean()) return v.get<bool>();
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_number()) return v.get<double>();
    if (v.is_string()) return QString::fromStdString(v.get<std::string>());
    return QVariant();
}

} // namespace

EffectiveRules CharacterViewModel::effectiveRules() const {
    if (!document_) return EffectiveRules{};
    return resolveEffectiveRules(document_->entity(), allRuleProfiles(), hpMode_.toStdString());
}

std::vector<RuleProfile> CharacterViewModel::allRuleProfiles() const {
    std::vector<RuleProfile> out = builtinRuleProfiles();
    if (!store_) return out;
    for (const std::string& text : store_->ruleProfileRecords()) {
        try {
            const OrderedJson j = OrderedJson::parse(text);
            RuleProfile p;
            p.id = textMember(j, "id");
            if (p.id.empty()) continue;
            p.name = textMember(j, "name");
            p.baseRulesetId = textMember(j, "baseRulesetId");
            p.sourceKind = textMember(j, "sourceKind", "local");
            p.rules = j.contains("rules") && j["rules"].is_object() ? j["rules"] : OrderedJson::object();
            p.createdAt = j.value("createdAt", static_cast<int64_t>(0));
            p.updatedAt = j.value("updatedAt", static_cast<int64_t>(0));
            if (j.contains("changes") && j["changes"].is_array()) p.changes = j["changes"];
            out.push_back(p);
        } catch (const std::exception&) {
            // a record this build cannot parse is skipped, not fatal -- same tolerance HomebrewStore's own records get
        }
    }
    return out;
}

QVariantList CharacterViewModel::ruleProfiles() const {
    QVariantList out;
    const std::string activeId = document_ ? textMember(document_->entity(), "customRuleProfileId") : std::string();
    const std::string ruleset = document_ ? textMember(document_->entity(), "rulesetId") : std::string();
    for (const auto& p : allRuleProfiles()) {
        QVariantMap row;
        row["id"] = QString::fromStdString(p.id);
        row["name"] = QString::fromStdString(p.name);
        row["baseRulesetId"] = QString::fromStdString(p.baseRulesetId);
        row["sourceKind"] = QString::fromStdString(p.sourceKind);
        row["preset"] = isPresetProfileId(p.id);
        row["compatible"] = isRuleProfileCompatible(p, ruleset);
        row["active"] = p.id == activeId;
        row["hpMode"] = QString::fromStdString(textMember(p.rules, "hpMode", "fixed"));
        row["abilityGenerationMode"] = QString::fromStdString(
            resolveEffectiveRules(OrderedJson{{"rulesetId", p.baseRulesetId}, {"customRuleProfileId", p.id}}, {p}, "fixed").abilityGenerationMode);
        QVariantList history;   // newest first, for the editor
        for (auto it = p.changes.rbegin(); it != p.changes.rend(); ++it) {
            history.push_back(QVariantMap{{"at", static_cast<qlonglong>(it->value("at", static_cast<int64_t>(0)))},
                                          {"by", QString::fromStdString(it->value("by", std::string()))},
                                          {"summary", QString::fromStdString(it->value("summary", std::string()))}});
        }
        row["changes"] = history;
        const OrderedJson customRulesJson =
            p.rules.contains("customRules") && p.rules["customRules"].is_object() ? p.rules["customRules"] : OrderedJson::object();
        row["hpMinHalfDie"] = customRulesJson.value("hpMinHalfDie", false);
        row["bonusFeatEveryLevel"] = customRulesJson.value("bonusFeatEveryLevel", false);
        row["allowMulticlass"] = !(p.rules.contains("allowMulticlass") && p.rules["allowMulticlass"].is_boolean()) || p.rules["allowMulticlass"].get<bool>();
        row["multiclassPrerequisites"] =
            !(p.rules.contains("multiclassPrerequisites") && p.rules["multiclassPrerequisites"].is_boolean()) || p.rules["multiclassPrerequisites"].get<bool>();
        row["maxAbilityScore"] =
            (p.rules.contains("maxAbilityScore") && p.rules["maxAbilityScore"].is_number()) ? QVariant(p.rules["maxAbilityScore"].get<int>()) : QVariant();
        QVariantMap customRules;
        for (const auto& [key, value] : customRulesJson.items()) customRules[QString::fromStdString(key)] = jsonScalarToVariant(value);
        row["customRules"] = customRules;
        out.push_back(row);
    }
    return out;
}

QVariantMap CharacterViewModel::saveRuleProfile(const QString& id, const QVariantMap& draft) {
    QVariantMap result;
    const std::string targetId = id.toStdString();
    if (!targetId.empty() && isPresetProfileId(targetId)) {
        result["ok"] = false;
        result["error"] = QStringLiteral("Built-in rule sets cannot be edited.");
        return result;
    }
    const QString name = draft.value("name").toString().trimmed();
    if (name.isEmpty()) {
        result["ok"] = false;
        result["error"] = QStringLiteral("Name the rule profile.");
        return result;
    }

    RuleProfile profile;
    profile.id = targetId.empty() ? itemInstanceId(ids_) : targetId;
    profile.name = name.toStdString();
    profile.baseRulesetId = draft.value("baseRulesetId").toString().toStdString();
    if (profile.baseRulesetId.empty()) {
        profile.baseRulesetId = document_ ? textMember(document_->entity(), "rulesetId", "dnd5e-2014") : std::string("dnd5e-2014");
    }
    profile.sourceKind = "local";

    // the editor's members are set; whatever else the profile carries (the phone app's own point-buy table, a member a later build adds) is kept as it was
    OrderedJson previousRules = OrderedJson::object();
    if (!targetId.empty()) {
        for (const auto& existing : allRuleProfiles()) {
            if (existing.id == targetId) previousRules = existing.rules;
        }
    }
    ProfileEdit edit;
    edit.hpMode = draft.value("hpMode", QStringLiteral("fixed")).toString().toStdString();
    const QVariant maxAbilityScore = draft.value("maxAbilityScore");
    if (maxAbilityScore.isValid() && !maxAbilityScore.isNull()) edit.maxAbilityScore = maxAbilityScore.toInt();
    edit.abilityGenerationMode = draft.value("abilityGenerationMode").toString().toStdString();
    if (draft.contains("allowMulticlass")) edit.allowMulticlass = draft.value("allowMulticlass").toBool();
    if (draft.contains("multiclassPrerequisites")) edit.multiclassPrerequisites = draft.value("multiclassPrerequisites").toBool();

    OrderedJson customRules = OrderedJson::object();
    const QVariantMap draftCustomRules = draft.value("customRules").toMap();
    for (const auto& def : grimoire::houseRuleCatalog()) {
        const QString key = QString::fromStdString(def.key);
        if (!draftCustomRules.contains(key)) continue;
        const QVariant v = draftCustomRules.value(key);
        if (def.kind == "boolean") customRules[def.key] = v.toBool();
        else if (def.kind == "number") customRules[def.key] = v.toInt();
        else customRules[def.key] = v.toString().toStdString();   // "choice"
    }
    edit.customRules = customRules;
    profile.rules = editedProfileRules(previousRules, edit);

    if (const QString error = storeRuleProfile(profile); !error.isEmpty()) {
        result["ok"] = false;
        result["error"] = error;
        return result;
    }
    result["ok"] = true;
    result["id"] = QString::fromStdString(profile.id);
    refresh();
    return result;
}

QString CharacterViewModel::storeRuleProfile(RuleProfile& profile) {
    if (!store_) return QStringLiteral("Rule profiles cannot be saved on this computer.");
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    // ADR-001: house-rule values stay live, so every edit leaves a record of what changed (there are no accounts on this device: "this device");
    // an existing profile keeps its first creation time
    std::optional<RuleProfile> previous;
    for (const auto& existing : allRuleProfiles())
        if (existing.id == profile.id) previous = existing;
    profile.createdAt = previous ? previous->createdAt : nowMs;
    profile.updatedAt = nowMs;
    recordProfileEdit(previous ? &*previous : nullptr, profile, nowMs, "this device");
    OrderedJson record = OrderedJson::object();
    record["id"] = profile.id;
    record["name"] = profile.name;
    record["baseRulesetId"] = profile.baseRulesetId;
    record["sourceKind"] = profile.sourceKind;
    record["rules"] = profile.rules;
    record["createdAt"] = profile.createdAt;
    record["updatedAt"] = profile.updatedAt;
    record["changes"] = profile.changes;
    try {
        store_->saveRuleProfile(profile.id, profile.name, profile.baseRulesetId, record.dump());
    } catch (const std::exception& e) {
        return QStringLiteral("The rule profile could not be saved: %1").arg(e.what());
    }
    return QString();
}

bool CharacterViewModel::profileUsedByOthers(const std::string& profileId) const {
    if (!store_ || profileId.empty()) return false;
    const std::string self = document_ ? document_->id() : std::string();
    for (const auto& summary : store_->list()) {
        if (summary.id == self) continue;
        const auto text = store_->load(summary.id);
        if (!text) continue;
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok() && textMember(parsed.document->entity(), "customRuleProfileId") == profileId) return true;
    }
    return false;
}

void CharacterViewModel::deleteRuleProfile(const QString& id) {
    const std::string targetId = id.toStdString();
    if (isPresetProfileId(targetId)) {
        message_ = QStringLiteral("Built-in rule sets cannot be deleted.");
        refresh();
        return;
    }
    // this only guards the OPEN character, not every character kept on this computer (unlike mobile's full in-use scan) --
    // a closed character that still names a deleted profile simply falls back to default rules (resolveEffectiveRules),
    // the same safe degradation an incompatible or already-missing profile gets.
    if (document_ && textMember(document_->entity(), "customRuleProfileId") == targetId) {
        message_ = QStringLiteral("This character is using that rule profile. Change its rules first.");
        refresh();
        return;
    }
    if (store_ && store_->deleteRuleProfile(targetId)) message_ = QStringLiteral("Rule profile deleted.");
    refresh();
}

void CharacterViewModel::selectRuleProfile(const QString& id) {
    if (!document_) return;
    const auto profiles = allRuleProfiles();
    if (id.isEmpty()) {
        if (textMember(document_->entity(), "customRuleProfileId").empty()) return;   // already using the default
        step("Rules cleared", "other", {}, [&](CharacterDocument& working) {
            clearCharacterRuleProfile(working);
            return grimoire::state::OperationResult{true, std::string()};
        });
        message_ = QStringLiteral("Using the device default rules.");
        refresh();
        return;
    }
    const std::string targetId = id.toStdString();
    const auto it = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == targetId; });
    if (it == profiles.end() || !isRuleProfileCompatible(*it, textMember(document_->entity(), "rulesetId"))) {
        message_ = QStringLiteral("That rule profile is not available for this character.");
        refresh();
        return;
    }
    step("Rules changed to " + it->name, "other", {},
         [&](CharacterDocument& working) { return grimoire::state::OperationResult{setCharacterRuleProfile(working, targetId, profiles), std::string()}; });
    message_ = QStringLiteral("Using “%1”.").arg(QString::fromStdString(it->name));
    refresh();
}

QVariantList CharacterViewModel::houseRuleCatalog() const {
    QVariantList out;
    for (const auto& def : grimoire::houseRuleCatalog()) {
        QVariantMap row;
        row["key"] = QString::fromStdString(def.key);
        row["label"] = QString::fromStdString(def.label);
        row["section"] = QString::fromStdString(def.section);
        row["kind"] = QString::fromStdString(def.kind);
        QVariantList options;
        for (const auto& o : def.options) {
            QVariantMap om;
            om["value"] = QString::fromStdString(o.value);
            om["label"] = QString::fromStdString(o.label);
            options.push_back(om);
        }
        row["options"] = options;
        row["default"] = jsonScalarToVariant(def.defaultValue);
        row["reminderOnly"] = def.reminderOnly;
        out.push_back(row);
    }
    return out;
}

void CharacterViewModel::removeHitPointExcess() {
    if (!document_) return;
    const LevelRules rules = toLevelRules(effectiveRules());
    const HitPointFix r = stepResult<HitPointFix>("Hit points corrected", "hit points", {}, true,
                                                  [&](CharacterDocument& working) { return removeHitPointPlaceholder(working, content(), rules); });
    message_ = r.done ? QStringLiteral("Ten hit points taken off.") : QString::fromStdString(r.note);
    refresh();
}

QVariantMap CharacterViewModel::hitPointCheck() const {
    QVariantMap out{{"known", false}, {"fromLevels", 0}, {"current", 0}, {"difference", 0}, {"canRecalculate", false}, {"text", QString()}};
    if (!document_) return out;
    const HitPointCheck check = grimoire::checkHitPoints(*document_, content(), toLevelRules(effectiveRules()));
    out["known"] = check.known;
    out["fromLevels"] = check.fromLevels;
    out["current"] = check.current;
    out["difference"] = check.difference;
    out["canRecalculate"] = check.known && check.difference != 0;
    if (!check.known) {
        out["text"] = QString::fromStdString(check.note);
    } else if (check.difference == 0) {
        out["text"] = QStringLiteral("Its levels give %1 hit points, which is the maximum it has. There is nothing to correct.").arg(check.fromLevels);
    } else {
        out["text"] =
            QStringLiteral(
                "Its levels give %1 hit points at its present Constitution, and the maximum on the sheet is %2 (%3 %4). Setting the maximum changes it to %1; "
                "what is current is kept within it.")
                .arg(check.fromLevels)
                .arg(check.current)
                .arg(std::abs(check.difference))
                .arg(check.difference > 0 ? QStringLiteral("more") : QStringLiteral("fewer"));
    }
    return out;
}

QString CharacterViewModel::recalculateHitPoints() {
    if (!document_) return QStringLiteral("No character is open.");
    const LevelRules rules = toLevelRules(effectiveRules());
    const HitPointFix r = stepResult<HitPointFix>("Hit points recalculated", "hit points", {}, true,
                                                  [&](CharacterDocument& working) { return grimoire::recalculateHitPoints(working, content(), rules); });
    message_ = r.done ? QStringLiteral("Maximum hit points set from the levels.") : QString::fromStdString(r.note);
    refresh();
    return r.done ? QString() : QString::fromStdString(r.note);
}

void CharacterViewModel::keepHitPoints() {
    if (!document_) return;
    const HitPointFix r =
        stepResult<HitPointFix>("Hit points kept", "hit points", {}, true, [&](CharacterDocument& working) { return grimoire::keepHitPoints(working); });
    message_ = r.done ? QString() : QString::fromStdString(r.note);
    refresh();
}

QVariantList CharacterViewModel::customFeatures() const {
    QVariantList out;
    if (!document_) return out;
    for (const auto& f : customFeaturesOf(document_->entity())) {
        QVariantMap m;
        m["id"] = QString::fromStdString(textMember(f, "id"));
        m["name"] = QString::fromStdString(textMember(f, "name"));
        m["description"] = QString::fromStdString(textMember(f, "description"));
        m["addedAt"] = static_cast<qlonglong>(f.value("addedAt", int64_t(0)));
        m["dm"] = f.contains("addedBy") && f["addedBy"] == "dm";   // a ruling of the DM's
        m["modes"] = modeSwitchesOf(OrderedJson::array({f}), document_->entity(), std::string());
        out << m;
    }
    return out;
}

QVariantMap CharacterViewModel::newCustomTrait() const { return toVariant(newDraftTrait("", "t1")).toMap(); }

QString CharacterViewModel::addCustomFeature(const QVariantMap& draftTrait) {
    if (!document_) return QStringLiteral("No character is open.");
    if (freeEditLocked_) return kHandEditLocked;
    // the form sends the modes beside the trait (AbilityModesEditor); they are not part of the trait the homebrew compiler reads
    QVariantMap trait = draftTrait;
    const std::vector<ModeEdits> modes = modesFromForm(trait.take("modes").toList());
    const OrderedJson draft = OrderedJson::parse(QJsonDocument::fromVariant(trait).toJson(QJsonDocument::Compact).toStdString());
    const QString name = draftTrait.value("name").toString().trimmed();
    if (name.isEmpty()) return QStringLiteral("Give the feature a name.");
    std::string id;
    const auto run = step("Feature added by hand: " + name.toStdString(), "features", {}, [&](CharacterDocument& working) {
        id = grimoire::addCustomFeature(working, draft, "player", QDateTime::currentMSecsSinceEpoch(), &content(), modes);
        return grimoire::state::OperationResult{!id.empty(), id.empty() ? "The feature could not be added." : ""};
    });
    message_ = run.committed ? QStringLiteral("%1 added by hand.").arg(name) : QString::fromStdString(run.note);
    refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

QVariantList CharacterViewModel::languagesToAdd() const {
    QVariantList out;
    if (!document_) return out;
    for (const auto& [id, name] : grimoire::languagesToAdd(*document_, &content()))
        out << QVariantMap{{"id", QString::fromStdString(id)}, {"name", QString::fromStdString(name)}};
    return out;
}

QString CharacterViewModel::addExtraLanguage(const QString& languageId) {
    if (!document_) return QStringLiteral("No character is open.");
    if (freeEditLocked_) return kHandEditLocked;
    std::string id;
    const auto run = step("Language added by hand", "features", {}, [&](CharacterDocument& working) {
        id = grimoire::addExtraLanguage(working, languageId.toStdString(), QDateTime::currentMSecsSinceEpoch(), &content());
        return grimoire::state::OperationResult{!id.empty(),
                                                id.empty() ? "That language cannot be added: it is already spoken, or it is not one a character picks." : ""};
    });
    message_ = run.committed ? QStringLiteral("Language added.") : QString::fromStdString(run.note);
    refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

namespace {
grimoire::RulingDuration rulingSpan(const QString& unit, int rounds) { return {unit.toStdString(), rounds}; }
}   // namespace

QString CharacterViewModel::addRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList&) {
    if (!document_) return QStringLiteral("No character is open.");
    const QString name = draftTrait.value("name").toString().trimmed();
    if (name.isEmpty()) return QStringLiteral("Give the ruling a name.");
    if (unit == QStringLiteral("rounds") && rounds < 1) return QStringLiteral("Say how many rounds it lasts.");
    const OrderedJson draft = OrderedJson::parse(QJsonDocument::fromVariant(draftTrait).toJson(QJsonDocument::Compact).toStdString());
    const auto span = rulingSpan(unit, rounds);
    std::string id;
    const auto run = step("DM ruling: " + name.toStdString(), "features", {}, [&](CharacterDocument& working) {
        id = grimoire::addRuling(working, draft, span, QDateTime::currentMSecsSinceEpoch(), &content());
        return grimoire::state::OperationResult{!id.empty(), id.empty() ? "The ruling could not be added." : ""};
    });
    message_ = run.committed ? QStringLiteral("Ruling “%1” applied.").arg(name) : QString::fromStdString(run.note);
    refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

QVariantList CharacterViewModel::previewRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList&) const {
    if (!document_) return {};
    if (draftTrait.value("name").toString().trimmed().isEmpty()) return {};
    const OrderedJson draft = OrderedJson::parse(QJsonDocument::fromVariant(draftTrait).toJson(QJsonDocument::Compact).toStdString());
    const auto span = rulingSpan(unit, rounds);
    try {
        const SimulationResult result = simulate(*document_, &content(), [&](CharacterDocument& doc) { grimoire::addRuling(doc, draft, span, 0, &content()); });
        return toVariantRows(buildBackgroundSwapPreviewRows(result));
    } catch (const std::exception&) {   // stored data of the wrong kind: no preview
        return {};
    }
}

QString CharacterViewModel::removeCustomFeature(const QString& id) {
    if (!document_) return QStringLiteral("No character is open.");
    if (freeEditLocked_) {
        // the lock is the DM's: what the DM put on may come off
        bool dm = false;
        for (const auto& f : customFeaturesOf(document_->entity()))
            dm = dm || (textMember(f, "id") == id.toStdString() && f.contains("addedBy") && f["addedBy"] == "dm");
        if (!dm) return kHandEditLocked;
    }
    const auto run = step("Hand-added feature removed", "features", {}, [&](CharacterDocument& working) {
        const bool removed = grimoire::removeCustomFeature(working, id.toStdString(), &content());
        return grimoire::state::OperationResult{removed, removed ? "" : "That feature is no longer on the sheet."};
    });
    message_ = run.committed ? QStringLiteral("Feature removed.") : QString::fromStdString(run.note);
    refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

namespace {
std::vector<grimoire::KnownRuleset> knownRulesets() {
    std::vector<grimoire::KnownRuleset> out;
    for (const QVariant& v : RulesetService::instance().all()) {
        const QVariantMap m = v.toMap();
        out.push_back({m.value("id").toString().toStdString(), m.value("label").toString().toStdString(), m.value("gameId").toString().toStdString(),
                       m.value("gameLabel").toString().toStdString(), m.value("playable", true).toBool()});
    }
    return out;
}
} // namespace

QVariantList CharacterViewModel::rulesetChoices() const {
    QVariantList out;
    if (!document_) return out;
    const std::string current = document_->entity().contains("rulesetId") && document_->entity()["rulesetId"].is_string()
                                    ? document_->entity()["rulesetId"].get<std::string>()
                                    : std::string();
    for (const auto& r : grimoire::sameGameRulesets(knownRulesets(), current)) {
        out << QVariantMap{{"id", QString::fromStdString(r.id)}, {"label", QString::fromStdString(r.label)}, {"current", r.id == current}};
    }
    return out;
}

QVariantMap CharacterViewModel::previewRulesetChange(const QString& targetRulesetId) const {
    QVariantMap out;
    if (!document_) return out;
    try {
        const grimoire::RulesetChangePreview p = grimoire::simulateRulesetChange(*document_, targetRulesetId.toStdString(), knownRulesets(), content());
        out["sameRuleset"] = p.sameRuleset;
        out["blocked"] = p.blocked;
        out["blockedReason"] = QString::fromStdString(p.blockedReason);
        out["canApply"] = grimoire::canApplyRulesetChange(p);
        int compatible = 0, incompatible = 0, unresolved = 0;
        QVariantList content;
        for (const auto& i : p.content) {
            (i.category == "compatible" ? compatible : i.category == "incompatible" ? incompatible : unresolved)++;
            if (i.category == "compatible") continue;   // what fits is only counted
            content << QVariantMap{{"type", QString::fromStdString(i.type)},
                                   {"id", QString::fromStdString(i.id)},
                                   {"name", QString::fromStdString(i.name)},
                                   {"category", QString::fromStdString(i.category)}};
        }
        out["compatible"] = compatible;
        out["incompatible"] = incompatible;
        out["unresolved"] = unresolved;
        out["content"] = content;
        QVariantList issues;
        for (const auto& i : p.issues) issues << QVariantMap{{"severity", QString::fromStdString(i.severity)}, {"message", QString::fromStdString(i.message)}};
        out["issues"] = issues;
        QVariantList changes;
        for (const auto& r : p.changes)
            changes << QVariantMap{
                {"label", QString::fromStdString(r.label)}, {"before", QString::fromStdString(r.before)}, {"after", QString::fromStdString(r.after)}};
        out["changes"] = changes;
        QVariantList pending, invalidated;
        for (const auto& c : p.pendingChoices) pending << QString::fromStdString(c.prompt);
        for (const auto& c : p.invalidatedChoices) invalidated << QString::fromStdString(c.prompt);
        out["pending"] = pending;
        out["invalidated"] = invalidated;
    } catch (const std::exception&) {   // stored data of the wrong kind: no preview, and no switch
        out["blocked"] = true;
        out["blockedReason"] = QStringLiteral("This character could not be read well enough to compare.");
        out["canApply"] = false;
    }
    return out;
}

QString CharacterViewModel::changeRuleset(const QString& targetRulesetId) {
    if (!document_) return QStringLiteral("No character is open.");
    if (freeEditLocked_) return kHandEditLocked;
    const auto known = knownRulesets();
    std::string why;
    const auto run =
        step("Ruleset changed to " + RulesetService::instance().labelOf(targetRulesetId).toStdString(), "rules", {}, [&](CharacterDocument& working) {
            const bool done = grimoire::applyRulesetChange(working, targetRulesetId.toStdString(), known, content(), &why);
            return grimoire::state::OperationResult{done, why};
        });
    message_ =
        run.committed ? QStringLiteral("Ruleset changed to %1.").arg(RulesetService::instance().labelOf(targetRulesetId)) : QString::fromStdString(run.note);
    refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

std::vector<std::string> CharacterViewModel::ruleProfileTexts() const { return store_ ? store_->ruleProfileRecords() : std::vector<std::string>{}; }
