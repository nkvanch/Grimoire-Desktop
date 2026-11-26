// MIG-018 step 3 for D&D 5e (ADR-005, VER-001, VER-003): a pinned character is resolved against the exact revisions of the definitions it was pinned
// with, kept in an immutable store, and never silently against whatever is installed now. Updating a homebrew record or an SRD record does not change it.
#include "tests/TestSupport.h"
#include "core/io/CanonicalJson.h"
#include "core/io/Sha256.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/app/AppRulesets.h"
#include "core/state/RevisionStore.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::rulesets;

using namespace grimoire;

namespace {

OrderedJson packText(const char* file) { return OrderedJson::parse(testsupport::readFixture(file)); }

// the installed content: both SRD packs, optionally changed first (a pack that was updated)
ItemCatalog installed(const std::function<void(OrderedJson& pack51)>& update = nullptr) {
    ItemCatalog c;
    OrderedJson first = packText("packs/grimoire.srd.5.1.json");
    if (update) update(first);
    c.addPack(first);
    c.addPack(packText("packs/grimoire.srd.5.2.1.json"));
    return c;
}

OrderedJson* packRecord(OrderedJson& pack, const char* list, const char* id) {
    for (auto& r : pack["homebrew"][list]) {
        if (r.value("id", std::string()) == id) return &r;
    }
    return nullptr;
}

CharacterDocument fighter(const ItemCatalog& catalog) {
    CharacterSpec spec;
    spec.id = "pin";
    spec.name = "Pin";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(spec, testsupport::ids(), catalog, LevelRules());
    REQUIRE(made.character);
    return std::move(*made.character);
}

void carry(CharacterDocument& doc, const std::string& itemId) {
    doc.entity()["inventory"]["carried"].push_back(
        OrderedJson{{"id", "i_" + itemId}, {"itemId", itemId}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
}

OrderedJson blade(const char* name) { return OrderedJson{{"id", "hb_blade"}, {"name", name}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}}; }

std::string textOf(const OrderedJson& record) { return canonicalJson(record); }

DependencyLock pinNow(CharacterDocument& doc, const ItemCatalog& catalog, RevisionStore& store) {
    DependencyLock lock = currentLockFor(doc.entity(), catalog, rulesets(), dnd5eOperations(), 1, &store);
    attachLock(doc, lock);
    return lock;
}

} // namespace

// ── the catalog can take a pinned record in place ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("a pinned record is the one the catalog's own lookups find, whichever kind it is", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    const OrderedJson item = OrderedJson{{"id", "dagger"}, {"name", "Dagger, as it was"}, {"category", "weapon"}};
    const OrderedJson klass = OrderedJson{{"id", "fighter"}, {"name", "Fighter, as it was"}, {"hitDie", 10}};
    const OrderedJson race = OrderedJson{{"id", "human"}, {"name", "Human, as it was"}};
    const OrderedJson background = OrderedJson{{"id", "acolyte"}, {"name", "Acolyte, as it was"}};
    REQUIRE(catalog.find("dagger") != nullptr);
    REQUIRE(catalog.findClass("fighter") != nullptr);

    CHECK(catalog.pinRecord("item", "dnd5e-2014", "dagger", item));
    CHECK(catalog.pinRecord("class", "dnd5e-2014", "fighter", klass));
    CHECK(catalog.pinRecord("race", "dnd5e-2014", "human", race));
    CHECK(catalog.pinRecord("background", "dnd5e-2014", "acolyte", background));

    CHECK((*catalog.find("dagger"))["name"] == "Dagger, as it was");
    CHECK((*catalog.findClass("fighter"))["name"] == "Fighter, as it was");
    CHECK((*catalog.findRecord("race", "human"))["name"] == "Human, as it was");
    CHECK((*catalog.findRecord("background", "acolyte"))["name"] == "Acolyte, as it was");
    // and the lists that show the library agree with it
    bool listed = false;
    for (const OrderedJson* i : catalog.itemsFor("dnd5e-2014"))
        listed = listed || (i->value("id", std::string()) == "dagger" && (*i)["name"] == "Dagger, as it was");
    CHECK(listed);
    CHECK(catalog.isPinned("item", "dagger"));
    CHECK_FALSE(catalog.isPinned("item", "club"));
}

TEST_CASE("a pinned spell and feat replace the ones of the character's ruleset only", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    const OrderedJson* spell = catalog.findSpell("fireball", "dnd5e-2014");
    REQUIRE(spell != nullptr);
    OrderedJson old = *spell;
    old["name"] = "Fireball, as it was";
    CHECK(catalog.pinRecord("spell", "dnd5e-2014", "fireball", old));
    CHECK((*catalog.findSpell("fireball", "dnd5e-2014"))["name"] == "Fireball, as it was");
    // the other edition's fireball is untouched
    if (const OrderedJson* other = catalog.findSpell("fireball", "dnd5e-2024")) CHECK((*other)["name"] != "Fireball, as it was");
}

