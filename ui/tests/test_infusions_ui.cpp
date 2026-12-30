// A character whose class infuses items, in the real window (backlog 2/01, 2/02 and 2/13): the pick at a level, the Infusions list with what each one
// does, putting one on an item and taking it off, swapping, and forgetting one that is on an item. The class and the infusions are invented.
#include "ui/tests/AppHarness.h"
#include "ui/tests/UiSupport.h"
#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>

using namespace apptest;
using namespace grimoire;

namespace {

const QString kFixtures = QStringLiteral(GRIMOIRE_FIXTURES_DIR) + "/synthetic/";

QUrl gearwright(const QString& name) {
    static const bool installed = [] {
        QFile in(kFixtures + "infusion-test-pack.json");
        REQUIRE(in.open(QIODevice::ReadOnly));
        ContentService::instance().catalog().addPack(OrderedJson::parse(in.readAll().toStdString()));
        return true;
    }();
    REQUIRE(installed);
    return QUrl::fromLocalFile(kFixtures + (name.startsWith("own-") ? QString() : QStringLiteral("infusion-")) + name + ".json");
}

QVariantMap known(const CharacterViewModel& vm, const QString& id) {
    for (const QVariant& k : vm.bag()->infusions()["known"].toList())
        if (k.toMap()["id"].toString() == id) return k.toMap();
    return {};
}

QVariantMap copyOf(const CharacterViewModel& vm, const QString& instanceId) {
    for (const QVariant& r : vm.bag()->inventory())
        if (r.toMap()["instanceId"].toString() == instanceId) return r.toMap();
    return {};
}

QVariantMap attackOf(const CharacterViewModel& vm, const QString& name) {
    for (const QVariant& a : vm.attacks())
        if (a.toMap()["name"].toString().startsWith(name)) return a.toMap();
    return {};
}

void set(QQuickItem* page, const char* key, const QVariant& value) {
    REQUIRE(QMetaObject::invokeMethod(page, "setField", Q_ARG(QVariant, QString::fromLatin1(key)), Q_ARG(QVariant, value)));
}

QVariantMap effectOf(QQuickItem* page, const QVariantMap& changes) {
    QVariantMap trait = page->property("draft").value<QJSValue>().toVariant().toMap()["trait"].toMap();
    if (trait.isEmpty()) trait = page->property("draft").toMap()["trait"].toMap();
    for (auto it = changes.begin(); it != changes.end(); ++it) trait[it.key()] = it.value();
    return trait;
}

void forget(const char* type, const char* id) {
    ContentService::instance().library()->remove(type, id);
    ContentService::instance().reloadHomebrew();
}

} // namespace

TEST_CASE("the infusions of a level are picked from a list that says what each one does", "[app][infusions]") {
    App app(gearwright("choose"));
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->progression()->pendingChoices().size() == 1);
    CHECK(vm->progression()->pendingChoices()[0].toMap()["mode"].toString() == "infusion");
    vm->progression()->resolvePending("ch_infusions", "infusion", {"keen_edge", "told_only"}, {});
    CHECK(vm->progression()->pendingChoices().isEmpty());
    pump(200);
    CHECK(app.text("infusionsTitle") == "Infusions (0/2 on items)");
    CHECK(app.wait("infusion_keen_edge") != nullptr);
    CHECK(app.wait("infusion_told_only") != nullptr);
    CHECK(known(*vm, "keen_edge")["description"].toString() == "Keen Edge, in words.");
}

TEST_CASE("an infusion is put on an item, named on it, and taken off again", "[app][infusions]") {
    App app(gearwright("weapon"));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait("infusionPut_keen_edge"));
    app.wait("infuseTarget_i-b");
    CHECK_FALSE(app.shown("infuseOthers"));   // all there is are weapons, what this one goes on
    CHECK(vm->bag()->fittingItems("weapon").size() == 3);
    app.click(app.wait("infuseTarget_i-b"));
    app.click(app.wait("infuseConfirm"));
    pump(300);
    CHECK_FALSE(app.shown("infuseConfirm"));
    CHECK(known(*vm, "keen_edge")["place"].toString() == "Longsword");
    CHECK(copyOf(*vm, "i-b")["infusion"].toString() == "Keen Edge");
    CHECK(copyOf(*vm, "i-a")["infusion"].toString().isEmpty());
    CHECK(app.text("infusionsTitle") == "Infusions (1/2 on items)");

    app.click(app.wait("infusionTakeOff_keen_edge"));
    pump(200);
    CHECK(copyOf(*vm, "i-b")["infusion"].toString().isEmpty());
}

TEST_CASE("an infusion for another kind of item offers what there is apart, and says so", "[app][infusions][audit]") {
    App app(gearwright("weapon"));
    viewModelOf(app)->bag()->learnInfusion("plated_seams");
    app.click(app.wait("infusionPut_plated_seams"));
    app.wait("infuseTarget_i-b");
    CHECK(app.shown("infuseOthers"));
    CHECK(app.text("infuseNoneFits") == "Nothing you own is the kind it goes on: armor or shield.");
    app.click("infuseTarget_i-b");   // it can still be put on one
    app.click(app.wait("infuseConfirm"));
    pump(300);
    CHECK(copyOf(*viewModelOf(app), "i-b")["infusion"].toString() == "Plated Seams");
}

