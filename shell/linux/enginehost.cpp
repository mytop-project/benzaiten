// SPDX-License-Identifier: GPL-3.0-or-later
#include "enginehost.h"

#include "testlog.h"

#include <QAbstractEventDispatcher>
#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>

EngineHost *EngineHost::instance()
{
    static EngineHost *host = new EngineHost(QCoreApplication::instance());
    return host;
}

EngineHost::EngineHost(QObject *parent)
    : QObject(parent)
{
    bz_module_info *infos = nullptr;
    const size_t n = bz_modules_scan(bz_engine_dir(), &infos);
    for (size_t i = 0; i < n; i++) {
        const bz_module_info &m = infos[i];
        m_modules.append(QVariantMap {
            { QStringLiteral("id"), QString::fromUtf8(m.id) },
            { QStringLiteral("name"), QString::fromUtf8(m.name) },
            { QStringLiteral("engineVersion"), QString::fromUtf8(m.engine_version) },
            { QStringLiteral("reiRange"), QStringLiteral("%1.%2 to %3.%4").arg(m.rei_min_major).arg(m.rei_min_minor).arg(m.rei_max_major).arg(m.rei_max_minor) },
            { QStringLiteral("platforms"), QString::fromUtf8(m.platforms) },
            { QStringLiteral("license"), QString::fromUtf8(m.license) },
            { QStringLiteral("channel"), QString::fromUtf8(m.channel) },
            { QStringLiteral("compatible"), bool(bz_rei_range_ok(&m, REI_VERSION_MAJOR, REI_VERSION_MINOR)) },
        });
    }

    if (n == 0) {
        m_error = tr("No engine is installed.");
        bz_free(infos);
        return;
    }

    char err[512] = "";
    for (size_t i = 0; i < n && !m_module; i++) {
        if (bz_rei_range_ok(&infos[i], REI_VERSION_MAJOR, REI_VERSION_MINOR))
            m_module = bz_module_load(&infos[i], err, sizeof err);
    }
    bz_free(infos);
    if (!m_module) {
        m_error = tr("The engine could not be started: %1").arg(QString::fromUtf8(err));
        return;
    }
    m_vt = bz_module_vtable(m_module);

    // Engines that need a GLib loop run on Qt's own loop only if Qt
    // dispatches GLib sources on this thread.
    if (m_vt->capabilities & REI_CAP_GLIB_MAIN_LOOP) {
        const QByteArray dispatcher = QThread::currentThread()->eventDispatcher()
            ? QByteArray(QThread::currentThread()->eventDispatcher()->metaObject()->className())
            : QByteArray();
        if (!dispatcher.contains("Glib")) {
            m_error = tr("This engine needs the GLib event loop, which this Qt build is not using.");
            m_vt = nullptr;
            return;
        }
    }

    const QString id = QString::fromUtf8(bz_module_get_info(m_module)->id);
    // Each engine keeps its own storage; nothing is shared between engines.
    const QString data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/engines/") + id;
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/engines/") + id;
    QDir().mkpath(data);
    QDir().mkpath(cache);
    const QByteArray dataUtf8 = data.toUtf8(), cacheUtf8 = cache.toUtf8();
    const QByteArray proxy = qgetenv("BENZAITEN_PROXY");

    rei_engine_config cfg {};
    cfg.struct_size = sizeof cfg;
    cfg.data_dir = dataUtf8.constData();
    cfg.cache_dir = cacheUtf8.constData();
    cfg.blocked_host_suffixes = bz_policy_blocked_suffixes();
    cfg.proxy_uri = proxy.isEmpty() ? nullptr : proxy.constData();

    // An engine that cannot block .onion and .i2p subresources is not used.
    if (!(m_vt->capabilities & REI_CAP_BLOCK_HOST_SUFFIXES) || !(m_vt->capabilities & REI_CAP_NAVIGATION_POLICY)) {
        m_error = tr("The engine cannot keep Tor and I2P addresses out of normal browsing, so it is not used.");
        m_vt = nullptr;
        return;
    }
    m_engine = m_vt->engine_create(&cfg);
    if (!m_engine) {
        m_error = tr("The engine could not be started.");
        m_vt = nullptr;
    }
}

EngineHost::~EngineHost()
{
    if (m_vt && m_engine)
        m_vt->engine_destroy(m_engine);
    bz_module_unload(m_module);
}

QString EngineHost::engineName() const
{
    return m_vt ? QString::fromUtf8(m_vt->engine_name) : QString();
}

QString EngineHost::engineVersion() const
{
    return m_vt ? QString::fromUtf8(m_vt->engine_version) : QString();
}

void EngineHost::testLog(const QString &line) const
{
    TestLog::write(line);
}

void EngineHost::newWindow() const
{
    QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
}
