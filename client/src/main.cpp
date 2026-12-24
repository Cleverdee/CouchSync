#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QSslSocket>
#include <QTextStream>
#include <QTimer>

#include <clocale>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <combaseapi.h>
#endif

namespace {

// Dev/test hook: COUCHSYNC_DEV="1000|some.qml.js();;2000|shot:C:/out.png" runs QML expressions against
// the main window and saves screenshots at the given times (ms after start).
void runDevScript(QObject *root, const QString &script)
{
    const QStringList steps = script.split(QStringLiteral(";;"), Qt::SkipEmptyParts);
    for (const QString &step : steps) {
        const QString js = step.section(QLatin1Char('|'), 1);
        QTimer::singleShot(step.section(QLatin1Char('|'), 0, 0).toInt(), root, [root, js] {
            if (js.startsWith(QLatin1String("shot:"))) {
                if (auto *w = qobject_cast<QQuickWindow *>(root))
                    w->grabWindow().save(js.mid(5));
                return;
            }
            QQmlExpression e(qmlContext(root), root, js);
            const QVariant v = e.evaluate();
            if (e.hasError())
                qWarning() << "dev script:" << e.error().toString();
            else if (v.isValid())
                qInfo().noquote() << "dev:" << v.toString();
        });
    }
}

}  // namespace

int main(int argc, char *argv[])
{
    // libmpv's render API is driven through OpenGL; must be chosen before any window exists.
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

#ifdef Q_OS_WIN
    // Keep COM alive until the process ends. Otherwise it can shut down with mpv's audio thread, and Qt
    // then crashes on exit while releasing Windows components that are already unloaded.
    CO_MTA_USAGE_COOKIE mta;
    CoIncrementMTAUsage(&mta);
#endif

    QGuiApplication app(argc, argv);
    // Used for QStandardPaths::AppDataLocation (watch-later positions live there).
    QCoreApplication::setOrganizationName(QStringLiteral("CouchSync"));
    QCoreApplication::setApplicationName(QStringLiteral("CouchSync"));
    QCoreApplication::setApplicationVersion(QStringLiteral(COUCHSYNC_VERSION_STR));

    // --check-tls: print the TLS backend and exit 0 if wss:// can work, 1 otherwise (release/support check).
    if (app.arguments().contains(QLatin1String("--check-tls"))) {
        const bool ok = QSslSocket::supportsSsl();
        QTextStream out(stdout);
        out << "CouchSync " << QCoreApplication::applicationVersion() << "\n"
            << "TLS active backend: " << QSslSocket::activeBackend() << "\n"
            << "TLS available backends: " << QSslSocket::availableBackends().join(QStringLiteral(", ")) << "\n"
            << "supportsSsl: " << (ok ? "true" : "false") << "\n"
            << "TLS library: " << QSslSocket::sslLibraryVersionString() << "\n";
        out.flush();
        return ok ? 0 : 1;
    }

    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/qt/qml/CouchSync/couchsync.png")));
    QQuickStyle::setStyle(QStringLiteral("Basic")); // restyled dark in QML (see Theme.qml)
    // Qt resets the locale on startup; libmpv requires the C numeric locale.
    std::setlocale(LC_NUMERIC, "C");

    // Command line (rooms go through a relay unless --server is given): [file] [--server URL] [--create NAME | --join CODE NAME] [--password PW] [--log-sync] | --check-tls
    // (the room flags exist for test automation and dev convenience).
    QString startupFile;
    QString cliServer, cliCreateName, cliJoinCode, cliJoinName, cliPassword;
    bool logSync = false;
    const QStringList args = app.arguments();
    for (int i = 1; i < args.size(); ++i) {
        const QString &a = args.at(i);
        auto next = [&]() { return i + 1 < args.size() ? args.at(++i) : QString(); };
        if (a == QLatin1String("--server"))
            cliServer = next();
        else if (a == QLatin1String("--create"))
            cliCreateName = next();
        else if (a == QLatin1String("--join")) {
            cliJoinCode = next();
            cliJoinName = next();
        } else if (a == QLatin1String("--password"))
            cliPassword = next();
        else if (a == QLatin1String("--log-sync"))
            logSync = true;
        else if (!a.startsWith(QLatin1String("--")) && startupFile.isEmpty())
            startupFile = QFileInfo(a).absoluteFilePath();
    }

    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(-1); }, Qt::QueuedConnection);
    engine.setInitialProperties({
        {QStringLiteral("startupFile"), startupFile},
        {QStringLiteral("cliServer"), cliServer},
        {QStringLiteral("cliCreateName"), cliCreateName},
        {QStringLiteral("cliJoinCode"), cliJoinCode},
        {QStringLiteral("cliJoinName"), cliJoinName},
        {QStringLiteral("cliPassword"), cliPassword},
        {QStringLiteral("logSync"), logSync},
    });
    engine.loadFromModule("CouchSync", "Main");

    if (const QString dev = qEnvironmentVariable("COUCHSYNC_DEV"); !dev.isEmpty() && !engine.rootObjects().isEmpty())
        runDevScript(engine.rootObjects().constFirst(), dev);

    return app.exec();
}