TEST_CASE("a pinned record the catalog no longer has is put back, and an unknown kind is refused", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    CHECK(catalog.find("hb_blade") == nullptr);
    CHECK(catalog.pinRecord("item", "dnd5e-2014", "hb_blade", blade("Blade")));
    REQUIRE(catalog.find("hb_blade") != nullptr);
    CHECK((*catalog.find("hb_blade"))["name"] == "Blade");
    CHECK_FALSE(catalog.pinRecord("starship", "dnd5e-2014", "x", OrderedJson::object()));
}

// ── what a character depends on ───────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the definitions a character depends on are the ones it names, and those they name in turn", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    OrderedJson klass = *catalog.findClass("fighter");
    klass["id"] = "hb_class";
    klass["startingEquipment"] = OrderedJson::array({"hb_blade"});   // a class names an item the character does not carry
    catalog.setHomebrew("class", klass);
    CharacterDocument doc = fighter(catalog);
    doc.entity()["identity"]["classes"][0]["classId"] = "hb_class";
    doc.entity()["features"].push_back(OrderedJson{{"id", "f_alert"}, {"name", "Alert"}, {"source", OrderedJson{{"kind", "feat"}, {"refId", "grappler"}}}});

    std::set<std::string> keys;
    for (const auto& d : definitionsOf(doc.entity(), catalog)) keys.insert(d.key());
    CHECK(keys.count("race:human") == 1);
    CHECK(keys.count("background:acolyte") == 1);
    CHECK(keys.count("class:hb_class") == 1);
    CHECK(keys.count("item:hb_blade") == 1);   // by the class, not carried
    CHECK(keys.count("feat:grappler") == 1);      // a feat the character took
}

TEST_CASE("a definition the catalog cannot find is not pinned, and is not an error", "[pinned-content][dnd5e][mig018]") {
    const ItemCatalog catalog = installed();
    CharacterDocument doc = fighter(catalog);
    carry(doc, "nothing_like_this");
    MemoryRevisionStore store;
    const auto revisions = definitionRevisions(doc.entity(), catalog, &store);
    CHECK(revisions.count("item:nothing_like_this") == 0);
    CHECK(revisions.count("class:fighter") == 1);
}

// ── the lock names them, and keeps them ───────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a lock names the exact revision of every definition the character uses, packs' and the person's own", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    const DependencyLock lock = pinNow(doc, catalog, store);

    REQUIRE(lock.definitions.count("item:hb_blade") == 1);
    CHECK(lock.definitions.at("item:hb_blade") == revisionKeyOf(textOf(blade("Blade"))));
    REQUIRE(lock.definitions.count("class:fighter") == 1);
    CHECK(lock.definitions.at("class:fighter") == revisionKeyOf(textOf(*catalog.findClass("fighter"))));
    // the homebrew fingerprints that were in `content` are the definitions now
    CHECK(lock.content.count("homebrew:item:hb_blade") == 0);
    CHECK(lock.content.count("pack:grimoire.srd.5.1") == 1);
}

TEST_CASE("pinning keeps the text of every revision it names, and each reads back verified", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    const DependencyLock lock = pinNow(doc, catalog, store);
    REQUIRE_FALSE(lock.definitions.empty());
    for (const auto& [key, revision] : lock.definitions) {
        INFO(key);
        const RevisionLookup got = store.get(revision);
        CHECK(got.status == RevisionStatus::Found);
    }
    CHECK(store.get(lock.definitions.at("item:hb_blade")).text == textOf(blade("Blade")));
}

TEST_CASE("a lock written before definitions were named still reports an edited homebrew record once", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    DependencyLock lock = currentLockFor(doc.entity(), catalog, rulesets(), dnd5eOperations(), 1);
    lock.definitions.clear();
    lock.content["homebrew:item:hb_blade"] = "sha256:" + sha256Hex(textOf(blade("Blade")));   // how steps 1 and 2 wrote it
    attachLock(doc, lock);
    CHECK(lockReport(doc.entity(), catalog, rulesets(), dnd5eOperations()).empty());

    catalog.setHomebrew("item", blade("Blade, sharpened"));
    const auto report = lockReport(doc.entity(), catalog, rulesets(), dnd5eOperations());
    REQUIRE(report.size() == 1);
    CHECK(report[0].kind == LockMismatchKind::ContentChanged);
    CHECK(report[0].key == "item:hb_blade");
}

