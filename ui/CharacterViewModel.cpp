// CharacterViewModel, the open character: opening, saving and exporting it, the undoable step, and the refresh that fills what the sheet shows.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "ui/AppContext.h"

using namespace grimoire;

CharacterViewModel::CharacterViewModel(QObject* parent)
    : QObject(parent), installed_(ContentService::instance().catalog()), resolution_(ContentService::instance().sharedResolution()) {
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
    {
        QSettings settings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
        const QString mode = settings.value(QStringLiteral("hpMode"), QStringLiteral("fixed")).toString();
        if (mode == QStringLiteral("fixed") || mode == QStringLiteral("max") || mode == QStringLiteral("rolled")) hpMode_ = mode;
    }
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
        loadMostRecent();
    } catch (const std::exception& e) {
        message_ = QStringLiteral("Characters cannot be saved on this computer: %1").arg(e.what());
    }
}

CharacterViewModel::~CharacterViewModel() = default;

void CharacterViewModel::loadMostRecent() {
    if (!store_) return;
    const auto list = store_->list();
    if (list.empty()) return;
    if (auto text = store_->load(list.front().id)) {
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok()) {
            document_ = std::move(parsed.document);
            refresh();
        }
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
    moveToCurrentOperations(parsed.document->entity(), operationRegistry());   // a character from a file plays by the corrected rules too (decision 1)
    document_ = std::move(parsed.document);
    clearHistory();
    message_ = QStringLiteral("Opened %1").arg(name_.isEmpty() ? path : QString::fromStdString(document_->name()));
    persist();
    refresh();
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
    QSettings settings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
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
                QSettings settings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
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
        emit storedChanged();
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
    // a step refused because its result would have been invalid says why, whatever the caller then says about it
    if (!result.problems.empty()) pendingRefusal_ = QString::fromStdString(result.problems.front());
    return result;
}

void CharacterViewModel::clearHistory() { state_.clear(); }

void CharacterViewModel::undo() {
    if (!document_ || !state_.undo(*document_)) return;
    message_ = QStringLiteral("Undone.");
    persist();
    refresh();
}

