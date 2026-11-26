// MIG-003 / MIG-004: the package engine (PackageImport.h) knows no game. The content categories of a package, how a record is
// checked, what it refers to and how those references are rewritten come from a PackageCategories the caller supplies. These cases
// run the whole engine, and the import review on top of it, against an invented game ("widgets" and "gadgets") that shares no word
// with D&D, so a build that quietly kept D&D knowledge in the engine fails here.
#include "tests/TestSupport.h"
#include "core/homebrew/GenericPackage.h"
#include "core/homebrew/ImportReview.h"
#include "core/homebrew/PackageImport.h"
#include "core/schema/SchemaBundle.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

// widgets refer to gadgets (and, to prove nothing is special-cased, to a "spell" and an "item" of a game that has none of its own)
class WidgetCategories : public PackageCategories {
public:
    const std::vector<PackageCategory>& saveOrder() const override {
        static const std::vector<PackageCategory> list = {{"widgets", "widget"}, {"gadgets", "gadget"}};
        return list;
    }
    const std::vector<PackageCategory>& checkOrder() const override {
        static const std::vector<PackageCategory> list = {{"gadgets", "gadget"}, {"widgets", "widget"}};
        return list;
    }
    std::vector<std::string> check(const std::string& type, const OrderedJson& record) const override {
        if (type == "widget" && !(record.contains("size") && record["size"].is_number())) return {"size must be a number"};
        return {};
    }
    std::vector<std::string> checkReferences(const std::string& type, const OrderedJson& record) const override {
        if (type == "gadget" && record.value("maker", std::string()).empty())
            return {"gadget \"" + record.value("id", std::string()) + "\": maker is required."};
        return {};
    }
    std::vector<std::pair<std::string, std::string>> dependenciesOf(const std::string& type, const OrderedJson& record) const override {
        std::vector<std::pair<std::string, std::string>> refs;
        if (type != "widget") return refs;
        if (record.contains("gadgets"))
            for (const auto& g : record["gadgets"]) refs.push_back({"gadget", g.get<std::string>()});
        if (record.contains("spell")) refs.push_back({"spell", record["spell"].get<std::string>()});
        if (record.contains("item")) refs.push_back({"item", record["item"].get<std::string>()});
        return refs;
    }
    OrderedJson rewriteReferences(const std::string& type, const OrderedJson& record, const std::map<std::string, std::string>& remap) const override {
        OrderedJson out = record;
        if (type == "widget" && out.contains("gadgets")) {
            for (auto& g : out["gadgets"]) {
                const auto it = remap.find("gadget:" + g.get<std::string>());
                if (it != remap.end()) g = it->second;
            }
        }
        return out;
    }
    bool reportsMissing(const std::string& type) const override { return type != "gadget"; }
    bool isBuiltInSchema(const std::string& schemaId) const override { return schemaId.rfind("widgetlib.", 0) == 0; }
};

const WidgetCategories kWidgets;
const std::set<std::string> kKnown = {"widgetry"};

const LocalLookup nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
const OfficialLookup nobody = [](const std::string&, const std::string&) { return false; };

std::string pack(const OrderedJson& homebrew, OrderedJson extra = OrderedJson::object()) {
    OrderedJson p =
        OrderedJson{{"formatVersion", 1}, {"packType", "content-pack"}, {"name", "Widgets"}, {"characters", OrderedJson::array()}, {"homebrew", homebrew}};
    for (auto it = extra.begin(); it != extra.end(); ++it) p[it.key()] = it.value();
    return p.dump();
}

OrderedJson widget(const std::string& id, OrderedJson gadgets = OrderedJson::array()) {
    return OrderedJson{{"id", id}, {"name", id}, {"size", 3}, {"gadgets", std::move(gadgets)}};
}
OrderedJson gadget(const std::string& id) { return OrderedJson{{"id", id}, {"name", id}, {"maker", "acme"}}; }

bool mentions(const std::vector<std::string>& lines, const std::string& needle) {
    for (const auto& l : lines)
        if (l.find(needle) != std::string::npos) return true;
    return false;
}

} // namespace

