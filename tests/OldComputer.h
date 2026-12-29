// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

// Another system on a pretend locked drive, and a home folder of its own to
// bring its things to: split-rock-bring as the source has it, with stand-ins
// for lsblk and udisksctl. The drive's password is "right".
class OldComputer
{
public:
    // videoMb: the size of the one video, to be stopped halfway through.
    bool make(int videoMb = 1)
    {
        const QString home = QStringLiteral("drive/@home/test/");
        const QByteArray applets =
            "[Containments][2]\nplugin=co.goodinput.shuffle.bottomsurface\n\n[Containments][2][General]\n"
            "launchers=applications:files.desktop,applications:gone.desktop\n\n"
            "[Containments][5]\nlastScreen=0\nplugin=org.kde.desktopcontainment\nwallpaperplugin=org.kde.image\n\n"
            "[Containments][5][Wallpaper][org.kde.image][General]\nImage=file:///home/test/Pictures/lake.png\n";
        const QByteArray drives =
            R"({"blockdevices": [{"path": "/dev/disk", "type": "disk", "children": [{"path": "/dev/here", "fstype": "btrfs",)"
            R"( "size": 900000000000, "mountpoints": ["/"]}, {"path": "/dev/old", "fstype": "crypto_LUKS", "size": 800000000000,)"
            R"( "mountpoints": [null]%1}]}]})";
        const QByteArray opened = R"(, "children": [{"path": "/dev/mapper/old", "fstype": "btrfs", "mountpoints": [%2]}])";
        const auto lsblk = [&](const QByteArray &inner, const QByteArray &where = {}) {
            return QByteArray(drives).replace("%1", QByteArray(inner).replace("%2", where));
        };
        return m_dir.isValid()
            && put(QStringLiteral("drive/@/usr/lib/os-release"), "NAME=\"CachyOS Linux\"\n")
            && put(QStringLiteral("drive/@/etc/passwd"), "test:x:1000:1000:Pat Sample,,:/home/test:/bin/bash\n")
            && put(QStringLiteral("drive/@/usr/share/applications/gone.desktop"), "[Desktop Entry]\nName=Heroic\n")
            && put(home + QStringLiteral("Documents/letter.txt"), "a letter")
            && put(home + QStringLiteral("Documents/Budget.ods"), "theirs")
            && put(home + QStringLiteral("Videos/lake.mkv"), QByteArray(videoMb * 1024 * 1024, 'v'))
            && put(home + QStringLiteral("Projects/app/.git/HEAD"), "ref")
            && put(home + QStringLiteral(".local/share/output-browser-gecko/profile/places.sqlite"), "theirs")
            && put(home + QStringLiteral(".config/mimeapps.list"), "[Default Applications]\nx-scheme-handler/https=output-browser-gecko.desktop\n")
            && put(home + QStringLiteral(".mozilla/firefox/profiles.ini"), "[Profile0]\nName=default\nIsRelative=1\nPath=a.default\n")
            && put(home + QStringLiteral(".mozilla/firefox/a.default/logins.json"), "theirs")
            && put(home + QStringLiteral(".ssh/id_ed25519"), "theirs")
            && put(home + QStringLiteral(".local/share/kwalletd/kdewallet.kwl"), "theirs")
            && put(home + QStringLiteral(".config/plasma-org.kde.plasma.desktop-appletsrc"), applets)
            && put(home + QStringLiteral(".config/kaduncerc"), "[Spread]\nGap=24\n")
            && QFile::copy(QStringLiteral(PROJECT_DIR "/assets/readme/hero-dec.jpg"), path(folder(home + QStringLiteral("Pictures")) + QStringLiteral("/lake.png")))
            && put(QStringLiteral("new/Documents/Budget.ods"), "mine")
            && put(QStringLiteral("share/applications/files.desktop"), "[Desktop Entry]\nName=Files\nIcon=system-file-manager\n")
            && put(QStringLiteral("share/shuffle/setup/shuffle-setup"), "#!/bin/sh\n", true)
            && put(QStringLiteral("shut.json"), lsblk({})) && put(QStringLiteral("open.json"), lsblk(opened, "null"))
            && put(QStringLiteral("mounted.json"), lsblk(opened, '"' + path(QStringLiteral("drive")).toUtf8() + '"'))
            && put(QStringLiteral("now.json"), lsblk({}))
            && tools();
    }

