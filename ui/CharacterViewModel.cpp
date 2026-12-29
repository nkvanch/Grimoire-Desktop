// CharacterViewModel, the open character: opening, saving and exporting it, the undoable step, and the refresh that fills what the sheet shows.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/ruleset/dnd5e/rules/OlderCharacter.h"
#include "ui/AppContext.h"

using namespace grimoire;

CharacterViewModel::CharacterViewModel(QObject* parent)
    : QObject(parent), installed_(ContentService::instance().catalog()), resolution_(ContentService::instance().sharedResolution()) {
    creation_ = new CharacterCreation(*this);
    kept_ = new KeptCharacters(*this);
    rules_ = new CharacterRules(*this);
    bag_ = new CharacterBag(*this);
    spells_ = new CharacterSpells(*this);
    progression_ = new CharacterProgression(*this);
    play_ = new CharacterPlay(*this);
    edits_ = new CharacterEdits(*this);
    versions_ = new CharacterVersions(*this);
    connect(&ContentService::instance(), &ContentService::contentChanged, this, [this] { refresh(); });
    // a change made to this character from outside its sheet (a DM's ruling from the tracker) is taken, so the next save does not put the old document back
    connect(&ContentService::instance(), &ContentService::characterChangedElsewhere, this, [this](const QString& id) {
        if (announcingOwnSave_) return;   // this view model's own save, told to the others in persist()
        // while a draft is open the character it set aside is the one that may have changed (a draft is a new character, kept nowhere): it takes the
        // change too, so closing the draft does not bring back the old copy for the next save to put over the change (found 2026-11-16)
        auto& held = drafting_ ? savedDocument_ : document_;
        if (!store_ || !held || held->id() != id.toStdString()) return;
        const auto text = store_->load(id.toStdString());
        if (!text) return;
        auto parsed = CharacterDocument::parse(*text);
        if (!parsed.ok()) return;
        held = std::move(parsed.document);
        if (drafting_) return;   // the draft on screen is unchanged
        clearHistory();
        message_ = QStringLiteral("Changed at the table: reloaded.");
        refresh();
    });
    installStateValidation(state_);   // the kernel's invariants and D&D 5e's constraints (ADR-009)
    installLockServices(state_);   // pinned operation revisions are checked, and content a step brings in is named (MIG-018)
    // every step the state service takes is written to the character's timeline (G01)
    state_.setRecorder([this](const grimoire::state::StateService::Entry& entry) {
        if (!store_ || !document_) return;
        try {
            store_->recordTimelineEntry(document_->id(), entry.name, entry.atMs, entry.category, grimoire::state::describeChange(entry.summary));
        } catch (const std::exception&) {
            // the history is a record, not a save point — losing one entry to a write error is not worth refusing the edit
        }
    });
    try {
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir);
        // GRIMOIRE_CHARACTER_DB points the characters somewhere else (":memory:" for a throwaway store), for tests and screenshots;
        // GRIMOIRE_DEBUG_CHARACTERS adds character files (separated by ;) to it first
        const QString override = qEnvironmentVariable("GRIMOIRE_CHARACTER_DB");
        store_ = std::make_unique<CharacterStore>((override.isEmpty() ? dir + "/characters.db" : override).toStdString());
        store_->removeOrphanedHistory();   // history left by characters removed before a removal took it along: nothing can reach it
        for (const QString& path : debugEnv("GRIMOIRE_DEBUG_CHARACTERS").split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
            QFile in(path);
            if (!in.open(QIODevice::ReadOnly)) continue;
            const std::string text = in.readAll().toStdString();
            auto parsed = CharacterDocument::parse(text);
            if (parsed.ok()) store_->save(parsed.document->id(), parsed.document->name(), parsed.document->level(), parsed.document->serialize());
        }
        moveKeptToCurrentOperations();
    } catch (const std::exception& e) {
        message_ = QStringLiteral("Characters cannot be saved on this computer: %1").arg(e.what());
    }
}

CharacterViewModel::~CharacterViewModel() = default;

void CharacterViewModel::openLast() {
    if (!store_) return;
    const auto list = store_->list();
    if (list.empty()) return;
    if (auto text = store_->load(list.front().id)) {
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok()) show(std::move(*parsed.document));
    }
}

