// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window

// One upkeep card on its own, as Core opens it (docs/CORE.md): an ordinary
// window, so a card workspace places it like any other, with the card inside
// and no helpers. It closes itself when the card does, and the card
// can't be closed while it is busy.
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
        case "update": return "Update"
        case "space": return "Free up space"
        case "install": return helpers.install.store ? "Add the app store" : helpers.install.yours ? "Your apps"
                             : helpers.install.removing ? "Remove an app" : "Install a new app"
        case "restore": return "Restore points"
        case "health": return "Health check"
        case "protector": return "Protector"
        case "pc": return "Check this PC"
        case "report": return "Report a problem"
        case "changes": return "What changed"
        case "tidy": return "Tidy up Downloads"
        case "bring": return "Bring your things"
        case "backup": return "Backup"
        }
        return productTitle
    }
    readonly property string fact: {
        switch (helpers.chore) {
        case "update": return helpers.update.waiting > 0 ? helpers.update.waiting + " waiting" : ""
        case "space": return helpers.space.diskKb > 0 ? size(helpers.space.freeKb) + " free" : ""
        case "health": return helpers.health.attention > 0 ? helpers.health.attention + " to look at" : ""
        case "pc": return helpers.pc.failing > 0 && helpers.pc.stage === "done" ? helpers.pc.failing + " not working" : ""
        case "protector": return helpers.protector.alerts.length > 0 ? helpers.protector.alerts.length + " to decide" : ""
        }
        return ""
    }

    // "1.2 GB", "340 MB", as the Free up space card writes them.
    function size(kb) {
        if (kb >= 1024 * 1024)
            return (kb / 1024 / 1024).toFixed(kb >= 10 * 1024 * 1024 ? 0 : 1) + " GB"
        return Math.round(kb / 1024) + " MB"
    }
    color: theme.sheet
    width: 560
    height: 680
    minimumWidth: 360
    minimumHeight: 360
    visible: false
    flags: Qt.Window | Qt.FramelessWindowHint

    Theme { id: theme }

    readonly property var job: {
        switch (helpers.chore) {
        case "update": return helpers.update
        case "space": return helpers.space
        case "install": return helpers.install
        case "restore": return helpers.restore
        case "health": return helpers.health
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
        if (helpers.choreBusy) {
            close.accepted = false
            return
        }
        if (actionWindow.job)
            actionWindow.job.close()
    }

    WindowBar {
        id: bar
        window: actionWindow
        page: pages.item ? pages.item.scroller : scroller
    }

    // A Helper laid out as a whole page has its own column that scrolls.
    Loader {
        id: pages
        anchors.fill: parent
        sourceComponent: helpers.chore === "report" ? reportCard : helpers.chore === "backup" ? backupCard : null
    }
    // Two panes need the room; a window already open keeps its size.
    onVisibleChanged: {
        if (visible && pages.item && width < 760 && Screen.desktopAvailableWidth >= 1100) {
            width = 1040
            height = Math.min(720, Screen.desktopAvailableHeight - 80)
        }
    }

    Flickable {
        id: scroller
        visible: !pages.item
        anchors.fill: parent
        contentHeight: body.y + body.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        WheelScroll { flickable: scroller }

        Loader {
            id: body
            y: bar.tall - 8
            width: scroller.width
            sourceComponent: {
                switch (helpers.chore) {
                case "update": return updateCard
                case "space": return spaceCard
                case "install": return installCard
                case "restore": return restoreCard
                case "health": return healthCard
                case "protector": return protectorCard
                case "pc": return pcCard
                case "changes": return changesCard
                case "tidy": return tidyCard
                case "bring": return bringCard
                }
                return null
            }
        }
    }

    Component { id: updateCard; UpdateCard { viewBottom: scroller.contentY + scroller.height - body.y } }
    Component { id: spaceCard; SpaceCard {} }
    Component { id: installCard; InstallCard {} }
    Component { id: restoreCard; RestoreCard {} }
    Component { id: healthCard; HealthCard {} }
    Component { id: protectorCard; ProtectorCard {} }
    Component { id: pcCard; PcCheckCard { viewBottom: scroller.contentY + scroller.height - body.y } }
    Component { id: reportCard; ReportCard { barTall: bar.tall } }
    Component { id: backupCard; BackupCard { barTall: bar.tall } }
    Component { id: changesCard; ChangesCard {} }
    Component { id: tidyCard; TidyCard {} }
    Component { id: bringCard; BringCard {} }
}