    // Apps the old system had from Flathub, and one its own packages brought.
    bool makeApps(int more = 0)
    {
        const auto flat = [this](const QString &app, const QByteArray &name) {
            const QString place = QStringLiteral("drive/@/var/lib/flatpak/app/%1/x86_64/stable/abc/").arg(app);
            return put(place + QStringLiteral("deploy"), QByteArray("flathub\0abc\0", 12))
                && put(place + QStringLiteral("files/share/applications/%1.desktop").arg(app), "[Desktop Entry]\nName=" + name + "\n");
        };
        for (int n = 0; n < more; ++n) {
            if (!flat(QStringLiteral("org.example.App%1").arg(n), "App " + QByteArray::number(n)))
                return false;
        }
        return flat(QStringLiteral("org.videolan.VLC"), "VLC") && flat(QStringLiteral("org.gimp.GIMP"), "GIMP")
            && put(QStringLiteral("drive/@/usr/share/applications/spotify.desktop"), "[Desktop Entry]\nName=Spotify\n");
    }

    // A USB drive with what an install saved from Windows, instead.
    bool makeSaved()
    {
        const QString save = QStringLiteral("drive/Pat's things from Windows/");
        const auto lsblk = [](const QByteArray &where) {
            return QByteArray(R"({"blockdevices": [{"path": "/dev/usb", "type": "disk", "model": "SanDisk Ultra", "children": [)"
                              R"({"path": "/dev/usb1", "fstype": "exfat", "label": "PAT", "size": 64000000000, "hotplug": true, "mountpoints": [%1]}]}]})")
                .replace("%1", where);
        };
        const QByteArray setup =
            R"({"version": 1, "name": "Pat", "kind": "windows", "system": "Windows", "home": "", "files": 2, "size": 2097159, "saved": 1,)"
            R"( "items": [{"id": "documents", "title": "Documents", "kind": "folder", "folder": "Documents", "to": ["documents", "."]},)"
            R"( {"id": "bookmarks/chrome", "title": "Bookmarks from Chrome", "kind": "bookmarks", "folder": "Marks", "to": ["documents", "."]}],)"
            R"( "setup": {"look": "dark", "picture": "Lake.png", "programs": [)"
            R"({"id": "chrome", "name": "Google Chrome", "pinned": true}, {"id": "word", "name": "Word", "pinned": true},)"
            R"( {"id": "spotify", "name": "Spotify", "pinned": false}, {"id": "photos", "name": "Photos", "pinned": true},)"
            R"( {"id": "canva", "name": "Canva", "pinned": false}, {"id": "valorant", "name": "VALORANT", "pinned": false}]}})";
        return m_dir.isValid() && put(save + QStringLiteral("inputOS setup/setup.json"), setup)
            && put(save + QStringLiteral("Documents/letter.txt"), "a letter")
            && put(save + QStringLiteral("Not copied.txt"), "Films  (a link, and what it leads to isn't copied)\n\nPrograms' own settings\n")
            && put(save + QStringLiteral("Marks/Bookmarks from Chrome.html"), "marks")
            && QFile::copy(QStringLiteral(PROJECT_DIR "/assets/readme/hero-dec.jpg"), path(save + QStringLiteral("inputOS setup/wallpaper")))
            && put(QStringLiteral("new/.config/plasma-org.kde.plasma.desktop-appletsrc"),
                   "[Containments][2]\nplugin=co.goodinput.shuffle.bottomsurface\n\n[Containments][2][General]\nlaunchers=\n")
            && put(QStringLiteral("share/applications/org.kde.gwenview.desktop"), "[Desktop Entry]\nName=Gwenview\nIcon=gwenview\n")
            && put(QStringLiteral("share/shuffle/setup/shuffle-setup"), "#!/bin/sh\n", true)
            && put(QStringLiteral("shut.json"), lsblk("null")) && put(QStringLiteral("open.json"), lsblk("null"))
            && put(QStringLiteral("mounted.json"), lsblk('"' + path(QStringLiteral("drive")).toUtf8() + '"'))
            && put(QStringLiteral("now.json"), lsblk("null"))
            && tools();
    }

