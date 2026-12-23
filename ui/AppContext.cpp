#include "ui/AppContext.h"
#include "ui/AppSettings.h"

#include <QQmlApplicationEngine>
#include <QQmlContext>

#ifndef GRIMOIRE_VERSION
#define GRIMOIRE_VERSION "0.0.0"   // a target the build gives no version to
#endif

QString debugEnv(const char* name) {
#ifdef GRIMOIRE_DEBUG_HOOKS
    return qEnvironmentVariable(name);
#else
    Q_UNUSED(name);
    return {};
#endif
}

void installAppContext(QQmlApplicationEngine& engine, const QUrl& startupCharacter, const QString& page) {
    engine.rootContext()->setContextProperty("appVersion", QStringLiteral(GRIMOIRE_VERSION));
    engine.rootContext()->setContextProperty("appSettings", new AppSettings(&engine));
    engine.rootContext()->setContextProperty("startupCharacter", startupCharacter);
    engine.rootContext()->setContextProperty("debugOpenHp", !debugEnv("GRIMOIRE_DEBUG_OPEN_HP").isEmpty());
    // which dialog to open for a screenshot: "level", or "choice:<index of the pending choice>"
    engine.rootContext()->setContextProperty("debugOpen", debugEnv("GRIMOIRE_DEBUG_OPEN"));
    // for screenshots of the homebrew page: GRIMOIRE_DEBUG_PAGE=homebrew, GRIMOIRE_DEBUG_NEW=feat|spell|item
    engine.rootContext()->setContextProperty("debugPage", page.isEmpty() ? debugEnv("GRIMOIRE_DEBUG_PAGE") : page);
    engine.rootContext()->setContextProperty("debugNew", debugEnv("GRIMOIRE_DEBUG_NEW"));
    // GRIMOIRE_DEBUG_POOL=1 with GRIMOIRE_DEBUG_NEW=feat opens the new feat with a feature pool already written
    engine.rootContext()->setContextProperty("debugPool", !debugEnv("GRIMOIRE_DEBUG_POOL").isEmpty());
    // GRIMOIRE_DEBUG_IMAGE=<picture file> with GRIMOIRE_DEBUG_NEW=item opens the new item with that picture chosen
    engine.rootContext()->setContextProperty("debugImage", debugEnv("GRIMOIRE_DEBUG_IMAGE"));
    // GRIMOIRE_DEBUG_IMPORT="<pack>" or "<first pack>;<pack>" (the first is imported straight away) opens the import review of the last
    engine.rootContext()->setContextProperty("debugImport", debugEnv("GRIMOIRE_DEBUG_IMPORT"));
    // GRIMOIRE_DEBUG_THEME="light|dark" draws in that theme, whatever Settings says
    engine.rootContext()->setContextProperty("debugTheme", debugEnv("GRIMOIRE_DEBUG_THEME"));
    // GRIMOIRE_DEBUG_PAGE=library with GRIMOIRE_DEBUG_LIBRARY="<category>:<search>"
    // GRIMOIRE_DEBUG_PALETTE="<search>" opens the quick search with that typed
    engine.rootContext()->setContextProperty("debugPalette", debugEnv("GRIMOIRE_DEBUG_PALETTE"));
    engine.rootContext()->setContextProperty("debugLibrary", debugEnv("GRIMOIRE_DEBUG_LIBRARY"));
}