TEST_CASE("the engine reads a package of an invented game with no D&D category in sight", "[package][architecture]") {
    const auto text =
        pack(OrderedJson{{"gadgets", OrderedJson::array({gadget("g1")})}, {"widgets", OrderedJson::array({widget("w1", OrderedJson::array({"g1"}))})}});
    const PackagePreview p = previewPackage(text, kWidgets, kKnown, nothingLocal, nobody);
    CHECK(p.blocking.empty());
    REQUIRE(p.entries.size() == 2);
    CHECK(p.entries[0].type == "widget");   // the provider's own save order
    CHECK(p.entries[1].type == "gadget");
}

TEST_CASE("a member of `homebrew` that the supplied categories do not list is an unrecognized content type", "[package][architecture]") {
    // "spells" is a D&D category; to this provider it is a stranger, exactly as "widgets" is a stranger to the D&D one
    const auto text = pack(OrderedJson{{"spells", OrderedJson::array({OrderedJson{{"id", "s1"}, {"name", "s1"}}})}});
    const PackagePreview p = previewPackage(text, kWidgets, kKnown, nothingLocal, nobody);
    REQUIRE(p.blocking.size() == 1);
    CHECK(mentions(p.blocking, "unrecognized content type"));
    CHECK(mentions(p.blocking, "spells"));
}

TEST_CASE("each record is checked by the supplied categories, in the supplied check order", "[package][architecture]") {
    OrderedJson bad = widget("w1");
    bad.erase("size");
    const auto text = pack(OrderedJson{{"widgets", OrderedJson::array({bad})}});
    const PackagePreview p = previewPackage(text, kWidgets, kKnown, nothingLocal, nobody);
    REQUIRE(p.blocking.size() == 1);
    CHECK(p.blocking[0] == "widget \"w1\": size must be a number");
}

TEST_CASE("the references a record cannot do without are asked of the supplied categories", "[package][architecture]") {
    OrderedJson orphan = gadget("g1");
    orphan.erase("maker");
    const auto text = pack(OrderedJson{{"gadgets", OrderedJson::array({orphan})}});
    const PackagePreview p = previewPackage(text, kWidgets, kKnown, nothingLocal, nobody);
    REQUIRE(p.blocking.size() == 1);
    CHECK(mentions(p.blocking, "maker is required"));
}

TEST_CASE("a missing reference is reported unless the supplied categories say that type is not worth reporting", "[package][architecture]") {
    // "spell" and "item" mean something only to D&D; here they are ordinary types and are reported like any other. A "gadget" is the
    // type this provider exempts.
    OrderedJson w = widget("w1", OrderedJson::array({"g_missing"}));
    w["spell"] = "some_spell";
    w["item"] = "some_item";
    const auto text = pack(OrderedJson{{"widgets", OrderedJson::array({w})}});
    const PackagePreview p = previewPackage(text, kWidgets, kKnown, nothingLocal, nobody);
    CHECK(p.blocking.empty());
    std::set<std::string> reported;
    for (const auto& i : p.issues)
        if (i.code == "package_missing_dependency") reported.insert(i.affectedId);
    CHECK(reported == std::set<std::string>{"some_spell", "some_item"});   // g_missing is exempt
}

TEST_CASE("a copy rewrites the references through the supplied categories", "[package][architecture]") {
    const auto text =
        pack(OrderedJson{{"gadgets", OrderedJson::array({gadget("g1")})}, {"widgets", OrderedJson::array({widget("w1", OrderedJson::array({"g1"}))})}});
    const LocalLookup hasGadget = [](const std::string& type, const std::string& id) -> std::optional<OrderedJson> {
        if (type == "gadget" && id == "g1") return OrderedJson{{"id", "g1"}, {"name", "other"}, {"maker", "other"}};
        return std::nullopt;
    };
    const PackagePreview p = previewPackage(text, kWidgets, kKnown, hasGadget, nobody);
    REQUIRE(p.conflicts.size() == 1);
    const ImportPlan plan = planImport(p, kWidgets, {{"gadget:g1", ImportChoice::Copy}}, [](const std::string&, const std::string& id) { return id + "_2"; });
    bool sawWidget = false;
    for (const auto& e : plan.toSave) {
        if (e.type != "widget") continue;
        sawWidget = true;
        CHECK(e.item["gadgets"][0] == "g1_2");
    }
    CHECK(sawWidget);
}