bool CharacterViewModel::show(CharacterDocument next, bool fromFile) {
    auto previous = std::move(document_);
    try {
        if (fromFile) {
            completeCharacterShape(next.entity());   // a file can come from anywhere: the members every character has
            moveToCurrentOperations(next.entity(), operationRegistry());   // a character from a file plays by the corrected rules too (decision 1)
        }
        const ItemCatalog& catalog = ContentService::instance().catalog();
        repairSpellSlots(next.entity(), catalog);
        if (correctOlderCharacter(next.entity(), catalog)) reconcileEntity(next, &catalog);
        document_ = std::move(next);
        refresh();
        return true;
    } catch (const std::exception& e) {
        document_ = std::move(previous);
        refresh();   // what was open is shown again, in full
        message_ = QStringLiteral("This version cannot show that character (%1).").arg(QString::fromUtf8(e.what()));
        emit changed();
        return false;
    }
}

void CharacterViewModel::openFile(const QUrl& file) {
    dropDraft();
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        message_ = QStringLiteral("Could not open %1").arg(path);
        emit changed();
        return;
    }
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    if (!parsed.ok()) {
        message_ = QString::fromStdString(parsed.error);
        emit changed();
        return;
    }
    if (!show(std::move(*parsed.document), true)) return;   // shown before it is kept: a file that cannot be shown must not be the one every start loads
    clearHistory();
    message_ = QStringLiteral("Opened %1").arg(name_.isEmpty() ? path : QString::fromStdString(document_->name()));
    persist();
    emit changed();
}

void CharacterViewModel::exportFile(const QUrl& file) {
    if (!document_) return;
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QSaveFile out(path);   // whole or not at all, and "Saved" only once it is in place
    if (!out.open(QIODevice::WriteOnly) || out.write(QByteArray::fromStdString(document_->serialize())) < 0 || !out.commit()) {
        message_ = QStringLiteral("Could not write %1").arg(path);
        emit changed();
        return;
    }
    message_ = QStringLiteral("Saved %1. Import it in the Grimoire phone app from Characters.").arg(path);
    emit changed();
}

QVariantList CharacterViewModel::sheetThemes() const {
    QVariantList out;
    for (const auto& t : grimoire::sheetpdf::themes()) out.push_back(QVariantMap{{"id", t.id}, {"label", t.label}, {"hint", t.hint}});
    return out;
}

QString CharacterViewModel::sheetTheme() const {
    QSettings settings;
    return grimoire::sheetpdf::normalizedTheme(settings.value(QStringLiteral("sheetTheme")).toString());
}

void CharacterViewModel::exportAs(const QString& format, const QUrl& file, const QString& theme) {
    if (!document_) return;
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    try {
        if (format == QStringLiteral("pdf")) {
            const QString look = grimoire::sheetpdf::normalizedTheme(theme);
            QString problem;
            const int pages = grimoire::sheetpdf::writeSheetPdf(path, grimoire::characterSheetModel(*document_, content()), look, &problem);
            if (pages == 0) {
                message_ = problem.isEmpty() ? QStringLiteral("Could not write %1").arg(path) : problem;
            } else {
                QSettings settings;
                settings.setValue(QStringLiteral("sheetTheme"), look);
                message_ = QStringLiteral("Saved %1 (%2 pages).").arg(path).arg(pages);
            }
            emit changed();
            return;
        }
        const std::string text =
            format == QStringLiteral("markdown") ? grimoire::characterMarkdown(*document_, content()) : grimoire::characterText(*document_, content());
        QSaveFile out(path);   // put in place only when whole: a failure leaves an existing file as it was
        if (!out.open(QIODevice::WriteOnly) || out.write(QByteArray::fromStdString(text)) < 0 || !out.commit()) {
            message_ = QStringLiteral("Could not write %1").arg(path);
        } else {
            message_ = QStringLiteral("Saved %1.").arg(path);
        }
    } catch (const std::exception& e) {   // a character file that holds something of the wrong kind
        message_ = QStringLiteral("Could not export: %1").arg(QString::fromUtf8(e.what()));
    }
    emit changed();
}

