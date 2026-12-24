// The rules the open character plays by (CharacterRules.h): the rule profiles to choose from and the one chosen, the device's hit point mode, the
// ruleset, and what the rules say on the sheet.
#include "ui/CharacterRules.h"
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

#include <QSettings>
#include <chrono>

using namespace grimoire;

CharacterRules::CharacterRules(CharacterViewModel& vm) : QObject(&vm), vm_(vm) {
    connect(&vm, &CharacterViewModel::changed, this, &CharacterRules::changed);
    QSettings settings;
    const QString mode = settings.value(QStringLiteral("hpMode"), QStringLiteral("fixed")).toString();
    if (mode == QStringLiteral("fixed") || mode == QStringLiteral("max") || mode == QStringLiteral("rolled")) hpMode_ = mode;
}

namespace {

QVariant jsonScalarToVariant(const OrderedJson& v) {
    if (v.is_boolean()) return v.get<bool>();
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_number()) return v.get<double>();
    if (v.is_string()) return QString::fromStdString(v.get<std::string>());
    return QVariant();
}

} // namespace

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

void CharacterRules::setHpMode(const QString& mode) {
    if (mode != QStringLiteral("fixed") && mode != QStringLiteral("max") && mode != QStringLiteral("rolled")) return;
    hpMode_ = mode;
    QSettings settings;
    settings.setValue(QStringLiteral("hpMode"), mode);
    emit vm_.changed();
}

QVariantList CharacterRules::ruleProfiles() const {
    QVariantList out;
    const std::string activeId = vm_.document_ ? textMember(vm_.document_->entity(), "customRuleProfileId") : std::string();
    const std::string ruleset = vm_.document_ ? textMember(vm_.document_->entity(), "rulesetId") : std::string();
    for (const auto& p : vm_.allRuleProfiles()) {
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
            history.push_back(QVariantMap{{"at", static_cast<qlonglong>(longMember(*it, "at"))},
                                          {"by", QString::fromStdString(textMember(*it, "by"))},
                                          {"summary", QString::fromStdString(textMember(*it, "summary"))}});
        }
        row["changes"] = history;
        const OrderedJson customRulesJson =
            p.rules.contains("customRules") && p.rules["customRules"].is_object() ? p.rules["customRules"] : OrderedJson::object();
        row["hpMinHalfDie"] = flagMember(customRulesJson, "hpMinHalfDie", false);
        row["bonusFeatEveryLevel"] = flagMember(customRulesJson, "bonusFeatEveryLevel", false);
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

QVariantMap CharacterRules::saveRuleProfile(const QString& id, const QVariantMap& draft) {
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
    profile.id = targetId.empty() ? itemInstanceId(vm_.ids_) : targetId;
    profile.name = name.toStdString();
    profile.baseRulesetId = draft.value("baseRulesetId").toString().toStdString();
    if (profile.baseRulesetId.empty()) {
        profile.baseRulesetId = vm_.document_ ? textMember(vm_.document_->entity(), "rulesetId", "dnd5e-2014") : std::string("dnd5e-2014");
    }
    profile.sourceKind = "local";

    // the editor's members are set; whatever else the profile carries (the phone app's own point-buy table, a member a later build adds) is kept as it was
    OrderedJson previousRules = OrderedJson::object();
    if (!targetId.empty()) {
        for (const auto& existing : vm_.allRuleProfiles()) {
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
    vm_.refresh();
    return result;
}

QString CharacterRules::storeRuleProfile(RuleProfile& profile) {
    if (!vm_.store_) return QStringLiteral("Rule profiles cannot be saved on this computer.");
    const auto nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    // ADR-001: house-rule values stay live, so every edit leaves a record of what changed (there are no accounts on this device: "this device");
    // an existing profile keeps its first creation time
    std::optional<RuleProfile> previous;
    for (const auto& existing : vm_.allRuleProfiles())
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
        vm_.store_->saveRuleProfile(profile.id, profile.name, profile.baseRulesetId, record.dump());
    } catch (const std::exception& e) {
        return QStringLiteral("The rule profile could not be saved: %1").arg(e.what());
    }
    return QString();
}

bool CharacterRules::profileUsedByOthers(const std::string& profileId) const {
    if (!vm_.store_ || profileId.empty()) return false;
    const std::string self = vm_.document_ ? vm_.document_->id() : std::string();
    for (const auto& summary : vm_.store_->list()) {
        if (summary.id == self) continue;
        const auto text = vm_.store_->load(summary.id);
        if (!text) continue;
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok() && textMember(parsed.document->entity(), "customRuleProfileId") == profileId) return true;
    }
    return false;
}

void CharacterRules::deleteRuleProfile(const QString& id) {
    const std::string targetId = id.toStdString();
    if (isPresetProfileId(targetId)) {
        vm_.message_ = QStringLiteral("Built-in rule sets cannot be deleted.");
        vm_.refresh();
        return;
    }
    // this only guards the OPEN character, not every character kept on this computer (unlike mobile's full in-use scan) --
    // a closed character that still names a deleted profile simply falls back to default rules (resolveEffectiveRules),
    // the same safe degradation an incompatible or already-missing profile gets.
    if (vm_.document_ && textMember(vm_.document_->entity(), "customRuleProfileId") == targetId) {
        vm_.message_ = QStringLiteral("This character is using that rule profile. Change its rules first.");
        vm_.refresh();
        return;
    }
    try {
        if (vm_.store_ && vm_.store_->deleteRuleProfile(targetId)) vm_.message_ = QStringLiteral("Rule profile deleted.");
    } catch (const std::exception& e) {
        vm_.message_ = QStringLiteral("The rule profile could not be deleted: %1").arg(QString::fromUtf8(e.what()));
    }
    vm_.refresh();
}

void CharacterRules::selectRuleProfile(const QString& id) {
    if (!vm_.document_) return;
    const auto profiles = vm_.allRuleProfiles();
    if (id.isEmpty()) {
        if (textMember(vm_.document_->entity(), "customRuleProfileId").empty()) return;   // already using the default
        vm_.step("Rules cleared", "other", {}, [&](CharacterDocument& working) {
            clearCharacterRuleProfile(working);
            return grimoire::state::OperationResult{true, std::string()};
        });
        vm_.message_ = QStringLiteral("Using the device default rules.");
        vm_.refresh();
        return;
    }
    const std::string targetId = id.toStdString();
    const auto it = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == targetId; });
    if (it == profiles.end() || !isRuleProfileCompatible(*it, textMember(vm_.document_->entity(), "rulesetId"))) {
        vm_.message_ = QStringLiteral("That rule profile is not available for this character.");
        vm_.refresh();
        return;
    }
    vm_.step("Rules changed to " + it->name, "other", {},
             [&](CharacterDocument& working) { return grimoire::state::OperationResult{setCharacterRuleProfile(working, targetId, profiles), std::string()}; });
    vm_.message_ = QStringLiteral("Using “%1”.").arg(QString::fromStdString(it->name));
    vm_.refresh();
}