TEST_CASE("an export follows the supplied categories' dependencies", "[package][architecture]") {
    const std::map<std::string, OrderedJson> library = {
        {"widget:w1", widget("w1", OrderedJson::array({"g1"}))},
        {"gadget:g1", gadget("g1")},
    };
    const LocalLookup local = [&](const std::string& type, const std::string& id) -> std::optional<OrderedJson> {
        const auto it = library.find(type + ":" + id);
        if (it == library.end()) return std::nullopt;
        return it->second;
    };
    const ExportPlan plan = planExport(kWidgets, {{"widget", "w1"}}, local, nobody);
    REQUIRE(plan.selected.size() == 1);
    REQUIRE(plan.dependencies.size() == 1);
    CHECK(plan.dependencies[0] == std::make_pair(std::string("gadget"), std::string("g1")));
}

TEST_CASE("which schema ids are the application's own comes from the supplied categories", "[package][architecture]") {
    const OrderedJson category = OrderedJson::parse(R"({"id":"widgetry.thing","fields":[
        {"id":"a","kind":"reference","constraints":{"schema":"widgetlib.core"}},
        {"id":"b","kind":"list","constraints":{"itemSchema":"mine.other"}}]})");
    const auto refs = dependenciesOf(kWidgets, "schema", category);
    REQUIRE(refs.size() == 1);
    CHECK(refs[0] == std::make_pair(std::string("schema"), std::string("mine.other")));   // widgetlib.* is built in; the D&D prefixes are not
    const OrderedJson dndStyle = OrderedJson::parse(R"({"id":"x","fields":[{"id":"a","kind":"reference","constraints":{"schema":"dnd5e.race"}}]})");
    CHECK(dependenciesOf(kWidgets, "schema", dndStyle).size() == 1);   // to this game "dnd5e.race" is just somebody's schema
}

TEST_CASE("the import review runs on a registry whose categories are not D&D's", "[package][architecture][import]") {
    class WidgetRegistry : public ImportRegistry {
    public:
        std::map<std::string, OrderedJson> records;
        const PackageCategories& categories() const override { return kWidgets; }
        std::optional<OrderedJson> load(const std::string& type, const std::string& id) const override {
            const auto it = records.find(type + ":" + id);
            if (it == records.end()) return std::nullopt;
            return it->second;
        }
        void saveAll(const std::vector<std::pair<std::string, OrderedJson>>& batch) override {
            for (const auto& [type, record] : batch) records[type + ":" + record.value("id", std::string())] = record;
        }
    };
    const auto text =
        pack(OrderedJson{{"gadgets", OrderedJson::array({gadget("g1")})}, {"widgets", OrderedJson::array({widget("w1", OrderedJson::array({"g1"}))})}});
    WidgetRegistry registry;
    ImportReview review(text, kKnown, registry, testsupport::copyIds());
    REQUIRE_FALSE(review.blocked());
    const auto result = review.confirm();
    CHECK(result.outcome == ImportReview::Outcome::Committed);
    CHECK(result.saved == 2);
    CHECK(registry.records.count("widget:w1") == 1);
    CHECK(registry.records.count("gadget:g1") == 1);
}

// ── MIG-001: the schema bundle is a kernel container; the ruleset's own schemas are handed to it ────────────────────────────────

namespace {

// the widget game's shipped schema, and the ids and namespaces it takes
SchemaBundleBuiltins widgetBuiltins() {
    SchemaBundleBuiltins b;
    b.reservedNamespaces = {"widgetlib."};
    b.reservedIds = {"widget", "gadget"};
    b.addSchemas = [](SchemaRegistry& schemas) -> Result<void> {
        auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"widgetlib.core","rulesetId":"widgetry","fields":[
            {"id":"id","kind":"text"},{"id":"name","kind":"text"}]})"));
        if (!parsed) return tl::unexpected<Error>(parsed.error());
        return schemas.add(std::move(*parsed));
    };
    return b;
}

OrderedJson schemaDoc(const std::string& id, const std::string& extraField = std::string()) {
    std::string fields = R"({"id":"id","kind":"text"},{"id":"name","kind":"text"})";
    if (!extraField.empty()) fields += "," + extraField;
    return OrderedJson::parse("{\"id\":\"" + id + "\",\"rulesetId\":\"widgetry\",\"fields\":[" + fields + "]}");
}