void CharacterViewModel::persist() {
    persistFailed_ = false;
    if (!store_ || !document_ || drafting_) return;
    try {
        store_->save(document_->id(), document_->name(), document_->level(), document_->serialize());
        emit kept_->storedChanged();
        // the same character may be open in another view model (the sheet, and the one that joined a room with it): each keeps its own copy in memory, and
        // without this the other's next save would put its older copy back over what was just written
        announcingOwnSave_ = true;
        emit ContentService::instance().characterChangedElsewhere(QString::fromStdString(document_ -> id()));
        announcingOwnSave_ = false;
    } catch (const std::exception& e) {
        persistFailed_ = true;
        message_ = QStringLiteral("Could not save: %1").arg(e.what());
        pendingRefusal_ = message_;   // callers write their own "done" message after a step: the next refresh() puts this over it
    }
}

// One change to the open document, as a step of the state service (ADR-002): `op` changes a working copy and says whether it did; the document
// is replaced only if it did and the result is valid, and is saved when it was. The message and the refresh stay with the caller.
grimoire::state::CommitResult CharacterViewModel::step(const std::string& label, const char* category, const std::vector<std::string>& operations,
                                                       const grimoire::state::StateService::Operation& op, bool record) {
    overrulable_.clear();   // a new action ends the offer to go ahead with the last one
    overruleLast_ = nullptr;
    capRaise_.reset();
    // a draft is kept nowhere and has no undo, and some changes (typing a note, a coin) were never steps: both run as atomic changes only
    grimoire::state::StateService scratch;
    installStateValidation(scratch);
    installLockServices(scratch);
    grimoire::state::StateService& service = (record && !drafting_) ? state_ : scratch;
    const grimoire::state::CommitResult result = service.run(*document_, label, category, op, operations);
    if (result.refused && result.problems.empty() && !result.note.empty() && !operations.empty()) {
        // an automatic step the character's pinned versions cannot run says why, whatever the caller then says about it
        const OperationCheck check = checkOperationsFor(document_->entity(), operationRegistry(), operations, installed_, revisions());
        if (!check.allowed) pendingRefusal_ = QString::fromStdString(check.message);
    }
    if (result.committed) persist();
    // undo puts back the whole document as it was before the last recorded step: a change kept without being recorded (a level, an item, a note)
    // would be taken back with it, so the history ends at such a change
    if (result.committed && !record && !drafting_) clearHistory();
    // a step refused because its result would have been invalid says why, whatever the caller then says about it
    if (!result.problems.empty()) pendingRefusal_ = QString::fromStdString(result.problems.front());
    return result;
}

void CharacterViewModel::clearHistory() { state_.clear(); }

void CharacterViewModel::undo() {
    if (!document_ || !canUndo() || !state_.undo(*document_)) return;
    message_ = QStringLiteral("Undone.");
    persist();
    refresh();
}

void CharacterViewModel::redo() {
    if (!document_ || !canRedo() || !state_.redo(*document_)) return;
    message_ = QStringLiteral("Redone.");
    persist();
    refresh();
}

QVariantList CharacterViewModel::timeline() const {
    QVariantList out;
    if (!document_ || !store_) return out;
    for (const auto& row : store_->timelineFor(document_->id())) {
        QVariantMap m;
        m["label"] = QString::fromStdString(row.label);
        m["category"] = QString::fromStdString(row.category);
        m["summary"] = QString::fromStdString(row.summary);
        m["timestamp"] = QDateTime::fromMSecsSinceEpoch(row.timestamp).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        out.push_back(m);
    }
    return out;
}

QString CharacterViewModel::subtitleOf(const OrderedJson& entity) const {
    QStringList parts;
    if (entity.contains("identity") && entity["identity"].is_object()) {
        const auto& identity = entity["identity"];
        const QString species = speciesNameOf(content(), textMember(identity, "raceId"));
        if (!species.isEmpty()) parts << species;
        if (identity.contains("classes") && identity["classes"].is_array()) {
            QStringList classes;
            for (const auto& c : identity["classes"]) {
                const QString label = classNameOf(content(), textMember(c, "classId"));
                classes << QStringLiteral("%1 %2").arg(label, QString::number(intMember(c, "level")));
            }
            if (!classes.isEmpty()) parts << classes.join(" / ");
        }
        const std::string background = textMember(identity, "backgroundId");
        if (!background.empty()) {
            const std::string known = content().nameOf("background", background);
            parts << (known.empty() ? prettify(background) : QString::fromStdString(known));
        }
    }
    return parts.join(QStringLiteral(" \u00b7 "));
}

