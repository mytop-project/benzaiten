// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class QObject;

// Line log for CI, written only when BENZAITEN_TEST_LOG names a file.
// It records what the shell did, never page content beyond titles of
// synthetic test pages.
namespace TestLog {
bool enabled();
void write(const QString &line);
void frame(const QObject *view);
}
