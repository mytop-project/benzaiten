// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QVariantList>

extern "C" {
#include <benzaiten/core.h>
}

// Loads the engine modules and owns one rei_engine per process (M0: the
// first installed module). Exposed to QML as the EngineHost singleton.
class EngineHost : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString engineName READ engineName CONSTANT)
    Q_PROPERTY(QString engineVersion READ engineVersion CONSTANT)
    Q_PROPERTY(QString errorText READ errorText CONSTANT)
    Q_PROPERTY(QVariantList modules READ modules CONSTANT)

public:
    static EngineHost *instance();

    bool available() const { return m_engine != nullptr; }
    QString engineName() const;
    QString engineVersion() const;
    QString errorText() const { return m_error; }
    QVariantList modules() const { return m_modules; }

    // CI hook: writes a line to the test log when BENZAITEN_TEST_LOG is set.
    Q_INVOKABLE void testLog(const QString &line) const;
    // Opens another browser window (a new process in M0).
    Q_INVOKABLE void newWindow() const;

    const rei_engine_vtable *vtable() const { return m_vt; }
    rei_engine *engine() const { return m_engine; }

private:
    explicit EngineHost(QObject *parent = nullptr);
    ~EngineHost() override;

    bz_module *m_module = nullptr;
    const rei_engine_vtable *m_vt = nullptr;
    rei_engine *m_engine = nullptr;
    QString m_error;
    QVariantList m_modules;
};