// the numbers at the top of the sheet: armour class and its parts, abilities and saves, passives, the ki number
void CharacterViewModel::refreshDerivedNumbers(const NativeDerived& native, const OrderedJson& d) {
    armorClass_ = intMember(d, "ac", 10);
    proficiency_ = intMember(d, "proficiencyBonus", 2);
    initiative_ = signed_(intMember(d, "initiative"));
    speed_ = intMember(d, "speed");

    static const char* const kAbbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    static const char* const kKey[] = {"str", "dex", "con", "int", "wis", "cha"};
    abilities_.clear();
    for (int i = 0; i < 6; ++i) {
        const int score = intMember(native.abilityScores, kKey[i], 10);
        QVariantMap row;
        row["abbr"] = kAbbr[i];
        row["score"] = score;
        row["mod"] = signed_(abilityModifier(score));
        row["save"] = signed_(intMember(memberOrNull(d, "savingThrows"), kKey[i]));
        abilities_.push_back(row);
    }

    acBreakdown_.clear();
    for (const auto& part : native.armorClassBreakdown) {
        QVariantMap row;
        row["label"] = QString::fromStdString(part.label);
        row["value"] = signed_(part.value);
        acBreakdown_.push_back(row);
    }

    exploration_ = explorationOf(document_->entity(), d);
    passives_.clear();
    passives_["perception"] = intMember(d, "passivePerception", 10);
    passives_["investigation"] = intMember(d, "passiveInvestigation", 10);
    passives_["insight"] = intMember(d, "passiveInsight", 10);
    kiSaveDC_ = optionalNumberIn(d, "kiSaveDC");
}

// the attacks the derived values list, each with its damage written out
void CharacterViewModel::refreshAttacks(const OrderedJson& d, bool largeDice) {
    attacks_.clear();
    if (d.contains("attackBonuses") && d["attackBonuses"].is_array()) {
        for (const auto& a : d["attackBonuses"]) {
            const int damageBonus = intMember(a, "damageBonus");
            const std::string dice = attackDiceFor(a, largeDice);
            QString damage = QString::fromStdString(dice);
            if (damageBonus != 0) damage += QStringLiteral(" %1 %2").arg(damageBonus > 0 ? "+" : "-").arg(std::abs(damageBonus));
            const QString type = prettify(textMember(a, "damageType"));
            if (!type.isEmpty()) damage += QStringLiteral(" ") + type.toLower();
            QVariantMap row;
            row["name"] = QString::fromStdString(textMember(a, "name"));
            row["bonus"] = signed_(intMember(a, "bonus"));
            row["damage"] = damage;
            row["kind"] = QString::fromStdString(textMember(a, "type"));
            row["note"] = QString::fromStdString(damageDieRuleNote(textMember(a, "damageDieRule")));   // Great Weapon Fighting: said, not rolled
            attacks_.push_back(row);
        }
    }
}

// skills and notes
void CharacterViewModel::refreshSkillsAndNotes(const NativeDerived& native, const OrderedJson& entity) {
    skills_.clear();
    for (const auto& [id, check] : native.skillChecks.items()) {
        QVariantMap row;
        QString label = QString::fromStdString(id);
        label.replace('_', ' ');
        QStringList words = label.split(' ');
        for (QString& w : words) {
            if (!w.isEmpty() && w != QStringLiteral("of")) w[0] = w[0].toUpper();
        }
        row["id"] = QString::fromStdString(id);
        row["name"] = words.join(' ');
        row["ability"] = QString::fromStdString(textMember(check, "ability")).toUpper();
        row["bonus"] = signed_(intMember(check, "bonus"));
        row["state"] = QString::fromStdString(textMember(check, "state", "straight"));
        const OrderedJson& flags = native.skillFlags.contains(id) ? native.skillFlags[id] : OrderedJson::object();
        row["trained"] = flagMember(flags, "trained", false);
        row["expertise"] = flagMember(flags, "expertise", false);
        skills_.push_back(row);
    }
    const Notes n = readNotes(entity);
    notes_.clear();
    notes_["backstory"] = QString::fromStdString(n.backstory);
    notes_["sessionNotes"] = QString::fromStdString(n.sessionNotes);
    notes_["personalNotes"] = QString::fromStdString(n.personalNotes);
}

