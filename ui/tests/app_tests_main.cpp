// The application tests start the real window (Main.qml and everything under it) in an offscreen platform and drive it the way a
// person does. Nothing here may touch the person's own data, so every store the program opens is a throwaway.
#include <catch2/catch_session.hpp>

#include <QFontDatabase>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QSettings>
#include <QTemporaryDir>

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("GRIMOIRE_HOMEBREW_DB", ":memory:");
    qputenv("GRIMOIRE_CHARACTER_DB", ":memory:");
    static QTemporaryDir deleted;
    qputenv("GRIMOIRE_DELETED_DIR", deleted.path().toUtf8());
    static QTemporaryDir noPacks;
    qputenv("GRIMOIRE_PACKS_DIR", noPacks.path().toUtf8());
    qputenv("GRIMOIRE_CAMPAIGNS_FILE", ":memory:");
    qputenv("GRIMOIRE_RECEIVED_PREPS_FILE", ":memory:");   // session preps this app received (decision 3): kept nowhere
    // the builder's draft and the fight tracker are kept in files: in a folder that goes away, so one run leaves nothing for the next
    static QTemporaryDir kept;
    qputenv("GRIMOIRE_BUILDER_DRAFT_FILE", (kept.path() + QStringLiteral("/builder-draft.json")).toUtf8());
    qputenv("GRIMOIRE_ENCOUNTER_FILE", (kept.path() + QStringLiteral("/encounter.json")).toUtf8());
    static QTemporaryDir settingsDir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    // the welcome (D5) is for a first launch: marked as seen, so it does not cover every window; test_welcome_ui.cpp clears it
    QSettings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire")).setValue(QStringLiteral("onboarding/done"), true);

    QGuiApplication app(argc, argv);
    app.setApplicationName("GrimoireAppTests");
    app.setOrganizationName("Grimoire");
    for (const char* face : {"IBMPlexMono-Regular", "IBMPlexMono-Medium", "IBMPlexSans-Regular", "IBMPlexSans-Medium", "IBMPlexSans-SemiBold",
                             "Newsreader-Medium", "Newsreader-SemiBold"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/qt/qml/Grimoire/fonts/%1.ttf").arg(face));
    QQuickStyle::setStyle("Basic");
    return Catch::Session().run(argc, argv);
}
