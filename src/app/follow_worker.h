// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonObject>

class CaptureController;

namespace PtysharkApp
{

int runFollowWorker(CaptureController &controller, const QJsonObject &source);

} // namespace PtysharkApp