void CharacterViewModel::refresh() {
    if (!pendingRefusal_.isEmpty()) {
        message_ = pendingRefusal_;
        pendingRefusal_.clear();
    }
    if (!document_) {
        portraitUri_.clear();
        emit changed();
        return;
    }
    // the catalog this character is resolved with: its pinned revisions over what is installed (MIG-018 step 3)
    resolution_ = ContentService::instance().resolveFor(document_->entity(), revisions());
    const NativeDerived native = recomputeDerived(*document_, &content());
    const OrderedJson& entity = document_->entity();

    name_ = QString::fromStdString(document_->name());
    subtitle_ = subtitleOf(entity);
    portraitUri_ = entity.contains("identity") ? pictureIn(entity["identity"], "portraitUri") : QString();

    const OrderedJson& hp = entity["resources"]["hp"];
    hp_ = intMember(hp, "current");
    maxHp_ = intMember(hp, "maximum");
    tempHp_ = intMember(hp, "temp");
    const bool ofForm = formHasHitPoints(entity);
    shownHp_ = ofForm ? intMember(entity["wildShapeState"], "beastHp") : hp_;
    shownMaxHp_ = ofForm ? intMember(entity["wildShapeState"], "beastHpMax") : maxHp_;
    dying_.clear();
    if (hp_ == 0 && maxHp_ > 0 && entity["resources"].contains("deathSaves")) {
        const auto& saves = entity["resources"]["deathSaves"];
        if (intMember(saves, "failures") >= 3) dying_ = QStringLiteral("Dead (three failed death saves)");
        else if (flagMember(saves, "stable", false)) dying_ = QStringLiteral("Stable at 0 hit points");
        else dying_ = QStringLiteral("Dying. Death saves: %1 succeeded, %2 failed").arg(intMember(saves, "successes")).arg(intMember(saves, "failures"));
    }

    const auto& d = native.derived;
    refreshDerivedNumbers(native, d);
    spells_->refresh(entity, d);

    // the table's rules for this character, read once for everything below that depends on them
    const EffectiveRules tableRules = effectiveRules();
    // a Large creature at a table with the double-dice rule: its weapons' dice are shown doubled (not the unarmed strike's)
    const bool largeDice = tableRules.largeCreatureWeaponDice && isLargeCreature(entity, &content());
    refreshAttacks(d, largeDice);

    const QStringList cardNotes = play_->refresh(entity, tableRules);

    rules_->refresh(entity, tableRules, largeDice);
    edits_->refresh(tableRules);
    progression_->refresh(entity, tableRules);

    refreshSkillsAndNotes(native, entity);

    bag_->refresh(entity);

    versions_->refresh(entity);
    caveats_.clear();
    for (const auto& reason : native.unsupported) caveats_ << QString::fromStdString(reason);
    caveats_ << cardNotes;
    emit changed();
}

QString CharacterViewModel::rulesetId() const {
    if (!document_) return {};
    return QString::fromStdString(textMember(document_->entity(), "rulesetId"));
}

void CharacterViewModel::offerOverrule(const std::vector<mechanics::Restriction>& blocked, std::function<void()> goAhead) {
    QStringList reasons;
    for (const auto& b : blocked) reasons << QString::fromStdString(b.reason);
    overrulable_ = QVariantMap{{"reasons", reasons}};
    overruleLast_ = std::move(goAhead);
}

void CharacterViewModel::overruleLast() {
    if (!overruleLast_) return;
    const std::function<void()> go = overruleLast_;   // the action clears it as it starts
    go();
}

QString CharacterViewModel::renameCharacter(const QString& name) {
    if (!document_ || drafting_) return QStringLiteral("No character is open.");
    const SheetResult r = stepResult<SheetResult>(
        "Renamed", "other", {}, true, [&](CharacterDocument& working) { return grimoire::renameCharacter(working, name.toStdString(), &content()); });
    refresh();
    return r.changed ? QString() : QString::fromStdString(r.note);
}

QVariantList CharacterViewModel::explainStat(const QString& stat) const {
    QVariantList out;
    if (!document_) return out;
    const auto parts = grimoire::explainStat(*document_, stat.toStdString(), &content());
    if (!parts) return out;
    for (const auto& part : *parts) {
        QVariantMap row;
        row["label"] = QString::fromStdString(part.label);
        row["value"] = part.value;
        out.push_back(row);
    }
    return out;
}

