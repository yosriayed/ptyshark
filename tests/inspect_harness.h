// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

class CaptureController;
class LogRedirection;

namespace PtysharkTest
{

struct InspectOptions {
    QString inputFile;
    bool inspectFollow = false;
    bool benchmark = false;
    qint64 initMs = 0;
    qint64 loadMs = 0;
    qint64 filterMs = 0;
};

bool runExerciseChecks(CaptureController &controller, const QString &inputFile);
int runInspectOutput(CaptureController &controller, const InspectOptions &options, const LogRedirection &log);

} // namespace PtysharkTest
