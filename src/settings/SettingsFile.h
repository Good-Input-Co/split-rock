// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QByteArray>
#include <QString>

namespace splitrock {

// The person's settings file, split-rock-corerc, has two writers: Core, as Qt
// writes one, and KDE's own tools, Settings among them, which write the whole
// file again for one switch. They disagree on one thing: a quote inside a
// value, \" to Qt, comes back from KDE as \\", which Qt reads as the start of
// quoted words that run on over the lines after it. So no value kept there
// holds a quote, and a line that has one is mended before Qt reads it.

// PATH, mended first where a line in it needs that. Every reader and writer
// opens the file through this.
QString soundSettings(const QString &path);

// Whether PATH can be saved to. Not while a line in it still needs mending or
// it can't be read: Qt writes back only what it read, so a save then would
// make a loss lasting. Every writer asks first, and saves nothing on a no.
bool settingsKeep(const QString &path);

// TEXT with each such line mended and every other as it was: a quote inside a
// value is written so both read it the same, and a quote with no partner, as a
// hand can leave one, is dropped, so the bad line is all it costs. Groups that
// an earlier version read as part of a name and saved so stand on their own
// again, beside what was kept since.
QByteArray mendedSettings(const QByteArray &text);

// WORDS a person reads, such as a name, as they are kept: straight quotes
// turned into curly ones.
QString keptWords(const QString &words);

} // namespace splitrock
