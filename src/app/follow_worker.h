// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QJsonObject>

class CaptureSession;

namespace PtysharkApp
{

int runFollowWorker(CaptureSession &session, const QJsonObject &source);

} // namespace PtysharkApp
