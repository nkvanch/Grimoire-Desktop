// The view-model tests: the view models, the services and the library, without a window. Nothing here may touch the person's own data, so every
// store the program opens is a throwaway.
#include <catch2/catch_session.hpp>

#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>

int main(int argc, char** argv) {
    // a throwaway library and character store: this must never touch the person's own
    qputenv("GRIMOIRE_HOMEBREW_DB", ":memory:");
    qputenv("GRIMOIRE_CHARACTER_DB", ":memory:");
    // deleted characters are copied here, not into the person's own folder
    static QTemporaryDir deleted;
    qputenv("GRIMOIRE_DELETED_DIR", deleted.path().toUtf8());
    // and only the packs that ship: the person's own folder of packs is not read
    static QTemporaryDir noPacks;
    qputenv("GRIMOIRE_PACKS_DIR", noPacks.path().toUtf8());
    // a throwaway campaign book too (G23's CampaignViewModel tests): this must never touch the person's own
    qputenv("GRIMOIRE_CAMPAIGNS_FILE", ":memory:");
    qputenv("GRIMOIRE_RECEIVED_PREPS_FILE", ":memory:");   // session preps this app received (decision 3): kept nowhere
    // the builder's draft and the fight tracker are kept in files: in a folder that goes away, so one run leaves nothing for the next
    static QTemporaryDir kept;
    qputenv("GRIMOIRE_BUILDER_DRAFT_FILE", (kept.path() + QStringLiteral("/builder-draft.json")).toUtf8());
    qputenv("GRIMOIRE_ENCOUNTER_FILE", (kept.path() + QStringLiteral("/encounter.json")).toUtf8());
    // QSettings-backed device preferences (hpMode, G16's favorites) get their own throwaway file here too --
    // this must never touch the person's own registry/settings
    static QTemporaryDir settingsDir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDir.path());
    QCoreApplication app(argc, argv);
    app.setApplicationName("GrimoireUiTests");
    app.setOrganizationName("Grimoire");   // QSettings() opens <organization>/<application> in the folder above
    return Catch::Session().run(argc, argv);
}
