// SPDX-License-Identifier: GPL-3.0-or-later
#include "browserview.h"
#include "enginehost.h"
#include "testlog.h"

#include <QCommandLineParser>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("benzaiten"));
    app.setOrganizationDomain(QStringLiteral("oniimediaworks.com"));
    app.setApplicationDisplayName(QStringLiteral("Benzaiten"));
    app.setApplicationVersion(QStringLiteral(BENZAITEN_VERSION));
    app.setDesktopFileName(QStringLiteral("com.oniimediaworks.benzaiten"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Benzaiten, the Onii Rainbow web browser"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("address"), QStringLiteral("Address or search text to open"));
    parser.process(app);

    qmlRegisterType<BrowserView>("com.oniimediaworks.rainbow.benzaiten", 1, 0, "BrowserView");
    qmlRegisterSingletonType<EngineHost>("com.oniimediaworks.rainbow.benzaiten", 1, 0, "EngineHost",
                                         [](QQmlEngine *, QJSEngine *) -> QObject * {
                                             QQmlEngine::setObjectOwnership(EngineHost::instance(), QQmlEngine::CppOwnership);
                                             return EngineHost::instance();
                                         });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("startText"), parser.positionalArguments().value(0));
    engine.rootContext()->setContextProperty(QStringLiteral("testMode"), TestLog::enabled());
    engine.rootContext()->setContextProperty(QStringLiteral("forceLayout"), qEnvironmentVariable("BENZAITEN_TEST_LAYOUT"));
    engine.load(QUrl(QStringLiteral("qrc:/benzaiten/Main.qml")));
    if (engine.rootObjects().isEmpty())
        return 1;

    // CI: a screenshot of the window, then quit after a set time.
    const int quitAfter = qEnvironmentVariableIntValue("BENZAITEN_TEST_QUIT_AFTER_MS");
    const QString shot = qEnvironmentVariable("BENZAITEN_TEST_SCREENSHOT");
    if (quitAfter > 0) {
        QTimer::singleShot(quitAfter, &app, [&engine, shot] {
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            if (window && !shot.isEmpty())
                window->grabWindow().save(shot);
            TestLog::write(QStringLiteral("QUIT"));
            QCoreApplication::quit();
        });
    }
    return app.exec();
}
