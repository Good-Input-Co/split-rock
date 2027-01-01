// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QString>
#include <QStringList>

namespace splitrock {

// An update can go in while the files the computer starts from, on its start-up
// drive, can't be made. Until they are, nothing here may ask for a restart: the
// computer may not come back. The Update card finds it out and leaves a note, and
// Core, Health check and What changed ask here first.

// Leaves the note, for as long as the computer runs.
void noteStartFilesMissing();
// Takes it back: an update since has made them.
void forgetStartFilesMissing();
// Whether they are still missing. Made since, by hand or by any program, the note
// goes by itself, where the start-up drive can be read.
bool startFilesMissing();
// What the person does about it. WAYBACK: a restore point from before the update.
QString startFilesWords(bool wayBack);

// Tests look in folders of their own.
void setStartFolders(const QStringList &folders);

} // namespace splitrock