// ── resolving a pinned character ──────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a character that is not pinned is resolved against what is installed, and nothing is said", "[pinned-content][dnd5e][mig018]") {
    const ItemCatalog catalog = installed();
    const CharacterDocument doc = fighter(catalog);
    MemoryRevisionStore store;
    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    CHECK_FALSE(resolution.pinned);
    CHECK(resolution.records.empty());
    CHECK(resolution.issues.empty());
}

TEST_CASE("a pinned character whose content has not changed needs nothing laid over the catalog", "[pinned-content][dnd5e][mig018]") {
    const ItemCatalog catalog = installed();
    CharacterDocument doc = fighter(catalog);
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);
    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    CHECK(resolution.pinned);
    CHECK(resolution.records.empty());
    CHECK(resolution.issues.empty());
}

TEST_CASE("editing a homebrew record after pinning does not change what the pinned character is resolved with", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);

    catalog.setHomebrew("item", blade("Blade, sharpened"));   // the person edits it later
    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    REQUIRE(resolution.records.size() == 1);
    CHECK(resolution.issues.empty());

    ItemCatalog resolved = catalog;   // what the open character sees
    applyPinnedContent(resolved, "dnd5e-2014", resolution);
    CHECK((*resolved.find("hb_blade"))["name"] == "Blade");
    CHECK((*catalog.find("hb_blade"))["name"] == "Blade, sharpened");   // the library has the new one
    // the sheet's own data is untouched by any of this
    CHECK(doc.entity()["inventory"]["carried"][0]["itemId"] == "hb_blade");
}

TEST_CASE("updating an SRD record after pinning does not change what the pinned character is resolved with", "[pinned-content][dnd5e][mig018]") {
    const ItemCatalog before = installed();
    CharacterDocument doc = fighter(before);
    MemoryRevisionStore store;
    pinNow(doc, before, store);
    const std::string oldName = (*before.findClass("fighter"))["name"].get<std::string>();

    // the pack is updated: same ids, changed records
    const ItemCatalog updated = installed([](OrderedJson& pack) {
        packRecord(pack, "classes", "fighter")->operator[]("name") = "Fighter, second printing";
        packRecord(pack, "races", "human")->operator[]("name") = "Human, second printing";
    });
    REQUIRE((*updated.findClass("fighter"))["name"] == "Fighter, second printing");

    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), updated, store);
    CHECK(resolution.issues.empty());
    ItemCatalog resolved = updated;
    applyPinnedContent(resolved, "dnd5e-2014", resolution);
    CHECK((*resolved.findClass("fighter"))["name"] == oldName);
    CHECK((*resolved.findRecord("race", "human"))["name"] != "Human, second printing");
    CHECK((*updated.findClass("fighter"))["name"] == "Fighter, second printing");   // the installed content is what it is
}

TEST_CASE("a character pinned to a homebrew record that has since been deleted still resolves it", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);

    catalog.removeHomebrew("item", "hb_blade");
    ItemCatalog resolved = catalog;
    applyPinnedContent(resolved, "dnd5e-2014", resolvePinnedContent(doc.entity(), catalog, store));
    REQUIRE(resolved.find("hb_blade") != nullptr);
    CHECK((*resolved.find("hb_blade"))["name"] == "Blade");
}

TEST_CASE("resolving never changes the character or the store", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);
    catalog.setHomebrew("item", blade("Blade, sharpened"));
    const std::string before = doc.serialize();
    const size_t kept = store.size();
    (void)resolvePinnedContent(doc.entity(), catalog, store);
    CHECK(doc.serialize() == before);
    CHECK(store.size() == kept);
}

// ── missing revisions, invalid hashes, incomplete locks ───────────────────────────────────────────────────────────────────────────

TEST_CASE("a revision that is not kept is reported, and the definition is used as installed, said plainly", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);
    catalog.setHomebrew("item", blade("Blade, sharpened"));

    const MemoryRevisionStore empty;   // the archive was lost
    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, empty);
    CHECK(resolution.records.empty());   // not laid over: nothing exact to lay
    REQUIRE(resolution.issues.size() == 1);
    CHECK(resolution.issues[0].kind == ResolutionIssueKind::RevisionMissing);
    CHECK(resolution.issues[0].key == "item:hb_blade");
    CHECK(resolution.issues[0].message.find("item:hb_blade") != std::string::npos);
    CHECK(resolution.issues[0].message.find("installed") != std::string::npos);   // says what is used instead
}

TEST_CASE("a revision whose text does not match its hash is refused, not used", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    const DependencyLock lock = pinNow(doc, catalog, store);
    store.corruptForTest(lock.definitions.at("item:hb_blade"), textOf(blade("Blade, tampered")));
    catalog.setHomebrew("item", blade("Blade, sharpened"));

    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    CHECK(resolution.records.empty());
    REQUIRE(resolution.issues.size() == 1);
    CHECK(resolution.issues[0].kind == ResolutionIssueKind::RevisionInvalid);
    ItemCatalog resolved = catalog;
    applyPinnedContent(resolved, "dnd5e-2014", resolution);
    CHECK((*resolved.find("hb_blade"))["name"] != "Blade, tampered");
}

