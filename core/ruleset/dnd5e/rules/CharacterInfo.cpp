#include "core/ruleset/dnd5e/rules/CharacterInfo.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>
#include <set>

namespace grimoire {

namespace {

// "ranger.hunter" and "human_2024" as words, for what the content does not know
std::string readable(std::string id) {
    const size_t dot = id.rfind('.');
    if (dot != std::string::npos) id = id.substr(dot + 1);
    std::replace(id.begin(), id.end(), '_', ' ');
    bool start = true;
    for (char& c : id) {
        if (start && std::isalpha(static_cast<unsigned char>(c))) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        start = c == ' ';
    }
    return id;
}

OrderedJson row(const std::string& label, const std::string& value, const std::string& kind = {}, const std::string& id = {}) {
    return OrderedJson{{"label", label}, {"value", value}, {"kind", kind}, {"id", id}};
}

void add(OrderedJson& sections, const std::string& title, OrderedJson rows) {
    if (!rows.empty()) sections.push_back(OrderedJson{{"title", title}, {"rows", std::move(rows)}});
}

std::string classNameOf(const ItemCatalog& catalog, const std::string& classId) {
    const OrderedJson* def = catalog.findClass(classId);
    const std::string name = def ? textMember(*def, "name") : std::string();
    return name.empty() ? readable(classId) : name;
}

std::string subraceNameOf(const ItemCatalog& catalog, const std::string& raceId, const std::string& subraceId) {
    for (const OrderedJson* sub : catalog.subracesOf(raceId)) {
        if (textMember(*sub, "id") == subraceId && !textMember(*sub, "name").empty()) return textMember(*sub, "name");
    }
    const std::string known = catalog.nameOf("subrace", subraceId);
    return known.empty() ? readable(subraceId) : known;
}

// where a choice came from, from the id it is stored under: "race_choice_...", "background_choice_..." or "<class>:..."
std::string originOf(const ItemCatalog& catalog, const std::string& choiceId) {
    if (choiceId.rfind("race_choice_", 0) == 0) return "species";
    if (choiceId.rfind("background_choice_", 0) == 0) return "background";
    const size_t colon = choiceId.find(':');
    if (colon != std::string::npos) return classNameOf(catalog, choiceId.substr(0, colon));
    return {};
}

// what was picked, by the name the choice's own list gives the option ("fs_defense" is "Defense"), or the id made readable
std::string pickedText(const OrderedJson& state) {
    std::string out;
    if (!state.contains("selections") || !state["selections"].is_array()) return out;
    const OrderedJson& pool =
        state.contains("definition") && state["definition"].is_object() && state["definition"].contains("pool") ? state["definition"]["pool"] : OrderedJson();
    for (const auto& s : state["selections"]) {
        if (!s.is_string()) continue;
        std::string id = s.get<std::string>();
        std::string target;   // "option::target" is a repeatable option taken for one target
        const size_t sep = id.find("::");
        if (sep != std::string::npos) {
            target = id.substr(sep + 2);
            id = id.substr(0, sep);
        }
        if (id.rfind("feat:", 0) == 0) id = id.substr(5);
        std::string label;
        if (pool.is_array()) {
            for (const auto& o : pool)
                if (textMember(o, "id") == id && !textMember(o, "label").empty()) label = textMember(o, "label");
        }
        if (label.empty()) label = readable(id);
        if (!target.empty()) label += " (" + readable(target) + ")";
        if (!out.empty()) out += ", ";
        out += label;
    }
    return out;
}

std::string withoutFinalStop(std::string s) {
    while (!s.empty() && (s.back() == '.' || s.back() == ' ')) s.pop_back();
    return s;
}

} // namespace

OrderedJson characterInfo(const CharacterDocument& character, const ItemCatalog& catalog) {
    const OrderedJson& entity = character.entity();
    const OrderedJson identity = entity.contains("identity") && entity["identity"].is_object() ? entity["identity"] : OrderedJson::object();
    OrderedJson sections = OrderedJson::array();

    // where the character comes from
    OrderedJson origin = OrderedJson::array();
    const std::string raceId = textMember(identity, "raceId");
    if (!raceId.empty()) {
        const std::string known = catalog.nameOf("race", raceId);
        origin.push_back(row("Species", known.empty() ? readable(raceId) : known, "species", raceId));
    }
    const std::string subraceId = textMember(identity, "subRaceId");
    if (!subraceId.empty()) origin.push_back(row("Subrace", subraceNameOf(catalog, raceId, subraceId)));
    const std::string backgroundId = textMember(identity, "backgroundId");
    if (!backgroundId.empty()) {
        const std::string known = catalog.nameOf("background", backgroundId);
        origin.push_back(row("Background", known.empty() ? readable(backgroundId) : known, "background", backgroundId));
    }
    if (!textMember(identity, "alignment").empty()) origin.push_back(row("Alignment", textMember(identity, "alignment")));
    add(sections, "Origin", std::move(origin));

    // the classes, each with its subclass
    OrderedJson classes = OrderedJson::array();
    OrderedJson held = identity.contains("classes") && identity["classes"].is_array() ? identity["classes"] : OrderedJson::array();
    if (held.empty() && !textMember(identity, "classId").empty()) {
        held.push_back(OrderedJson{
            {"classId", textMember(identity, "classId")}, {"subclassId", textMember(identity, "subclassId")}, {"level", characterLevel(entity, 1)}});
    }
    const bool several = held.size() > 1;
    for (const auto& c : held) {
        const std::string classId = textMember(c, "classId");
        if (classId.empty()) continue;
        const std::string name = classNameOf(catalog, classId);
        classes.push_back(row("Class", name + ", level " + std::to_string(intMember(c, "level", 0)), "class", classId));
        const std::string subclassId = textMember(c, "subclassId");
        if (!subclassId.empty()) {
            const OrderedJson* sub = catalog.findSubclass(classId, subclassId);
            const std::string subName = sub ? textMember(*sub, "name") : std::string();
            classes.push_back(row(several ? "Subclass (" + name + ")" : "Subclass", subName.empty() ? readable(subclassId) : subName));
        }
    }
    add(sections, "Class", std::move(classes));

    // the feats taken
    OrderedJson feats = OrderedJson::array();
    std::set<std::string> seen;
    if (entity.contains("features") && entity["features"].is_array()) {
        for (const auto& f : entity["features"]) {
            if (!f.contains("source") || textMember(f["source"], "kind") != "feat") continue;
            if (!seen.insert(textMember(f, "id")).second) continue;
            feats.push_back(row("Feat", textMember(f, "name")));
        }
    }
    add(sections, "Feats", std::move(feats));

    // the choices made, and the ones still waiting
    OrderedJson made = OrderedJson::array(), waiting = OrderedJson::array();
    if (entity.contains("choices") && entity["choices"].is_array()) {
        for (const auto& state : entity["choices"]) {
            if (!state.is_object() || !state.contains("definition") || !state["definition"].is_object()) continue;
            const OrderedJson& def = state["definition"];
            const std::string kind = textMember(def, "kind"), id = textMember(state, "id");
            const bool resolved = state.contains("resolved") && state["resolved"].is_boolean() && state["resolved"].get<bool>();
            if (!resolved) {
                waiting.push_back(row(withoutFinalStop(textMember(def, "prompt")), "Not chosen yet"));
                continue;
            }
            if (state.contains("skipped") && state["skipped"].is_boolean() && state["skipped"].get<bool>()) continue;
            const std::string picked = pickedText(state);
            if (picked.empty()) continue;
            std::string label;
            if (kind == "skill") label = "Skills";
            else if (kind == "expertise") label = "Expertise";
            else if (kind == "tool") label = "Tools";
            else if (kind == "language") label = "Languages";
            else if (kind == "feature_pool") label = withoutFinalStop(textMember(def, "prompt"));
            else continue;   // equipment and spells have their own places on the sheet; a subclass and the improvements are shown above
            if (kind != "feature_pool") {
                const std::string from = originOf(catalog, id);
                if (!from.empty()) label += " (" + from + ")";
            }
            made.push_back(row(label, picked));
        }
    }
    add(sections, "Choices made", std::move(made));
    add(sections, "Still to choose", std::move(waiting));

    return OrderedJson{{"sections", sections}};
}

} // namespace grimoire