TEST_CASE("forgetting an infusion that is on an item says so, and takes it off", "[app][infusions]") {
    App app(gearwright("forget-comes-off-then-learn"));
    CharacterViewModel* vm = viewModelOf(app);
    vm->bag()->infuseItem("i-a", "keen_edge", "");
    pump(200);
    app.click(app.wait("infusionForget_keen_edge"));
    CHECK(app.text("askQuestion") == "Forget Keen Edge? It is on your Longsword now, and comes off it.");
    app.click(app.wait("askGo"));
    pump(300);
    CHECK(known(*vm, "keen_edge").isEmpty());
    CHECK(copyOf(*vm, "i-a")["infusion"].toString().isEmpty());

    // the place it leaves is filled without a question
    app.click(app.wait("infusionLearn"));
    app.click(app.wait("infusionOption_plated_seams"));
    app.click(app.wait("infusionPickConfirm"));
    pump(300);
    CHECK_FALSE(known(*vm, "plated_seams").isEmpty());
}

TEST_CASE("learning more infusions than the class teaches asks first; a swap does not", "[app][infusions]") {
    App app(gearwright("learn-past-the-number"));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait("infusionLearn"));
    app.click(app.wait("infusionOption_plated_seams"));
    app.click(app.wait("infusionPickConfirm"));
    pump(200);
    CHECK(app.text("askQuestion") == "Learn one more? Your levels teach 2 infusions and you know 2.");
    CHECK(known(*vm, "plated_seams").isEmpty());
    app.click(app.wait("askKeep"));
    pump(200);

    app.click(app.wait("infusionSwap_told_only"));
    app.click(app.wait("infusionOption_plated_seams"));
    app.click(app.wait("infusionPickConfirm"));
    pump(300);
    CHECK_FALSE(known(*vm, "plated_seams").isEmpty());
    CHECK(known(*vm, "told_only").isEmpty());
}

TEST_CASE("a class that infuses nothing shows no infusions", "[app][infusions]") {
    App app(QUrl::fromLocalFile(kFixtures + "../characters/TEST-Wizard-5.json"));
    REQUIRE(viewModelOf(app) != nullptr);
    CHECK_FALSE(viewModelOf(app)->bag()->infusions()["shown"].toBool());
    CHECK_FALSE(app.shown("infusionsTitle"));
}

// ── infusions and class options of one's own, made from the place they were wanted (backlog 2/02, 2026-12-28) ──

TEST_CASE("an infusion made from the sheet is learned, put on a weapon, and counts in that weapon's attack", "[app][infusions][homebrew-trip][options]") {
    App app(gearwright("own-option-pick"));
    CharacterViewModel* vm = viewModelOf(app);
    const int before = attackOf(*vm, "Longsword")["bonus"].toString().toInt();
    app.click(app.wait("infusionLearn"));
    app.click(app.wait("infusionCreate"));
    QQuickItem* page = app.wait("homebrewPage");
    CHECK(app.wait("returnBanner") != nullptr);
    set(page, "name", "Biting Haft");
    page->setProperty("activeStep", 1);
    pump(200);
    app.clickIn("optionItemType", "Weapon");
    page->setProperty("activeStep", 2);
    pump(200);
    CHECK(app.findText("Only words: it changes no numbers on the sheet.") != nullptr);
    set(page, "trait", effectOf(page, {{"effectKind", "stat_bonus"}, {"statTarget", "this_weapon"}, {"statAmount", "1"}}));
    pump(500);
    CHECK(app.findText("This weapon's attack and damage") != nullptr);
    app.clickText("Save to homebrew");
    pump(600);

    CHECK_FALSE(app.shown("returnBanner"));   // back on the sheet
    vm->bag()->learnInfusion("biting_haft");
    vm->bag()->infuseItem("i-a", "biting_haft", "");
    CHECK(attackOf(*vm, "Longsword")["bonus"].toString().toInt() == before + 1);
    vm->bag()->takeInfusionOff("i-a");
    CHECK(attackOf(*vm, "Longsword")["bonus"].toString().toInt() == before);
    forget(kInfusionRecord, "biting_haft");
}

TEST_CASE("an option made from a class's list is in that list when the choice opens again", "[app][choices][homebrew-trip][options]") {
    App app(gearwright("own-option-pick"));
    CharacterViewModel* vm = viewModelOf(app);
    app.click(app.wait("chooseWaiting_ch_style"));
    pump(400);
    app.click(app.wait("createOwnOption"));
    QQuickItem* page = app.wait("homebrewPage");
    set(page, "name", "Low Guard");
    page->setProperty("activeStep", 1);
    pump(200);
    CHECK(app.wait("optionLists")->property("value").toList().size() == 1);   // the fighter's styles, picked already
    set(page, "trait", effectOf(page, {{"effectKind", "ac_bonus"}, {"acBonusAmount", "1"}}));
    pump(500);
    app.clickText("Save to homebrew");
    pump(600);

    app.wait("choiceOptions");
    const int ac = vm->armorClass();
    app.clickIn("choiceOptions", "Low Guard");
    pump(200);
    if (!vm->progression()->pendingChoices().isEmpty()) vm->progression()->resolvePending("ch_style", "pool", {"option_low_guard"}, {});
    CHECK(vm->progression()->pendingChoices().isEmpty());
    CHECK(vm->armorClass() == ac + 1);
    forget(kOptionRecord, "low_guard");   // the character keeps what it picked
    CHECK(vm->armorClass() == ac + 1);
}