    // Adds a Flathub app to this pretend computer; Spotify can't be.
    QString appScript() const
    {
        return QStringLiteral("[ \"$2\" != com.spotify.Client ] || exit 1\necho \"$1 $2\" >> '%1/added'\n"
                              "echo '[Desktop Entry]' > \"%1/share/applications/$2.desktop\"\n").arg(m_dir.path());
    }

    QStringList program() const
    {
        return {QStringLiteral("/usr/bin/env"),
                QStringLiteral("-i"),
                QStringLiteral("PATH=%1:/usr/bin:/bin").arg(path(QStringLiteral("bin"))),
                QStringLiteral("HOME=%1").arg(path(QStringLiteral("new"))),
                QStringLiteral("XDG_DATA_DIRS=%1").arg(path(QStringLiteral("share"))),
                QStringLiteral("XDG_RUNTIME_DIR=%1").arg(m_dir.path()),
                QStringLiteral("SPLIT_ROCK_BRING_TEST=1"),
                QStringLiteral(PROJECT_DIR "/src/bring/split-rock-bring")};
    }

    QString path(const QString &inner) const { return m_dir.filePath(inner); }

    QByteArray read(const QString &inner) const
    {
        QFile file(path(inner));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    bool locked() const { return read(QStringLiteral("now.json")) == read(QStringLiteral("shut.json")); }

private:
    // The programs split-rock-bring asks, each with its answers beside it.
    bool tools() const
    {
        // The real lsblk puts what a drive holds inside it only when NAME is
        // among the columns; without it, this one has nothing to show.
        return put(QStringLiteral("bin/lsblk"), script("case \",$4,\" in *,NAME,*) exec cat \"$here/now.json\" ;; esac\n"
                                                       "echo '{\"blockdevices\": []}'"), true)
            && put(QStringLiteral("bin/udevadm"), script("true"), true)
            // The Trash, kept beside the pretend home.
            && put(QStringLiteral("bin/gio"), script("shift 2; mkdir -p \"$here/trash\"; mv --backup=numbered -- \"$@\" \"$here/trash/\""), true)
            && put(QStringLiteral("bin/udisksctl"), script("echo \"$@\" >> \"$here/asked\"\ncase \"$1\" in\n"
                                                          "unlock) [ \"$(cat)\" = right ] || exit 1; cp \"$here/open.json\" \"$here/now.json\" ;;\n"
                                                          "mount) cp \"$here/mounted.json\" \"$here/now.json\" ;;\n"
                                                          "unmount) cp \"$here/open.json\" \"$here/now.json\" ;;\n"
                                                          "lock) cp \"$here/shut.json\" \"$here/now.json\" ;;\nesac"), true);
    }

    QByteArray script(const QByteArray &body) const { return "#!/bin/sh\nhere='" + m_dir.path().toUtf8() + "'\n" + body + "\n"; }

    QString folder(const QString &inner) const
    {
        QDir().mkpath(path(inner));
        return inner;
    }

    bool put(const QString &inner, const QByteArray &bytes, bool program = false) const
    {
        QDir().mkpath(QFileInfo(path(inner)).absolutePath());
        QFile file(path(inner));
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
            return false;
        return !program || file.setPermissions(file.permissions() | QFileDevice::ExeOwner);
    }

    QTemporaryDir m_dir;
};
