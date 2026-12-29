// CharacterViewModel, the sheet's exploration view and the portrait: senses and movement set by hand, starred features, the exploration notes.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

QVariantMap CharacterViewModel::explorationOf(const OrderedJson& entity, const OrderedJson& derived) const {
    const dnd5e::Vocabulary vocabulary = vocabularyFor(&content());
    auto names = [&](const OrderedJson& list, auto nameOf) {
        QStringList out;
        for (const auto& v : list)
            if (v.is_string()) out << QString::fromStdString(nameOf(v.get<std::string>(), vocabulary));
        return out;
    };
    auto list = [](const std::vector<std::string>& v) {
        QStringList out;
        for (const auto& s : v) out << QString::fromStdString(s);
        return out;
    };
    QVariantMap out;
    QVariantList speeds{QVariantMap{{"type", "walk"}, {"range", intMember(derived, "speed")}}};
    if (derived.contains("movement") && derived["movement"].is_object()) {
        for (const auto& [type, range] : derived["movement"].items())
            speeds << QVariantMap{{"type", QString::fromStdString(type)}, {"range", range.is_number() ? range.get<int>() : 0}};
    }
    out["speeds"] = speeds;
    QVariantList senses;
    if (derived.contains("senses") && derived["senses"].is_array()) {
        for (const auto& s : derived["senses"]) {
            senses << QVariantMap{{"type", QString::fromStdString(textMember(s, "type"))},
                                  {"range", intMember(s, "range")},
                                  {"note", s.contains("note") && s["note"].is_string() ? QString::fromStdString(s["note"].get<std::string>()) : QString()}};
        }
    }
    out["senses"] = senses;
    QVariantList manualSenses, manualMovement;
    for (const auto& s : manualSensesOf(entity))
        manualSenses << QVariantMap{{"type", QString::fromStdString(s.type)}, {"range", s.range}, {"note", QString::fromStdString(s.note)}};
    for (const auto& m : manualMovementOf(entity)) manualMovement << QVariantMap{{"type", QString::fromStdString(m.type)}, {"range", m.range}};
    out["manualSenses"] = manualSenses;
    out["manualMovement"] = manualMovement;
    const OrderedJson& prof = objectOrEmpty(entity, "proficiencies");
    out["languages"] = names(arrayOrEmpty(prof, "languages"), languageName);
    out["tools"] = names(arrayOrEmpty(prof, "tools"), toolName);
    QVariantList features;
    if (entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"]) {
            const std::string id = textMember(f, "id");
            if (id == "manual_senses" || id == "manual_movement" || !flagMember(f, "isActive", true)) continue;
            features << QVariantMap{{"id", QString::fromStdString(id)},
                                    {"name", QString::fromStdString(textMember(f, "name", id))},
                                    {"description", QString::fromStdString(textMember(f, "description"))},
                                    {"starred", truthyMember(f, "explorationTag")}};
        }
    }
    out["features"] = features;
    const ExplorationNotes n = explorationNotesOf(entity);
    out["notes"] = QVariantMap{{"scratch", QString::fromStdString(n.scratch)},
                               {"objectives", list(n.objectives)},
                               {"npcs", list(n.npcs)},
                               {"clues", list(n.clues)},
                               {"locations", list(n.locations)}};
    return out;
}

void CharacterViewModel::setManualSenses(const QVariantList& senses) {
    if (!document_) return;
    std::vector<ManualSense> list;
    for (const QVariant& v : senses) {
        const QVariantMap m = v.toMap();
        if (m.value("type").toString().isEmpty()) continue;
        list.push_back({m.value("type").toString().toStdString(), m.value("range").toInt(), m.value("note").toString().toStdString()});
    }
    step("Senses set by hand", "other", {}, [&](CharacterDocument& working) {
        grimoire::setManualSenses(working, list, &content());
        return grimoire::state::OperationResult{true, ""};
    });
    refresh();
}

void CharacterViewModel::setManualMovement(const QVariantList& moves) {
    if (!document_) return;
    std::vector<ManualMove> list;
    for (const QVariant& v : moves) {
        const QVariantMap m = v.toMap();
        if (m.value("type").toString().isEmpty()) continue;
        list.push_back({m.value("type").toString().toStdString(), m.value("range").toInt()});
    }
    step("Speeds set by hand", "other", {}, [&](CharacterDocument& working) {
        grimoire::setManualMovement(working, list, &content());
        return grimoire::state::OperationResult{true, ""};
    });
    refresh();
}

void CharacterViewModel::setPortrait(const QString& uri) {
    if (!document_) return;
    step(uri.isEmpty() ? "Portrait removed" : "Portrait changed", "other", {}, [&](CharacterDocument& working) {
        const bool done = grimoire::setPortrait(working, uri.toStdString());
        return grimoire::state::OperationResult{done, done ? "" : "That is not a picture."};
    });
    refresh();
}

QString CharacterViewModel::setPortraitFrom(const QUrl& file) {
    const PreparedPicture picture = preparePicture(file.isLocalFile() ? file.toLocalFile() : file.toString());
    if (!picture.ok) return picture.error;
    setPortrait(picture.iconUri);
    return {};
}

void CharacterViewModel::toggleExplorationStar(const QString& featureId) {
    if (!document_) return;
    step("Feature starred for exploration", "other", {}, [&](CharacterDocument& working) {
        const bool done = toggleExplorationTag(working, featureId.toStdString());
        return grimoire::state::OperationResult{done, done ? "" : "That feature is no longer on the sheet."};
    });
    refresh();
}

void CharacterViewModel::setExplorationNotes(const QVariantMap& notes) {
    if (!document_) return;
    auto strings = [&](const char* key) {
        std::vector<std::string> out;
        for (const QString& s : notes.value(key).toStringList()) out.push_back(s.toStdString());
        return out;
    };
    ExplorationNotes n;
    n.scratch = notes.value("scratch").toString().toStdString();
    n.objectives = strings("objectives");
    n.npcs = strings("npcs");
    n.clues = strings("clues");
    n.locations = strings("locations");
    step(
        "Exploration notes edited", "other", {},
        [&](CharacterDocument& working) {
            grimoire::setExplorationNotes(working, n);
            return grimoire::state::OperationResult{true, ""};
        },
        false);
    refresh();
}