QVariantList CharacterRules::houseRuleCatalog() const {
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

QVariantList CharacterRules::rulesetChoices() const {
    QVariantList out;
    if (!vm_.document_) return out;
    const std::string current = vm_.document_->entity().contains("rulesetId") && vm_.document_->entity()["rulesetId"].is_string()
                                    ? vm_.document_->entity()["rulesetId"].get<std::string>()
                                    : std::string();
    for (const auto& r : grimoire::sameGameRulesets(knownRulesets(), current)) {
        out << QVariantMap{{"id", QString::fromStdString(r.id)}, {"label", QString::fromStdString(r.label)}, {"current", r.id == current}};
    }
    return out;
}

QVariantMap CharacterRules::previewRulesetChange(const QString& targetRulesetId) const {
    QVariantMap out;
    if (!vm_.document_) return out;
    try {
        const grimoire::RulesetChangePreview p = grimoire::simulateRulesetChange(*vm_.document_, targetRulesetId.toStdString(), knownRulesets(), vm_.content());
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

QString CharacterRules::changeRuleset(const QString& targetRulesetId) {
    if (!vm_.document_) return QStringLiteral("No character is open.");
    if (freeEditLocked_) return kHandEditLocked;
    const auto known = knownRulesets();
    std::string why;
    const auto run =
        vm_.step("Ruleset changed to " + RulesetService::instance().labelOf(targetRulesetId).toStdString(), "rules", {}, [&](CharacterDocument& working) {
            const bool done = grimoire::applyRulesetChange(working, targetRulesetId.toStdString(), known, vm_.content(), &why);
            return grimoire::state::OperationResult{done, why};
        });
    vm_.message_ =
        run.committed ? QStringLiteral("Ruleset changed to %1.").arg(RulesetService::instance().labelOf(targetRulesetId)) : QString::fromStdString(run.note);
    vm_.refresh();
    return run.committed ? QString() : QString::fromStdString(run.note);
}

// what the open character's rules say on the sheet: the profile it plays by, and what the table's rules `tableRules` tell
void CharacterRules::refresh(const OrderedJson& entity, const EffectiveRules& tableRules, bool largeDice) {
    const std::vector<RuleProfile> profiles = vm_.allRuleProfiles();
    activeRuleProfileName_.clear();
    const std::string activeProfileId = textMember(entity, "customRuleProfileId");
    if (!activeProfileId.empty()) {
        for (const auto& p : profiles) {
            if (p.id == activeProfileId) {
                activeRuleProfileName_ = QString::fromStdString(p.name);
                break;
            }
        }
    }
    ruleProfileWarning_ = QString::fromStdString(ruleProfileStatus(entity, profiles).message);
    featsEnabled_ = tableRules.featsEnabled;
    freeEditLocked_ = !freeEditAllowed(tableRules);
    tableReminders_.clear();
    for (const auto& line : tableRules.reminders) tableReminders_ << QString::fromStdString(line);
    flankingNote_ = QString::fromStdString(grimoire::flankingNote(tableRules.flankingMode));
    largeDiceNote_ = largeDice ? QStringLiteral("Large creature: weapon damage dice are doubled (table rule)") : QString();
    shortRestLength_ = QString::fromStdString(restLengthText(tableRules.shortRestMinutes));
    longRestLength_ = QString::fromStdString(restLengthText(tableRules.longRestHours * 60));
}