void CharacterViewModel::setNote(const QString& field, const QString& text) {
    if (!document_) return;
    const int64_t now = QDateTime::currentMSecsSinceEpoch();
    stepResult<SheetResult>("Note edited", "other", {}, false,
                            [&](CharacterDocument& working) { return grimoire::setNote(working, field.toStdString(), text.toStdString(), now, &content()); });
    refresh();
}

const OperationRegistry& CharacterViewModel::operationRegistry() {
    static const OperationRegistry registry = dnd5eOperations();
    return registry;
}

grimoire::RevisionStore& CharacterViewModel::revisions() {
    if (store_) return *store_;
    return fallbackRevisions_;   // the characters cannot be saved here either; the revisions live as long as this session
}

DependencyLock CharacterViewModel::lockForKeeping(const OrderedJson& entity) {
    // what is installed, with the text of every definition kept so the lock can be resolved later; a lock that cannot be kept is not attached
    return currentLockFor(entity, installed_, RulesetService::instance().catalog(), operationRegistry(), QDateTime::currentSecsSinceEpoch(), &revisions());
}

void CharacterViewModel::installLockServices(grimoire::state::StateService& service) {
    // the pinned operation revisions are checked where steps are run: an automatic step the character's versions cannot run is refused
    // and so is the pinned content each reads: a definition whose pinned revision cannot be had exactly stops the steps that read it, and no others
    service.setGate([this](const CharacterDocument& document, const std::vector<std::string>& operations) -> std::string {
        const OperationCheck check = checkOperationsFor(document.entity(), operationRegistry(), operations, installed_, revisions());
        return check.allowed ? std::string() : check.message;
    });
    // content a pinned character takes on is named in its lock as part of the same step; what the lock already names is not touched
    service.addFinalizer([this](CharacterDocument& working) { extendLockDefinitions(working, content(), revisions()); });
    // the packs the content comes from are remembered with a change that changed something, and only ever added to (core/ruleset/dnd5e/rules/CharacterDiagnostics)
    service.addFinalizer([this](CharacterDocument& working) { recordRequiredPacks(working.entity(), content()); });
}

QString CharacterViewModel::highlightedRules(const QString& text) {
    const auto& rules = textRules();
    struct Hit {
        qsizetype start, length;
        size_t rule;
    };
    std::vector<Hit> hits;
    for (size_t i = 0; i < rules.size(); ++i) {
        auto it = rules[i].re.globalMatch(text);
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.capturedLength() > 0) hits.push_back({m.capturedStart(), m.capturedLength(), i});
        }
    }
    // the earliest first, the longer first when two begin together; one that overlaps one already taken is dropped
    std::sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.start != b.start ? a.start < b.start : a.length > b.length; });
    QString out;
    qsizetype at = 0;
    const auto plain = [&](qsizetype from, qsizetype to) {
        out += text.mid(from, to - from).toHtmlEscaped().replace(QStringLiteral("\n"), QStringLiteral("<br>"));
    };
    for (const Hit& h : hits) {
        if (h.start < at) continue;
        plain(at, h.start);
        const QString body = text.mid(h.start, h.length).toHtmlEscaped();
        out += QStringLiteral("<font color=\"%1\">%2</font>")
                   .arg(QString::fromLatin1(rules[h.rule].color), rules[h.rule].bold ? QStringLiteral("<b>") + body + QStringLiteral("</b>") : body);
        at = h.start + h.length;
    }
    plain(at, text.size());
    return out;
}

QVariantList CharacterViewModel::characterInfo() const {
    QVariantList out;
    if (!document_) return out;
    // the game and the house rules first, then what the character chose
    QVariantList game;
    game << QVariantMap{{"label", QStringLiteral("Rules")}, {"value", RulesetService::instance().labelOf(rulesetId())}, {"kind", QString()}, {"id", QString()}};
    for (const QVariant& p : rules_->ruleProfiles()) {
        const QVariantMap profile = p.toMap();
        if (profile.value("active").toBool()) {
            game << QVariantMap{{"label", QStringLiteral("House rules")}, {"value", profile.value("name")}, {"kind", QString()}, {"id", QString()}};
            break;
        }
    }
    out << QVariantMap{{"title", QStringLiteral("Game")}, {"rows", game}};
    const OrderedJson info = grimoire::characterInfo(*document_, content());
    for (const auto& section : info["sections"]) out << toVariant(section);
    return out;
}