const RejectedSchema* rejection(const SchemaBundle& bundle, const std::string& id) { return bundle.rejectionOf(id); }

} // namespace

TEST_CASE("a schema bundle is built from the ruleset's own schemas and knows no other ruleset", "[schema][architecture]") {
    const auto bundle = SchemaBundle::build({schemaDoc("mine.crate")}, widgetBuiltins());
    CHECK(bundle->problem().empty());
    CHECK(bundle->schemas().find("widgetlib.core") != nullptr);   // the widget game's own
    CHECK(bundle->schemas().find("mine.crate") != nullptr);       // and a person's
    CHECK(bundle->schemas().find("dnd5e.class.v2") == nullptr);   // nothing of D&D is in it
    CHECK(bundle->schemas().find("dnd5e.race.v1") == nullptr);
    CHECK(bundle->mechanics().find("requirement_predicate", "ability_score_at_least") == nullptr);
}

TEST_CASE("the ids a bundle refuses are the ruleset's, not D&D's", "[schema][architecture]") {
    const auto bundle = SchemaBundle::build({schemaDoc("widget"), schemaDoc("widgetlib.extra"), schemaDoc("dnd5e.thing"), schemaDoc("grimoire.x"),
                                             schemaDoc("std.x"), schemaDoc("schema"), schemaDoc("class")},
                                            widgetBuiltins());
    REQUIRE(rejection(*bundle, "widget"));
    CHECK(rejection(*bundle, "widget")->reason.find("built-in content type") != std::string::npos);
    CHECK(rejection(*bundle, "widgetlib.extra"));            // the widget game's namespace
    CHECK(rejection(*bundle, "grimoire.x"));                 // the kernel's own
    CHECK(rejection(*bundle, "std.x"));
    CHECK(rejection(*bundle, "schema"));                     // the kernel's record type for a category
    CHECK_FALSE(rejection(*bundle, "dnd5e.thing"));          // to this ruleset "dnd5e." is anybody's
    CHECK_FALSE(rejection(*bundle, "class"));                // and "class" is no built-in type of it
    CHECK(bundle->isUserSchema("dnd5e.thing"));
}

TEST_CASE("the generic checks of an import build their bundle with the factory they are given", "[schema][architecture][package]") {
    int built = 0;
    const SchemaBundleFactory factory = [&](const std::vector<OrderedJson>& user) {
        ++built;
        return SchemaBundle::build(user, widgetBuiltins());
    };
    const std::string text = pack(
        OrderedJson::object(),
        OrderedJson{{"genericDefinitions",
                     OrderedJson::array({OrderedJson{{"type", "schema"}, {"id", "mine.crate"}, {"name", "Crate"}, {"record", schemaDoc("mine.crate")}}})}});
    const AppGenericChecks checks = appGenericChecks(text, {}, factory);
    CHECK(built == 1);
    REQUIRE(checks.bundle);
    CHECK(checks.bundle->schemas().find("mine.crate") != nullptr);
    CHECK(checks.described("mine.crate"));
    CHECK_FALSE(checks.described("dnd5e.race.v1"));
}

// ── MIG-021 (GOV-12): an export says what another app would lose ─────────────────────────────────────────────────────────────

TEST_CASE("an export of only built-in categories has nothing to warn about", "[package][interchange][mig021]") {
    CHECK(interchangeWarning(kWidgets, {{"widget", "w1"}, {"gadget", "g1"}}).empty());
    CHECK(interchangeWarning(kWidgets, {}).empty());
}

TEST_CASE("an export with custom categories names them and what happens to them elsewhere", "[package][interchange][mig021]") {
    const std::string warning = interchangeWarning(kWidgets, {{"widget", "w1"}, {"playbook", "p1"}, {"playbook", "p2"}, {"schema", "playbook"}});
    CHECK_FALSE(warning.empty());
    CHECK(mentions({warning}, "3 records"));          // two playbooks and the category's own definition
    CHECK(mentions({warning}, "playbook"));
    CHECK(mentions({warning}, "phone app"));
    CHECK(mentions({warning}, "Keep this copy"));
    // one record reads in the singular
    CHECK(mentions({interchangeWarning(kWidgets, {{"playbook", "p1"}})}, "1 record "));
}