TEST_CASE("a lock that names a malformed revision key is reported as invalid", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    DependencyLock lock = pinNow(doc, catalog, store);
    lock.definitions["item:hb_blade"] = "sha256:short";
    attachLock(doc, lock);
    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    REQUIRE(resolution.issues.size() == 1);
    CHECK(resolution.issues[0].kind == ResolutionIssueKind::RevisionInvalid);
}

TEST_CASE("a definition the lock does not name is reported as not pinned, and resolved as installed", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);   // pinned before the character took the blade
    carry(doc, "hb_blade");

    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    CHECK(resolution.records.empty());
    REQUIRE(resolution.issues.size() == 1);
    CHECK(resolution.issues[0].kind == ResolutionIssueKind::NotPinned);
    CHECK(resolution.issues[0].key == "item:hb_blade");
}

TEST_CASE("a lock from before definitions were named leaves every reference not pinned, one notice for all", "[pinned-content][dnd5e][mig018]") {
    const ItemCatalog catalog = installed();
    CharacterDocument doc = fighter(catalog);
    DependencyLock lock = currentLockFor(doc.entity(), catalog, rulesets(), dnd5eOperations(), 1);
    lock.definitions.clear();
    attachLock(doc, lock);
    MemoryRevisionStore store;
    const PinnedResolution resolution = resolvePinnedContent(doc.entity(), catalog, store);
    CHECK(resolution.pinned);
    CHECK(resolution.records.empty());
    CHECK_FALSE(resolution.issues.empty());
    for (const auto& i : resolution.issues) CHECK(i.kind == ResolutionIssueKind::NotPinned);
}

// ── a pinned character stays complete as it takes on content ──────────────────────────────────────────────────────────────────────

TEST_CASE("content a pinned character takes on is added to its lock, and nothing already in it is rewritten", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    MemoryRevisionStore store;
    const DependencyLock first = pinNow(doc, catalog, store);
    REQUIRE(first.definitions.count("item:hb_blade") == 0);

    carry(doc, "hb_blade");
    catalog.setHomebrew("item", blade("Blade, sharpened"));   // while the character was away
    ItemCatalog laterCatalog = catalog;
    REQUIRE(laterCatalog.pinRecord("class", "dnd5e-2014", "fighter", OrderedJson{{"id", "fighter"}, {"name", "Not what it was pinned to"}}));

    const int added = extendLockDefinitions(doc, laterCatalog, store);
    CHECK(added == 1);
    const DependencyLock second = *pinnedLockOf(doc.entity());
    CHECK(second.definitions.at("item:hb_blade") == revisionKeyOf(textOf(blade("Blade, sharpened"))));
    // what was pinned stays what it was pinned to, even though the catalog it was offered now says otherwise
    CHECK(second.definitions.at("class:fighter") == first.definitions.at("class:fighter"));
    CHECK(second.lockedAt == first.lockedAt);
    CHECK(second.operations == first.operations);
    CHECK(store.get(second.definitions.at("item:hb_blade")).status == RevisionStatus::Found);
}

TEST_CASE("a character that is not pinned is not pinned by taking on content", "[pinned-content][dnd5e][mig018]") {
    const ItemCatalog catalog = installed();
    CharacterDocument doc = fighter(catalog);
    MemoryRevisionStore store;
    CHECK(extendLockDefinitions(doc, catalog, store) == 0);
    CHECK_FALSE(doc.entity().contains("pins"));
    CHECK(store.size() == 0);
}

TEST_CASE("pinning again is the person's decision and replaces the definitions with what is installed", "[pinned-content][dnd5e][mig018]") {
    ItemCatalog catalog = installed();
    catalog.setHomebrew("item", blade("Blade"));
    CharacterDocument doc = fighter(catalog);
    carry(doc, "hb_blade");
    MemoryRevisionStore store;
    pinNow(doc, catalog, store);
    catalog.setHomebrew("item", blade("Blade, sharpened"));
    const DependencyLock again = pinNow(doc, catalog, store);
    CHECK(again.definitions.at("item:hb_blade") == revisionKeyOf(textOf(blade("Blade, sharpened"))));
    // the earlier revision is still kept
    CHECK(store.get(revisionKeyOf(textOf(blade("Blade")))).status == RevisionStatus::Found);
    CHECK(resolvePinnedContent(doc.entity(), catalog, store).records.empty());
}
