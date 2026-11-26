// The welcome on first launch (phone-parity wave 3, D5; the phone's app/onboarding.tsx): three screens, and a sample character built by the engine.
// The app-test main marks the welcome as seen; each case here clears that and puts it back.
#include "ui/tests/AppHarness.h"
#include "ui/tests/EnvFor.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QSettings>
#include <QTemporaryDir>

using namespace apptest;

namespace {

void setWelcomeDone(bool done) {
    QSettings settings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
    if (done) settings.setValue(QStringLiteral("onboarding/done"), true);
    else settings.remove(QStringLiteral("onboarding/done"));
    settings.sync();
}
// marked as seen again when the case ends, however it ends: left unseen, the welcome would cover the window of every later case
struct WelcomeSeenAfter {
    ~WelcomeSeenAfter() { setWelcomeDone(true); }
};
bool welcomeDone() { return QSettings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire")).value(QStringLiteral("onboarding/done")).toBool(); }

CharacterViewModel* sheetModel(App& app) {
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    auto* vm = qobject_cast<CharacterViewModel*>(sheet->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

} // namespace

TEST_CASE("the welcome offers the sample character and opens it", "[app][welcome]") {
    const WelcomeSeenAfter seenAfter;
    setWelcomeDone(false);
    {
        App app;
        QQuickItem* welcome = app.wait(QStringLiteral("welcomeTitle"));
        CHECK(welcome->property("text").toString() == QStringLiteral("Welcome to Grimoire"));
        app.click(QStringLiteral("welcomeNext"));
        app.click(QStringLiteral("welcomeNext"));
        app.click(app.wait(QStringLiteral("welcomeSample")));
        waitFor([&] { return sheetModel(app)->name() == QStringLiteral("Aria Stonewall"); });
        CHECK(sheetModel(app)->name() == QStringLiteral("Aria Stonewall"));
        CHECK_FALSE(app.shown(QStringLiteral("welcomeTitle")));
        CHECK(welcomeDone());
    }
}

TEST_CASE("skipping the welcome does not show it again", "[app][welcome]") {
    const WelcomeSeenAfter seenAfter;
    setWelcomeDone(false);
    {
        App app;
        app.click(app.wait(QStringLiteral("welcomeSkip")));
        pump(300);
        CHECK_FALSE(app.shown(QStringLiteral("welcomeTitle")));
    }
    {
        App again;
        pump(300);
        CHECK_FALSE(again.shown(QStringLiteral("welcomeTitle")));
    }
}

TEST_CASE("the welcome is not shown to someone who already has characters", "[app][welcome]") {
    const WelcomeSeenAfter seenAfter;
    QTemporaryDir dir;
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", (dir.path() + QStringLiteral("/characters.db")).toUtf8());
    {
        App first;   // the welcome is marked as seen here: make a character the ordinary way
        REQUIRE(sheetModel(first)->createSampleCharacter().isEmpty());
    }
    setWelcomeDone(false);   // someone who used the app before there was a welcome
    {
        App app;
        pump(400);
        CHECK_FALSE(app.shown(QStringLiteral("welcomeTitle")));
    }
}
