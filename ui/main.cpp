#include "ui/AppContext.h"
#include "ui/CharacterViewModel.h"
#include "ui/LiveSession.h"
#include "ui/OneCopy.h"
#include "ui/WheelScroll.h"

#include <QCommandLineParser>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QWheelEvent>
#include <QUrl>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(GRIMOIRE_DATA_NAME);
    app.setOrganizationName("Grimoire");
    // the typefaces that ship with the program; the design falls back to the system ones when a face is missing
    for (const char* face : {"GrimoireText-Regular", "GrimoireText-Medium", "GrimoireText-SemiBold", "GrimoireText-Bold", "GrimoireDisplay-SemiBold"})
        QFontDatabase::addApplicationFont(QStringLiteral(":/qt/qml/Grimoire/fonts/%1.ttf").arg(face));
    app.setFont(QFont(QStringLiteral("Grimoire Text")));   // for a control that names no font of its own
    QQuickStyle::setStyle("Basic");   // the look is ours (Theme.qml); the Basic style gives controls no platform chrome to fight

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addPositionalArgument("character", "A Grimoire character file to open.", "[character.json]");
    QCommandLineOption screenshot("screenshot", "Render the window to a PNG file and exit.", "file");
    parser.addOption(screenshot);
    parser.process(app);

    const QStringList positional = parser.positionalArguments();
    const QString characterFile = positional.isEmpty() ? QString() : QFileInfo(positional.first()).absoluteFilePath();
    const QString campaigns = LiveSession::campaignsPath();
    OneCopy copy(campaigns.isEmpty() ? QString() : campaigns + QStringLiteral(".lock"));
    if (!copy.isFirst()) return copy.askFirst(characterFile) ? 0 : 1;

    QQmlApplicationEngine engine;
    installAppContext(engine, characterFile.isEmpty() ? QUrl() : QUrl::fromLocalFile(characterFile));
    QObject::connect(&copy, &OneCopy::asked, &engine, [&engine](const QString& file) {
        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
        if (!window) return;
        if (window->visibility() == QWindow::Minimized) window->showNormal();
        window->raise();
        window->requestActivate();
        if (!file.isEmpty()) QMetaObject::invokeMethod(window, "openCharacterFile", Q_ARG(QVariant, QUrl::fromLocalFile(file)));
    });
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Grimoire", "Main");

    // one wheel notch scrolls a fixed distance at once (see WheelScroll); GRIMOIRE_WHEEL_PX tunes the distance for trying it out
    if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0))) window->installEventFilter(new WheelScroll(window));

    // GRIMOIRE_DEBUG_SIZE=<width>x<height> sizes the window (in logical pixels) for a screenshot; QT_SCALE_FACTOR tries a display scale
    if (const QString size = debugEnv("GRIMOIRE_DEBUG_SIZE"); !size.isEmpty()) {
        const QStringList parts = size.split(QLatin1Char('x'));
        if (parts.size() == 2) {
            if (auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0))) window->resize(parts[0].toInt(), parts[1].toInt());
        }
    }
    // GRIMOIRE_DEBUG_WHEEL=<notches> turns the wheel that many notches (negative: down) at <x>,<y> (GRIMOIRE_DEBUG_WHEEL_AT, default the
    // middle of the window) before the screenshot, to check scrolling
    if (const int notches = debugEnv("GRIMOIRE_DEBUG_WHEEL").toInt(); notches != 0) {
        QTimer::singleShot(900, &app, [&engine, notches] {
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
            if (!window) return;
            QPointF at(window->width() / 2.0, window->height() / 2.0);
            const QStringList xy = debugEnv("GRIMOIRE_DEBUG_WHEEL_AT").split(QLatin1Char(','));
            if (xy.size() == 2) at = QPointF(xy[0].toDouble(), xy[1].toDouble());
            const int steps = std::abs(notches);
            for (int i = 0; i < steps; ++i) {
                QWheelEvent e(at, window->mapToGlobal(at), QPoint(), QPoint(0, notches < 0 ? -120 : 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                              false);
                QCoreApplication::sendEvent(window, &e);
            }
        });
    }
    if (parser.isSet(screenshot)) {
        const QString path = parser.value(screenshot);
        QTimer::singleShot(1500, &app, [&engine, path] {
            auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().value(0));
            const bool ok = window && window->grabWindow().save(path);
            QCoreApplication::exit(ok ? 0 : 2);
        });
    }
    return app.exec();
}
