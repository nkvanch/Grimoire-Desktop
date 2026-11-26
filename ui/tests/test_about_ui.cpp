// The About page (Task 1 of the phone-parity plan): the SRD content this app bundles is licensed under CC-BY-4.0, which requires an attribution. The phone app
// shows it on its About page; the desktop showed it nowhere.
#include "ui/tests/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <QQmlContext>

#include <functional>

using namespace apptest;

namespace {

// every showing item with this objectName, in the order they are found
std::vector<QQuickItem*> named(App& app, const QString& name) {
    std::vector<QQuickItem*> out;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == name && item->isVisible()) out.push_back(item);
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return out;
}

} // namespace

TEST_CASE("the About page carries the SRD 5.1 and 5.2.1 attribution the licence requires", "[app][about]") {
    App app(QUrl(), QStringLiteral("about"));
    app.wait(QStringLiteral("aboutPage"));
    QString all;
    for (QQuickItem* item : named(app, QStringLiteral("srdAttribution"))) {
        CHECK(item->property("textFormat").toInt() == 0);   // Text.PlainText: shown as written
        all += item->property("text").toString() + QStringLiteral("\n");
    }
    CHECK(all.contains(QStringLiteral("System Reference Document 5.1 (\"SRD 5.1\") by Wizards of the Coast LLC")));
    CHECK(all.contains(QStringLiteral("https://dnd.wizards.com/resources/systems-reference-document")));
    CHECK(all.contains(QStringLiteral("System Reference Document 5.2.1 (\"SRD 5.2.1\") by Wizards of the Coast LLC")));
    CHECK(all.contains(QStringLiteral("https://www.dndbeyond.com/srd")));
    CHECK(all.count(QStringLiteral("https://creativecommons.org/licenses/by/4.0/legalcode")) >= 2);   // once for each document

    // and which version of the app this is
    const QString version = app.engine.rootContext()->contextProperty(QStringLiteral("appVersion")).toString();
    REQUIRE_FALSE(version.isEmpty());
    CHECK(app.wait(QStringLiteral("aboutVersion"))->property("text").toString().contains(version));
}
