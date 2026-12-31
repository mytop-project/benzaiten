// SPDX-License-Identifier: GPL-3.0-or-later
#include "testlog.h"

#include <QFile>
#include <QSet>
#include <QTextStream>

namespace TestLog {

static QFile *file()
{
    static QFile *f = [] {
        const QString path = qEnvironmentVariable("BENZAITEN_TEST_LOG");
        if (path.isEmpty())
            return static_cast<QFile *>(nullptr);
        auto *f = new QFile(path);
        if (!f->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            delete f;
            return static_cast<QFile *>(nullptr);
        }
        return f;
    }();
    return f;
}

bool enabled()
{
    return file() != nullptr;
}

void write(const QString &line)
{
    if (QFile *f = file()) {
        QTextStream(f) << line << '\n';
        f->flush();
    }
}

void frame(const QObject *view)
{
    static QSet<const QObject *> seen;
    if (enabled() && !seen.contains(view)) {
        seen.insert(view);
        write(QStringLiteral("FRAME"));
    }
}

} // namespace TestLog
