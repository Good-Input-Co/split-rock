// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

// One upkeep card on its own, as Core opens it (docs/CORE.md): an ordinary
// window, so a card workspace places it like any other, with the card inside
// and no helpers. It closes itself when the card does, and the card
// can't be closed while it makes a change; a look stops.
Window {
    id: actionWindow
    objectName: "actionWindow"
    // The Helper's name, then its one fact after a dot, "Update · 12
    // waiting": Shuffle's Context Bar shows the piece after the dot beside
    // the name, dimmed, so the bar says what the Helper found without the
    // card being in front.
    title: fact === "" ? helperName : helperName + " · " + fact
    readonly property string helperName: {
        switch (helpers.chore) {
        case "update": return qsTr("Update")
        case "space": return qsTr("Free up space")
        case "install": return helpers.install.store ? qsTr("Add the app store") : helpers.install.yours ? qsTr("Your apps")
                             : helpers.install.removing ? qsTr("Remove an app") : qsTr("Install a new app")
        case "restore": return qsTr("Restore points")
        case "health": return qsTr("Health check")
        case "fix": return qsTr("Fix a problem")
        case "protector": return qsTr("Protector")
        case "pc": return qsTr("Check this PC")
        case "report": return qsTr("Report a problem")
        case "changes": return qsTr("What changed")
        case "tidy": return qsTr("Tidy up Downloads")
        case "bring": return qsTr("Bring your things")
        case "backup": return qsTr("Backup")
        }
        return productTitle
    }
    readonly property string fact: {
        switch (helpers.chore) {
        case "update": return helpers.update.waiting > 0 ? qsTr("%1 waiting").arg(helpers.update.waiting) : ""
        case "space": return helpers.space.diskKb > 0 ? qsTr("%1 free").arg(size(helpers.space.freeKb)) : ""
        case "health": return helpers.health.attention > 0 ? qsTr("%1 to look at").arg(helpers.health.attention) : ""
        case "pc": return helpers.pc.failing > 0 && helpers.pc.stage === "done" ? qsTr("%1 not working").arg(helpers.pc.failing) : ""
        case "protector": return helpers.protector.alerts.length > 0 ? qsTr("%1 to decide").arg(helpers.protector.alerts.length) : ""
        }
        return ""
    }

    // "1.2 GB", "340 MB", as the Free up space card writes them.
    function size(kb) {
        if (kb >= 1024 * 1024)
            return language.say((kb / 1024 / 1024).toFixed(kb >= 10 * 1024 * 1024 ? 0 : 1) + " GB")
        return language.say(Math.round(kb / 1024) + " MB")
    }
    color: theme.sheet
    width: 560
    height: 680
    minimumWidth: 360
    minimumHeight: 360
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint

    Theme { id: theme; page: true }

    readonly property var job: {
        switch (helpers.chore) {
        case "update": return helpers.update
        case "space": return helpers.space
        case "install": return helpers.install
        case "restore": return helpers.restore
        case "health": return helpers.health
        case "fix": return helpers.fix
        case "protector": return helpers.protector
        case "pc": return helpers.pc
        case "report": return helpers.report
        case "changes": return helpers.recent
        case "tidy": return helpers.tidy
        case "bring": return helpers.bring
        case "backup": return helpers.backup
        }
        return null
    }

    // The card closed, from its own Close or Not now. One card handing over
    // to another, as Health check does to Free up space, closes the first
    // before the second opens, so the window waits a moment and stays open
    // for the card that follows.
    Connections {
        target: helpers
        function onChoreChanged() {
            if (helpers.chore === "")
                Qt.callLater(actionWindow.closeIfEmpty)
        }
    }

    function closeIfEmpty() {
        if (helpers.chore === "")
            actionWindow.visible = false
    }

    onClosing: close => {
        if (actionWindow.job && !actionWindow.job.canClose()) {
            close.accepted = false
            return
        }
        if (actionWindow.job)
            actionWindow.job.close()
    }

    // Gives the keys to the page, as when the window opened.
    function toPage() { pages.forceActiveFocus() }

    WindowBar {
        id: bar
        window: actionWindow
        page: pages.item ? pages.item.scroller : null
    }

    Loader {
        id: pages
        focus: true
        anchors.fill: parent
        sourceComponent: {
            switch (helpers.chore) {
            case "update": return updateCard
            case "space": return spaceCard
            case "install": return installCard
            case "restore": return restoreCard
            case "health": return healthCard
            case "fix": return fixCard
            case "protector": return protectorCard
            case "pc": return pcCard
            case "report": return reportCard
            case "changes": return changesCard
            case "tidy": return tidyCard
            case "bring": return bringCard
            case "backup": return backupCard
            }
            return null
        }
    }
    // Two panes need the room; a window already open keeps its size.
    onVisibleChanged: {
        if (visible && width < 760 && Screen.desktopAvailableWidth >= 1100) {
            width = 1040
            height = Math.min(720, Screen.desktopAvailableHeight - 80)
        }
    }

    Component { id: updateCard; UpdateCard { barTall: bar.tall } }
    Component { id: spaceCard; SpaceCard { barTall: bar.tall } }
    Component { id: installCard; InstallCard { barTall: bar.tall } }
    Component { id: restoreCard; RestoreCard { barTall: bar.tall } }
    Component { id: healthCard; HealthCard { barTall: bar.tall } }
    Component { id: fixCard; FixCard { barTall: bar.tall } }
    Component { id: protectorCard; ProtectorCard { barTall: bar.tall } }
    Component { id: pcCard; PcCheckCard { barTall: bar.tall } }
    Component { id: reportCard; ReportCard { barTall: bar.tall } }
    Component { id: changesCard; ChangesCard { barTall: bar.tall } }
    Component { id: tidyCard; TidyCard { barTall: bar.tall } }
    Component { id: bringCard; BringCard { barTall: bar.tall } }
    Component { id: backupCard; BackupCard { barTall: bar.tall } }
}
