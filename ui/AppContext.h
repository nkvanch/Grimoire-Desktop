#pragma once

#include <QString>
#include <QUrl>

class QQmlApplicationEngine;

// The values the window's QML reads from its host: the character to open at startup and the debug switches taken from the
// environment (see the comments in AppContext.cpp). main() and the application tests set up the engine through this, so a test
// starts the same window the person gets. `page` replaces GRIMOIRE_DEBUG_PAGE when it is not empty (it picks the page shown first).
// A GRIMOIRE_DEBUG_* switch from the environment. They drive the window for screenshots (open a dialog, import a pack unasked,
// open a room at startup), so the program as built for people reads none of them: this gives nothing unless the build was
// configured with -DGRIMOIRE_DEBUG_HOOKS=ON. Every read of such a switch goes through here.
QString debugEnv(const char* name);

void installAppContext(QQmlApplicationEngine& engine, const QUrl& startupCharacter, const QString& page = QString());
