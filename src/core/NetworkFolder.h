// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>

namespace splitrock::core {

// Whether a folder is on another computer, such as a NAS, by a mount or by a
// link that leads to one. While that computer is away, even asking whether the
// folder is there waits for it, for as long as the mount says, so this answers
// from the kernel's list of mounts and touches nothing on it. Mounts is that
// list, as /proc/self/mountinfo gives it.
bool onNetwork(const QString &folder, const QByteArray &mounts);
bool onNetwork(const QString &folder);

} // namespace splitrock::core
