// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <optional>

namespace splitrock::reg {

// Where Protector sets things aside: a harmful download, or a program the
// person stopped from starting by itself (docs/REGISTER.md § Set aside).
// Nothing is ever deleted by Protector itself: each item keeps where it came
// from, its owner and its mode, so it can be put back exactly, and only a
// person's Delete removes it.
//
// The register runs as the administrator but reaches into folders a person
// owns, where a name can be swapped for a link at any moment. So every file is
// opened one folder at a time, never following a link, and the name is
// removed only while it still names the very file that was copied.
class Quarantine
{
public:
    struct Item {
        QString id;
        // "download" or "startup".
        QString kind;
        QString original;
        // Whose it is: the person whose folder it was in, who may see it,
        // put it back or delete it.
        uint person = 0;
        // The file's own owner and group, given back with it.
        uint uid = 0;
        uint gid = 0;
        uint mode = 0600;
        QString sha256;
        QString signature;
        // For a link set aside (something set to start by a link in a
        // .wants folder): where it pointed. Only the link is taken, never
        // what it points at.
        QString link;
        QDateTime when;
        QJsonObject toJson() const;
        static Item fromJson(const QJsonObject &object);
    };

    // The file that was looked at, by its device and inode: take refuses
    // any other file under the same name.
    struct Same {
        quint64 device = 0;
        quint64 inode = 0;
    };

    static constexpr int MaxItems = 200;

    explicit Quarantine(const QString &folder);

    // Copies the file at `path` aside and removes it from where it was. `path`
    // must be absolute; each part of it is opened without following links.
    // For kind "startup" the last part may be a link, which is set aside as
    // a link; anything else must be an ordinary file.
    // False, with why, when it couldn't be set aside; then nothing was
    // removed.
    bool take(const QString &id, const QString &kind, const QString &path, uint person, const QString &signature,
              Item *item, QString *why, std::optional<Same> same = std::nullopt);
    // Puts an item back where it was, as its owner, with its mode; under a
    // new name when something else took the name meanwhile. Gives the path it
    // went back to.
    // size, when given, is the kept copy's: the bytes written back.
    bool restore(const QString &id, QString *where, QString *why, qint64 *size = nullptr);
    // Deletes an item for good, on the person's word.
    bool remove(const QString &id, QString *why);

    QList<Item> items() const;
    bool has(const QString &id) const;

    // Opens a file for reading without following a link anywhere along its
    // path, and only a regular file: -1 otherwise. The caller closes it.
    static int openPlain(const QString &path, QString *why = nullptr);

private:
    QString m_folder;
};

} // namespace splitrock::reg
