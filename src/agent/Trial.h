// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QUrl>

namespace splitrock::agent {

// Core's jobs against a pretend computer (tools/agent-trial): the loop and the
// job as they ship, with every look, check and change asked of the trial over
// standard input and output, one JSON object a line. Nothing on this computer
// is read or changed.
int trial(const QUrl &server);

} // namespace splitrock::agent