void CharacterViewModel::redo() {
    if (!document_ || !state_.redo(*document_)) return;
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
                classes << QStringLiteral("%1 %2").arg(label, QString::number(c.value("level", 0)));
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
    hitPointExcess_ = hitPointPlaceholderExcess(*document_, content(), toLevelRules(effectiveRules()));
    const OrderedJson& entity = document_->entity();

    name_ = QString::fromStdString(document_->name());
    subtitle_ = subtitleOf(entity);
    portraitUri_ = entity.contains("identity") ? pictureIn(entity["identity"], "portraitUri") : QString();

    activeRuleProfileName_.clear();
    const std::string activeProfileId = textMember(entity, "customRuleProfileId");
    if (!activeProfileId.empty()) {
        for (const auto& p : allRuleProfiles()) {
            if (p.id == activeProfileId) {
                activeRuleProfileName_ = QString::fromStdString(p.name);
                break;
            }
        }
    }
    ruleProfileWarning_ = QString::fromStdString(ruleProfileStatus(entity, allRuleProfiles()).message);
    {
        // what the character was resolved with against what is installed: told, never applied (ADR-005)
        const auto report = lockReport(entity, installed_, RulesetService::instance().catalog(), operationRegistry());
        versionsPinned_ = pinnedLockOf(entity).has_value();
        versionNotice_.clear();
        QStringList& notices = versionDifferences_;
        notices.clear();
        for (const auto& m : report) {   // what differs from what is installed, unless the resolution says it better below
            const bool said = std::any_of(resolution_.issues.begin(), resolution_.issues.end(), [&](const auto& i) { return i.key == m.key; });
            if (!said) notices << QString::fromStdString(m.message);
        }
        for (const auto& i : resolution_.issues) notices << QString::fromStdString(i.message);   // what could not be resolved exactly
        unavailableContent_.clear();
        QStringList unavailable;
        for (const auto& i : resolution_.issues) {
            if (i.kind == grimoire::ResolutionIssueKind::NotPinned) continue;   // not unavailable: never pinned
            QVariantMap row;
            row["key"] = QString::fromStdString(i.key);
            row["revision"] = QString::fromStdString(i.revision);
            row["reason"] = i.kind == grimoire::ResolutionIssueKind::RevisionMissing ? QStringLiteral("the pinned revision is not kept")
                                                                                     : QStringLiteral("the pinned revision is damaged");
            row["installedShown"] = i.substituted;
            unavailableContent_.push_back(row);
            unavailable << QStringLiteral("%1 (expected %2)").arg(QString::fromStdString(i.key), QString::fromStdString(i.revision.substr(0, 19)));
        }
        unavailableContentText_ =
            unavailable.isEmpty()
                ? QString()
                : QStringLiteral("Unavailable pinned content: %1. Automatic steps that need it are off; the installed version, where shown, is for looking at "
                                 "and is not the pinned one. The sheet can still be viewed and played by hand.")
                      .arg(unavailable.join(QStringLiteral(", ")));
        if (!notices.isEmpty()) {
            versionNotice_ = notices.front();
            if (notices.size() > 1) versionNotice_ += QStringLiteral(" (and %1 more)").arg(notices.size() - 1);
        }
    }

    const OrderedJson& hp = entity["resources"]["hp"];
    hp_ = hp.value("current", 0);
    maxHp_ = hp.value("maximum", 0);
    tempHp_ = hp.value("temp", 0);
    dying_.clear();
    if (hp_ == 0 && maxHp_ > 0 && entity["resources"].contains("deathSaves")) {
        const auto& saves = entity["resources"]["deathSaves"];
        if (saves.value("failures", 0) >= 3) dying_ = QStringLiteral("Dead (three failed death saves)");
        else if (saves.value("stable", false)) dying_ = QStringLiteral("Stable at 0 hit points");
        else dying_ = QStringLiteral("Dying. Death saves: %1 succeeded, %2 failed").arg(saves.value("successes", 0)).arg(saves.value("failures", 0));
    }

    const auto& d = native.derived;
    armorClass_ = d.value("ac", 10);
    proficiency_ = d.value("proficiencyBonus", 2);
    initiative_ = signed_(d.value("initiative", 0));
    speed_ = d.value("speed", 0);

    static const char* const kAbbr[] = {"STR", "DEX", "CON", "INT", "WIS", "CHA"};
    static const char* const kKey[] = {"str", "dex", "con", "int", "wis", "cha"};
    abilities_.clear();
    for (int i = 0; i < 6; ++i) {
        const int score = native.abilityScores.value(kKey[i], 10);
        QVariantMap row;
        row["abbr"] = kAbbr[i];
        row["score"] = score;
        row["mod"] = signed_(abilityModifier(score));
        row["save"] = signed_(d["savingThrows"].value(kKey[i], 0));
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
    passives_["perception"] = d.value("passivePerception", 10);
    passives_["investigation"] = d.value("passiveInvestigation", 10);
    passives_["insight"] = d.value("passiveInsight", 10);
    auto optionalNumber = [&](const char* key) -> QVariant {
        const auto it = d.find(key);
        return (it != d.end() && it->is_number()) ? QVariant(static_cast<int>(it->get<double>())) : QVariant();
    };
    spellSaveDC_ = optionalNumber("spellSaveDC");
    spellAttackBonus_ = optionalNumber("spellAttackBonus");
    kiSaveDC_ = optionalNumber("kiSaveDC");

    // the table's rules for this character, read once for everything below that depends on them
    const EffectiveRules tableRules = effectiveRules();
    // a Large creature at a table with the double-dice rule: its weapons' dice are shown doubled (not the unarmed strike's)
    const bool largeDice = tableRules.largeCreatureWeaponDice && isLargeCreature(entity, &content());
    attacks_.clear();
    if (d.contains("attackBonuses") && d["attackBonuses"].is_array()) {
        for (const auto& a : d["attackBonuses"]) {
            const int damageBonus = a.value("damageBonus", 0);
            const std::string dice = attackDiceFor(a, largeDice);
            QString damage = QString::fromStdString(dice);
            if (damageBonus != 0) damage += QStringLiteral(" %1 %2").arg(damageBonus > 0 ? "+" : "-").arg(std::abs(damageBonus));
            const QString type = prettify(textMember(a, "damageType"));
            if (!type.isEmpty()) damage += QStringLiteral(" ") + type.toLower();
            QVariantMap row;
            row["name"] = QString::fromStdString(textMember(a, "name"));
            row["bonus"] = signed_(a.value("bonus", 0));
            row["damage"] = damage;
            row["kind"] = QString::fromStdString(textMember(a, "type"));
            row["note"] = QString::fromStdString(damageDieRuleNote(textMember(a, "damageDieRule")));   // Great Weapon Fighting: said, not rolled
            attacks_.push_back(row);
        }
    }

    // action cards and spell cards
    actionCards_.clear();
    spellCards_.clear();
    concentrating_.clear();
    QStringList cardNotes;
    {
        const CardSet set = generateActionCards(*document_, &content(), tableRules.largeCreatureWeaponDice);
        const bool preparesSpells = isPreparedCaster(entity, &content());
        for (const auto& note : set.notes) cardNotes << QString::fromStdString(note);
        const OrderedJson& sc = entity["spellcasting"];
        if (sc.is_object() && sc.contains("concentrating") && sc["concentrating"].is_string()) {
            const std::string id = sc["concentrating"].get<std::string>();
            const OrderedJson* spell = content().findSpell(id, textMember(entity, "rulesetId"));
            concentrating_ = spell ? QString::fromStdString(spell->value("name", id)) : QString::fromStdString(id);
        }
        for (const auto& card : set.cards) {
            QVariantMap row;
            const std::string featureId = textMember(card, "featureId");
            row["featureId"] = QString::fromStdString(featureId);
            row["sourceId"] = QString::fromStdString(textMember(card, "sourceId"));
            row["sourceKind"] = QString::fromStdString(textMember(card, "sourceKind"));
            row["name"] = QString::fromStdString(card.value("name", featureId));
            row["favorite"] = isFavoriteCard(entity, card);
            // which favorites group it goes in: a weapon's attack (its own or an off-hand one), another attack, or another ability
            const bool weaponCard = truthyMember(card, "isWeaponAttack") || featureId.find("_offhand_attack") != std::string::npos;
            row["favoriteGroup"] = QString::fromLatin1(weaponCard ? "weapons" : textMember(card, "cardType") == "damage" ? "attacks" : "abilities");
            row["layer1"] = QString::fromStdString(textMember(card, "layer1"));
            row["layer2"] = QString::fromStdString(textMember(card, "layer2"));
            row["layer3"] = QString::fromStdString(textMember(card, "layer3"));   // a note the card carries (a weapon rule, when an off-hand attack applies)
            row["description"] = QString::fromStdString(textMember(card, "description"));
            row["available"] = card.value("available", false);
            row["reason"] = card.contains("unavailableReason") && card["unavailableReason"].is_string()
                                ? QString::fromStdString(card["unavailableReason"].get<std::string>())
                                : QString();
            QVariantList blocks;   // what keeps it from being used that the person may go ahead past, with the id to overrule it by
            if (card.contains("blockedBy") && card["blockedBy"].is_array()) {
                for (const auto& b : card["blockedBy"]) {
                    blocks.push_back(
                        QVariantMap{{"id", QString::fromStdString(textMember(b, "id"))}, {"reason", QString::fromStdString(textMember(b, "reason"))}});
                }
            }
            row["blocks"] = blocks;
            row["ritualEligible"] = card.value("ritualEligible", false);
            row["unsupported"] = QString::fromStdString(textMember(card, "unsupported"));
            const std::string actionType = card.contains("activation") ? textMember(card["activation"], "actionType") : std::string();
            row["actionType"] = prettify(actionType);

            QVariantList options;
            if (card.contains("activation") && card["activation"].contains("options") && card["activation"]["options"].is_array()) {
                for (const auto& o : card["activation"]["options"]) {
                    QVariantMap om;
                    om["id"] = QString::fromStdString(textMember(o, "id"));
                    om["label"] = QString::fromStdString(textMember(o, "label"));
                    // a beast form past the Druid's limits: why, and the restriction going ahead overrules (decision 10)
                    if (o.contains("overruleReason")) {
                        om["overruleReason"] = QString::fromStdString(textMember(o, "overruleReason"));
                        om["overruleId"] = QString::fromLatin1(restriction::kBeastFormLimit);
                    }
                    options.push_back(om);
                }
            }
            row["options"] = options;
            // the use dialog reads these of every card; only a spell has any
            row["payments"] = QVariantList();
            row["contexts"] = QVariantList();
            row["contextKey"] = QString();

            if (card.contains("spellCastingContext")) {
                row["spellLevel"] = card.value("spellLevel", 0);
                row["concentration"] = card.value("concentration", false);
                if (card.contains("spellSaveDC")) row["saveDc"] = card["spellSaveDC"].get<int>();
                if (card.contains("spellAttackBonus")) row["attackBonus"] = signed_(card["spellAttackBonus"].get<int>());
                QVariantList payments;
                for (const auto& p : card["payments"]) {
                    QVariantMap pm;
                    pm["kind"] = QString::fromStdString(textMember(p, "kind"));
                    pm["tier"] = QString::fromStdString(textMember(p, "tier"));
                    pm["label"] = QStringLiteral("%1 level %2")
                                      .arg(textMember(p, "kind") == "pact" ? "Pact" : "Level")
                                      .arg(QString::fromStdString(textMember(p, "tier")));
                    payments.push_back(pm);
                }
                row["payments"] = payments;
                QVariantList contexts;
                auto addContext = [&](const OrderedJson& c) {
                    QVariantMap cm;
                    cm["key"] = QString::fromStdString(textMember(c, "contextKey"));
                    QString who = c.contains("classId") ? prettify(textMember(c, "classId")) : prettify(textMember(c, "sourceKind"));
                    cm["label"] =
                        QStringLiteral("%1, %2%3")
                            .arg(who, QString::fromStdString(textMember(c, "castingAbility")).toUpper(), c.value("legal", false) ? "" : " (not prepared)");
                    cm["legal"] = c.value("legal", false);
                    contexts.push_back(cm);
                };
                if (card.contains("spellCastingContexts") && card["spellCastingContexts"].is_array()) {
                    for (const auto& c : card["spellCastingContexts"]) addContext(c);
                }
                row["contexts"] = contexts;
                row["contextKey"] = QString::fromStdString(textMember(card["spellCastingContext"], "contextKey"));
                {
                    // a character who prepares from a list can prepare or unprepare a leveled spell here
                    const std::string spellId = textMember(card, "featureId");
                    bool isPrepared = false;
                    if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && entity["spellcasting"].contains("prepared") &&
                        entity["spellcasting"]["prepared"].is_array()) {
                        for (const auto& p : entity["spellcasting"]["prepared"]) isPrepared = isPrepared || (p.is_string() && p.get<std::string>() == spellId);
                    }
                    row["prepared"] = isPrepared;
                    row["canPrepare"] = preparesSpells && card.value("spellLevel", 0) > 0;
                }
                row["favoriteGroup"] = QStringLiteral("spells");
                spellCards_.push_back(row);
            } else {
                actionCards_.push_back(row);
            }
        }
    }
    // the starred cards, in the order the person asked for them on the sheet: spells, attacks, weapons, then any other ability
    favoriteGroups_.clear();
    for (const auto& [group, title] : std::vector<std::pair<QString, QString>>{{QStringLiteral("spells"), QStringLiteral("Favorite spells")},
                                                                               {QStringLiteral("attacks"), QStringLiteral("Favorite attacks")},
                                                                               {QStringLiteral("weapons"), QStringLiteral("Favorite weapons")},
                                                                               {QStringLiteral("abilities"), QStringLiteral("Favorite abilities")}}) {
        QVariantList cards;
        for (const QVariantList* list : {&spellCards_, &actionCards_})
            for (const QVariant& c : *list)
                if (c.toMap().value("favorite").toBool() && c.toMap().value("favoriteGroup").toString() == group) cards << c;
        if (!cards.isEmpty()) favoriteGroups_ << QVariantMap{{"group", group}, {"title", title}, {"cards", cards}};
    }

    // levelling: what each class can do next, the classes that could be added, and the choices waiting
    levelTargets_.clear();
    addableClasses_.clear();
    pendingChoices_.clear();
    featsEnabled_ = true;   // the book's table, until a character's own rules are read below
    tableReminders_.clear();
    freeEditLocked_ = false;
    flankingNote_.clear();
    largeDiceNote_.clear();
    shortRestLength_ = QStringLiteral("1 hour");
    longRestLength_ = QStringLiteral("8 hours");
    {
        auto className = [&](const std::string& id) {
            const OrderedJson* def = content().findClass(id);
            return def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : prettify(id);
        };
        struct Held {
            std::string classId, subclassId;
            int level;
        };
        std::vector<Held> held;
        const OrderedJson& identity = entity["identity"];
        if (identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
            for (const auto& c : identity["classes"]) {
                held.push_back({textMember(c, "classId"),
                                c.contains("subclassId") && c["subclassId"].is_string() ? c["subclassId"].get<std::string>() : std::string(),
                                c.value("level", 0)});
            }
        } else if (!textMember(identity, "classId").empty()) {
            held.push_back({textMember(identity, "classId"),
                            identity.contains("subclassId") && identity["subclassId"].is_string() ? identity["subclassId"].get<std::string>() : std::string(),
                            characterLevel(entity)});
        }
        auto dieAt = [&](const OrderedJson& entries, int level) -> int {
            if (!entries.is_array()) return 0;
            for (const auto& e : entries) {
                if (e.value("level", 0) == level) return e.value("hpDie", 0);
            }
            return 0;
        };
        for (const auto& h : held) {
            QVariantMap row;
            row["classId"] = QString::fromStdString(h.classId);
            row["name"] = className(h.classId);
            row["level"] = h.level;
            row["next"] = h.level + 1;
            QString reason;
            int die = 0;
            const OrderedJson* def = content().findClass(h.classId);
            if (!def) {
                reason = QStringLiteral("This class is not in the installed content packs.");
            } else {
                // a pack class has its full progression; a homebrew class's is made from the fields its builder wrote
                const OrderedJson progression = classProgression(*def);
                die = dieAt(progression["entries"], h.level + 1);
                if (!h.subclassId.empty()) {
                    const OrderedJson* sub = content().findSubclass(h.classId, h.subclassId);
                    if (!sub) reason = QStringLiteral("Its subclass is not in the installed content packs.");
                    else if (die == 0 && sub->contains("entries")) die = dieAt((*sub)["entries"], h.level + 1);
                }
                if (reason.isEmpty() && die == 0) reason = QStringLiteral("Highest level reached.");
            }
            row["hpDie"] = die;
            row["reason"] = reason;
            row["canLevel"] = reason.isEmpty();
            levelTargets_.push_back(row);
        }
        // a table of single-class characters offers no other class to take a level in
        if (!held.empty() && effectiveRules().allowMulticlass) {
            std::string ruleset = textMember(entity, "rulesetId");
            for (const OrderedJson* def : content().classesFor(ruleset)) {
                const std::string id = def->value("id", std::string());
                bool has = false;
                for (const auto& h : held) has = has || h.classId == id;
                if (has) continue;
                const OrderedJson progression = classProgression(*def);
                const int die = dieAt(progression["entries"], 1);
                if (die == 0) continue;
                QVariantMap row;
                row["classId"] = QString::fromStdString(id);
                row["name"] = className(id);
                row["hpDie"] = die;
                // what taking this class asks of the character's abilities, when the table asks (the class it would leave counts as much as this one)
                QStringList needs;
                if (tableRules.multiclassPrerequisites) {
                    for (const auto& lack : grimoire::multiclassLacks(*document_, id, content())) needs << QString::fromStdString(lack.text);
                }
                row["needs"] = needs.join(QStringLiteral("; "));
                addableClasses_.push_back(row);
            }
        }
        featsEnabled_ = tableRules.featsEnabled;
        freeEditLocked_ = !freeEditAllowed(tableRules);
        tableReminders_.clear();
        for (const auto& line : tableRules.reminders) tableReminders_ << QString::fromStdString(line);
        flankingNote_ = QString::fromStdString(grimoire::flankingNote(tableRules.flankingMode));
        largeDiceNote_ = largeDice ? QStringLiteral("Large creature: weapon damage dice are doubled (table rule)") : QString();
        shortRestLength_ = QString::fromStdString(restLengthText(tableRules.shortRestMinutes));
        longRestLength_ = QString::fromStdString(restLengthText(tableRules.longRestHours * 60));
        OrderedJson pending = describePendingChoices(*document_, content(), featsEnabled_, tableRules.skillOverlapMode);
        foldSpellGroups(pending, mergedSpellChoices(*document_, content()));
        markCampaignRefusals(pending, campaignAsk());   // what the campaign's package rules do not allow is shown, and cannot be taken
        addOptionPictures(pending, content());
        pendingChoices_ = toVariant(pending).toList();
    }

    hitDicePools_.clear();
    {
        const OrderedJson& hd = entity["resources"]["hitDice"];
        auto addPool = [&](int die, int total, int remaining) {
            QVariantMap row;
            row["die"] = die;
            row["total"] = total;
            row["remaining"] = remaining;
            row["faces"] = hitDieFaces(*document_, die, &content());
            hitDicePools_.push_back(row);
        };
        if (hd.contains("pools") && hd["pools"].is_array()) {
            for (const auto& p : hd["pools"]) addPool(p.value("die", 0), p.value("total", 0), p.value("remaining", 0));
        } else {
            addPool(hd.value("die", 0), hd.value("total", 0), hd.value("remaining", 0));
        }
        const bool restoreAllHitDice = effectiveRules().fullHitDiceOnLongRest;
        hitDiceBudget_ = hitDiceRecoveryBudget(*document_, restoreAllHitDice);
        needsHitDiceChoice_ = hitDiceRecoveryNeedsAllocation(*document_, restoreAllHitDice);
    }
    resourcePools_.clear();
    if (entity["resources"].contains("custom") && entity["resources"]["custom"].is_array()) {
        for (const auto& r : entity["resources"]["custom"]) {
            QVariantMap row;
            row["id"] = QString::fromStdString(textMember(r, "id"));
            row["name"] = QString::fromStdString(r.value("name", textMember(r, "id")));
            row["current"] = r.value("current", 0);
            row["maximum"] = r.value("maximum", 0);
            row["recharge"] = prettify(textMember(r, "recharge"));
            row["giftable"] = r.contains("giftable") && r["giftable"].is_object();
            row["about"] = toVariant(resourceDescription(entity, textMember(r, "id"), textMember(r, "name")));   // [{name, text}], shown on a click
            resourcePools_.push_back(row);
        }
    }

    slots_.clear();
    if (entity.contains("spellcasting") && entity["spellcasting"].is_object() && entity["spellcasting"].contains("slots")) {
        for (const auto& [tier, slot] : entity["spellcasting"]["slots"].items()) {
            const int total = slot.value("total", 0);
            if (total <= 0) continue;
            QVariantMap row;
            row["tier"] = QString::fromStdString(tier);
            row["total"] = total;
            row["used"] = slot.value("used", 0);
            slots_.push_back(row);
        }
    }

    // Wild Shape
    wildShape_.clear();
    {
        const OrderedJson& state = entity["wildShapeState"];
        const bool active = state.is_object() && state.value("active", false);
        wildShape_["active"] = active;
        if (active) {
            const std::string formId = textMember(state, "formId");
            const OrderedJson* form = activeFormOf(entity, &content());
            wildShape_["formName"] = form ? QString::fromStdString(form->value("name", formId)) : prettify(formId);
            wildShape_["beastHp"] = state.value("beastHp", 0);
            wildShape_["beastHpMax"] = state.value("beastHpMax", 0);
            const OrderedJson& expires = state.contains("expiresAt") ? state["expiresAt"] : OrderedJson::object();
            wildShape_["hours"] = expires.is_object() ? expires.value("remaining", 0) : 0;
            wildShape_["nonmagicalResistance"] = form && form->value("nonmagicalPhysicalResistance", false);
        }
    }

    marks_ = toVariant(marksOf(entity)).toList();
    receivedGifts_ = toVariant(receivedGiftsOf(entity)).toList();
    heroicInspiration_ = QVariantMap{
        {"shown", showsHeroicInspiration(entity)}, {"has", hasHeroicInspiration(entity)}, {"resourceful", grantsHeroicInspirationOnLongRest(entity)}};
    {
        const NativeDerived summonDerived = recomputeDerived(*document_, &content());
        summonables_ = toVariant(summonablesOf(entity, formulaInputsFrom(entity, summonDerived.abilityScores))).toList();
        summons_ = toVariant(summonsOf(entity)).toList();
        transformations_.clear();
        const FormulaInputs shapeInputs = formulaInputsFrom(entity, summonDerived.abilityScores);
        for (const auto& t : transformationsOf(entity)) {
            QVariantList forms;
            for (const auto& f : eligibleForms(entity, textMember(t, "featureId"), &content(), shapeInputs)) {
                forms.push_back(QVariantMap{{"id", QString::fromStdString(textMember(f, "id"))},
                                            {"name", QString::fromStdString(textMember(f, "name"))},
                                            {"cr", f.value("challengeRating", 0.0)},
                                            {"ac", f.value("ac", 0.0)},
                                            {"hp", f.value("hp", 0.0)}});
            }
            transformations_.push_back(QVariantMap{
                {"featureId", QString::fromStdString(textMember(t, "featureId"))}, {"name", QString::fromStdString(textMember(t, "name"))}, {"forms", forms}});
        }
    }

    // a companion (G08)
    companion_.clear();
    {
        const auto stateIt = entity.find("companionState");
        const bool active = stateIt != entity.end() && stateIt->is_object() && stateIt->value("active", false);
        const CompanionTemplate* eligible = eligibleCompanionTemplate(entity);
        companion_["available"] = eligible != nullptr && !active;

        const CompanionTemplate* shown = eligible;   // what could be summoned, shown so the button can say what it would summon
        if (active) {
            const std::string activeId = stateIt->value("templateId", std::string());
            shown = nullptr;
            for (const auto& t : companionTemplates()) {
                if (t.id == activeId) {
                    shown = &t;
                    break;
                }
            }
        }
        companion_["active"] = active;
        if (shown) {
            companion_["templateId"] = QString::fromStdString(shown->id);
            companion_["name"] = QString::fromStdString(shown->name);
            companion_["ac"] = shown->ac;
            QVariantList attacks;
            for (const auto& a : shown->attacks) {
                QVariantMap row;
                row["name"] = QString::fromStdString(a.name);
                row["damageDice"] = QString::fromStdString(a.damageDice);
                row["damageType"] = QString::fromStdString(a.damageType);
                attacks.push_back(row);
            }
            companion_["attacks"] = attacks;
        }
        if (active) {
            companion_["hp"] = stateIt->value("hp", 0);
            companion_["hpMax"] = stateIt->value("hpMax", 0);
        }
    }

    // weapon mastery (C27, 2024 rules)
    weaponMastery_.clear();
    {
        weaponMastery_["capacity"] = weaponMasteryCapacity(*document_, &content());
        const auto& ruleText = masteryRuleText();
        // a pack's weapon types are in the eligible list only (masteredWeaponIds keeps eligible ids), so each pick's row is read from there
        const auto eligibleEntries = eligibleMasteryWeapons(*document_, &content());
        QVariantList mastered;
        for (const auto& id : masteredWeaponIds(*document_, &content())) {
            const auto entry = std::find_if(eligibleEntries.begin(), eligibleEntries.end(), [&](const WeaponMasteryEntry& e) { return e.id == id; });
            if (entry == eligibleEntries.end()) continue;
            QVariantMap row;
            row["id"] = QString::fromStdString(entry->id);
            row["name"] = QString::fromStdString(entry->name);
            row["mastery"] = QString::fromStdString(entry->mastery);
            const auto it = ruleText.find(entry->mastery);
            row["masteryText"] = it != ruleText.end() ? QString::fromStdString(it->second) : QString();
            mastered.push_back(row);
        }
        weaponMastery_["mastered"] = mastered;
        QVariantList eligible;
        for (const auto& entry : eligibleEntries) {
            QVariantMap row;
            row["id"] = QString::fromStdString(entry.id);
            row["name"] = QString::fromStdString(entry.name);
            row["mastery"] = QString::fromStdString(entry.mastery);
            eligible.push_back(row);
        }
        weaponMastery_["eligible"] = eligible;
    }

    // skills and notes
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
        row["bonus"] = signed_(check.value("bonus", 0));
        row["state"] = QString::fromStdString(textMember(check, "state", "straight"));
        const OrderedJson& flags = native.skillFlags.contains(id) ? native.skillFlags[id] : OrderedJson::object();
        row["trained"] = flags.value("trained", false);
        row["expertise"] = flags.value("expertise", false);
        skills_.push_back(row);
    }
    {
        const Notes n = readNotes(entity);
        notes_.clear();
        notes_["backstory"] = QString::fromStdString(n.backstory);
        notes_["sessionNotes"] = QString::fromStdString(n.sessionNotes);
        notes_["personalNotes"] = QString::fromStdString(n.personalNotes);
    }

    // the bag, coin, conditions and death saves
    inventory_.clear();
    {
        const std::string ruleset = textMember(entity, "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(entity, "rulesetId");
        auto nameOf = [&](const std::string& itemId, const OrderedJson* def) {
            return def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : prettify(itemId);
        };
        const OrderedJson& inv = entity["inventory"];
        for (const char* side : {"equipped", "carried"}) {
            if (!inv.is_object() || !inv.contains(side) || !inv[side].is_array()) continue;
            for (const auto& inst : inv[side]) {
                const std::string itemId = textMember(inst, "itemId");
                const OrderedJson* def = content().find(itemId);
                QString kind = QStringLiteral("Gear");
                bool needsAttunement = inst.value("requiresAttunement", false);
                if (def) {
                    const ItemEntry entry = itemEntryOf(*def);
                    if (isShield(entry)) kind = QStringLiteral("Shield");
                    else if (armorWeightOf(entry) != ArmorWeight::None) kind = QStringLiteral("Armor");
                    else if (isWeapon(entry)) kind = QStringLiteral("Weapon");
                    needsAttunement = needsAttunement || itemRequiresAttunement(*def);
                }
                QVariantMap row;
                row["instanceId"] = QString::fromStdString(textMember(inst, "id"));
                row["itemId"] = QString::fromStdString(itemId);
                row["name"] = nameOf(itemId, def);
                row["pinnedUnavailable"] = std::any_of(resolution_.issues.begin(), resolution_.issues.end(), [&](const auto& i) {
                    return i.kind != grimoire::ResolutionIssueKind::NotPinned && i.key == "item:" + itemId;
                });
                row["kind"] = kind;
                row["quantity"] = inst.value("quantity", 1);
                row["worn"] = std::string(side) == "equipped";
                row["attuned"] = inst.value("attuned", false);
                row["needsAttunement"] = needsAttunement;
                // a homebrew item may carry a picture (a data: URI); the packs' items never do
                row["imageUri"] = def ? pictureIn(*def, "imageUri") : QString();
                row["stackable"] = kind == QStringLiteral("Gear") && !needsAttunement && !(def && def->contains("features") && !(*def)["features"].empty());
                row["modes"] = def ? modeSwitchesOf(def->value("features", OrderedJson::array()), entity, textMember(inst, "id")) : QVariantList();
                inventory_.push_back(row);
            }
        }
        attunedCount_ = countAttuned(entity);
        attunementLimit_ = attunementCap(entity);

        coins_.clear();
        for (const char* kind : {"pp", "gp", "ep", "sp", "cp"}) {
            coins_[kind] = inv.is_object() && inv.contains("currency") && inv["currency"].is_object() ? inv["currency"].value(kind, 0) : 0;
        }

        conditions_.clear();
        const OrderedJson& monitor = entity["conditionMonitor"];
        exhaustion_ = monitor.is_object() ? monitor.value("exhaustion", 0) : 0;
        if (monitor.is_object() && monitor.contains("active") && monitor["active"].is_array()) {
            for (const auto& c : monitor["active"]) {
                const std::string id = textMember(c, "id");
                const OrderedJson* record = content().findCondition(id, ruleset);
                QVariantMap row;
                row["id"] = QString::fromStdString(id);
                row["name"] = record && record->contains("name") && (*record)["name"].is_string() ? QString::fromStdString((*record)["name"].get<std::string>())
                                                                                                  : prettify(id);
                bool byDm = false;
                if (!record) {
                    // a ruling the DM put on for a time is a condition of its own: it is called what its feature is called
                    const OrderedJson& features = entity.contains("features") && entity["features"].is_array() ? entity["features"] : OrderedJson::array();
                    for (const auto& f : features) {
                        if (!f.is_object() || !f.contains("addedBy") || f["addedBy"] != "dm" || !f.contains("source") || !f["source"].is_object()) continue;
                        if (f["source"].contains("refId") && f["source"]["refId"] == id && f.contains("name") && f["name"].is_string()) {
                            row["name"] = QString::fromStdString(f["name"].get<std::string>());
                            byDm = true;
                            break;
                        }
                    }
                }
                row["dm"] = byDm;
                const bool timed = c.contains("duration") && c["duration"].is_object() && textMember(c["duration"], "unit") == "rounds";
                row["rounds"] = timed ? c["duration"].value("remaining", 0) : 0;
                row["untilRest"] =
                    c.contains("duration") && c["duration"].is_object() && c["duration"].contains("unit") && c["duration"]["unit"] == "until_rest";
                row["suppressed"] = c.contains("suppressedBy") && c["suppressedBy"].is_array() && !c["suppressedBy"].empty();
                conditions_.push_back(row);
            }
        }
        conditionChoices_.clear();
        for (const OrderedJson* record : content().conditionsFor(ruleset)) {
            const std::string id = record->value("id", std::string());
            QVariantMap row;
            row["id"] = QString::fromStdString(id);
            row["name"] =
                record->contains("name") && (*record)["name"].is_string() ? QString::fromStdString((*record)["name"].get<std::string>()) : prettify(id);
            conditionChoices_.push_back(row);
        }
        bool hasExhaustion = false;
        for (const auto& c : conditionChoices_) hasExhaustion = hasExhaustion || c.toMap().value("id").toString() == QStringLiteral("exhaustion");
        if (!hasExhaustion) conditionChoices_.push_back(QVariantMap{{"id", "exhaustion"}, {"name", "Exhaustion"}});

        deathSaves_.clear();
        const OrderedJson& saves = entity["resources"]["deathSaves"];
        const int failures = saves.is_object() ? saves.value("failures", 0) : 0;
        deathSaves_["atZero"] = hp_ == 0 && maxHp_ > 0;
        deathSaves_["successes"] = saves.is_object() ? saves.value("successes", 0) : 0;
        deathSaves_["failures"] = failures;
        deathSaves_["stable"] = saves.is_object() && saves.value("stable", false);
        deathSaves_["dead"] = failures >= 3;
    }

    // content the character refers to that is not installed: reported, never removed from the character
    missingContent_.clear();
    for (const auto& ref : unresolvedReferences(document_->entity(), content())) {
        missingContent_ << QStringLiteral("%1 \u201C%2\u201D").arg(QString::fromStdString(ref.type), QString::fromStdString(ref.id));
    }
    // packs this character needs: what it remembers from before and what the installed content says it uses now
    try {
        packShortfalls_.clear();
        for (const auto& s : grimoire::packShortfalls(
                 mergeRequiredPacks(storedRequiredPacks(document_->entity()), requiredPacksFor(document_->entity(), content())), content())) {
            packShortfalls_.push_back(
                QVariantMap{{"id", QString::fromStdString(s.id)}, {"text", QString::fromStdString(s.text)}, {"problem", QString::fromStdString(s.problem)}});
        }
        issues_.clear();
        for (const auto& i : validateCharacter(document_->entity(), content())) {
            issues_.push_back(QVariantMap{{"severity", QString::fromStdString(i.severity)},
                                          {"code", QString::fromStdString(i.code)},
                                          {"message", QString::fromStdString(i.message)},
                                          {"suggestedFix", QString::fromStdString(i.suggestedFix)}});
        }
    } catch (const std::exception&) {   // a character file with something of the wrong kind: no banner and no list, the sheet still opens
        packShortfalls_.clear();
        issues_.clear();
    }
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

QVariantMap CharacterViewModel::upgradePreview() const {
    QVariantMap out;
    QVariantList differences;
    for (const QString& line : versionDifferences_) differences.push_back(line);
    out["differences"] = differences;
    out["needed"] = !versionDifferences_.isEmpty();
    out["pinned"] = versionsPinned_;
    out["effects"] = QVariantList();
    out["canApprove"] = false;
    out["refusal"] = QString();
    if (!document_) return out;
    // what the sheet would show if the installed versions were used: the numbers under the pinned content against the numbers under the installed
    SimulationResult change{*document_, *document_, recomputeDerived(*document_, &content()), recomputeDerived(*document_, &installed_)};
    out["effects"] = toVariantRows(buildBackgroundSwapPreviewRows(change));
    // and whether the pinned result would pass the same checks as any step, on a copy
    grimoire::state::StateService scratch;
    installStateValidation(scratch);
    CharacterDocument copy = *document_;
    try {
        grimoire::MemoryRevisionStore throwaway;   // a look keeps nothing: the texts the lock would name go to a store that is dropped
        const DependencyLock now = currentLockFor(copy.entity(), installed_, RulesetService::instance().catalog(), operationRegistry(),
                                                  QDateTime::currentSecsSinceEpoch(), &throwaway);
        const auto r = scratch.run(copy, "Versions pinned", "other", [&](CharacterDocument& working) {
            attachLock(working, now);
            return grimoire::state::OperationResult{true, std::string()};
        });
        out["canApprove"] = !r.refused;
        out["refusal"] = QString::fromStdString(r.note);
    } catch (const std::exception& e) {
        out["refusal"] = QStringLiteral("The versions could not be kept: %1").arg(e.what());
    }
    return out;
}

void CharacterViewModel::pinToInstalled() {
    if (!document_) return;
    DependencyLock now;
    try {
        now = currentLockFor(document_->entity(), installed_, RulesetService::instance().catalog(), operationRegistry(), QDateTime::currentSecsSinceEpoch(),
                             &revisions());
    } catch (const std::exception& e) {
        message_ = QStringLiteral("The versions could not be kept: %1").arg(e.what());
        refresh();
        return;
    }
    step("Versions pinned", "other", {}, [&](CharacterDocument& working) {
        attachLock(working, now);
        return grimoire::state::OperationResult{true, std::string()};
    });
    message_ = QStringLiteral("This character is now pinned to the installed versions.");
    refresh();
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
    for (const QVariant& p : ruleProfiles()) {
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
