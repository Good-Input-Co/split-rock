// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Install an app card: what the person needs, the apps for it with where
// each comes from, and one tap to install one; or, asked to remove an app, the
// installed apps that fit, and a yes before one is removed; or, as Your apps,
// the apps the person added, biggest first; or, as Add the app store, what
// adding Discover and Flathub brings, and a yes (src/app/AppInstall.h).
HelperPage {
    id: card
    objectName: "installCard"
    readonly property var job: helpers.install
    readonly property string stage: card.job.stage
    readonly property var results: card.job.results
    readonly property var picked: card.job.picked
    readonly property bool removing: card.job.removing
    readonly property bool yours: card.job.yours
    readonly property bool store: card.job.store
    // The wait ended but the change goes on in the register: said calmly.
    readonly property bool carrying: card.stage === "failed" && card.job.carryingOn
    readonly property string removeWords: (card.job.takesPoints ? qsTr("A restore point is taken first. Only this app goes, with its settings for the whole computer; your own stay.")
                                                                : qsTr("This computer doesn't take restore points. Only this app goes, with its settings for the whole computer; your own stay."))
                                          + " " + qsTr("If another app needs it, nothing is removed.")
    // Stopped before anything changed: no restore point could be taken.
    readonly property bool pointless: card.stage === "failed" && card.job.pointsState !== ""

    readonly property bool typing: !card.yours && !card.store && (card.stage === "asking" || card.stage === "results" || (card.stage === "failed" && !card.pointless))
    function sign(app) {
        return app.source === "shelf" ? Icons.box : app.source === "android" ? Icons.phone : Icons.globe
    }

    function search(text) {
        if (text.trim() !== "")
            card.job.search(text)
    }

    headingName: "installHeading"
    heading: {
        switch (card.stage) {
        case "searching": return card.yours ? qsTr("Your apps") : qsTr("Looking for %1").arg(card.job.query)
        case "results":
            if (card.yours)
                return card.results.length === 0 ? qsTr("No apps you added") : card.results.length === 1 ? qsTr("1 app you added") : qsTr("%1 apps you added").arg(card.results.length)
            if (card.removing)
                return card.results.length === 0 ? qsTr("Nothing installed fits “%1”").arg(card.job.query)
                                                 : qsTr("Remove which app?")
            return card.results.length === 0 ? qsTr("Nothing found for “%1”").arg(card.job.query)
                                             : qsTr("Apps for “%1”").arg(card.job.query)
        case "confirm": return qsTr("Remove %1?").arg(card.picked.name)
        case "installing": return qsTr("Installing %1").arg(card.picked.name)
        case "removing": return qsTr("Removing %1").arg(card.picked.name)
        case "done": return qsTr("%1 is installed").arg(card.picked.name)
        case "removed": return qsTr("%1 is removed").arg(card.picked.name)
        case "store": return card.job.storeMissing ? qsTr("This computer has no app store yet") : qsTr("This computer has the app store")
        case "adding": return qsTr("Adding the app store")
        case "added": return qsTr("The app store is added")
        case "failed": return card.carrying ? card.store ? qsTr("Adding the app store carries on by itself")
                                            : (card.removing ? qsTr("Removing %1 carries on by itself") : qsTr("Installing %1 carries on by itself")).arg(card.picked.name)
                            : card.pointless ? pointsAsk.heading
                            : card.store ? qsTr("Adding the app store didn't finish")
                            : card.removing ? qsTr("Removing didn't finish") : qsTr("Installing didn't finish")
        }
        return card.removing ? qsTr("Remove an app") : qsTr("Install an app")
    }
    sub: {
        switch (card.stage) {
        case "asking": return card.removing ? qsTr("Say which app, and %1 finds it on this computer.").arg(productName)
                                            : qsTr("Say what you need, and %1 finds the apps for it.").arg(productName)
        case "searching": return card.yours ? qsTr("Looking at the apps you added.") : card.removing ? qsTr("Among the apps installed on this computer.")
                                               : qsTr("From %1 and Flathub.").arg(language.say(card.job.shelf))
        case "results":
            if (card.yours)
                return card.results.length === 0 ? qsTr("Apps you install from %1 or Flathub, web apps and Android apps show here.").arg(language.say(card.job.shelf))
                     : qsTr("They take %1. Pick one to remove it. Nothing goes until you say yes.").arg(language.say(card.job.yoursSize))
            if (card.removing)
                return card.results.length === 0 ? qsTr("Try its name as the app menu shows it. Parts the system needs aren't listed.")
                                                 : qsTr("Pick the one to remove. Nothing is removed until you say yes.")
            return card.results.length === 0 ? qsTr("Try other words, such as what you want to do with it.")
                                             : qsTr("Apps from %1 come first: they update with the rest of the computer.").arg(language.say(card.job.shelf))
        case "confirm": return (card.yours && card.picked.size !== "" ? qsTr("%1 comes free.").arg(language.say(card.picked.size)) + " " : "") + (card.picked.source === "shelf"
                               ? card.removeWords
                               : card.picked.source === "web" ? qsTr("It opens: press ⋮ at its top right, then Uninstall. The website and your sign-in stay.")
                               : card.picked.source === "android" ? qsTr("Android removes it, with what it kept on this computer. Android starts for a moment if it isn't running.")
                               : qsTr("It's from Flathub, and its own settings stay. To have it back, install it again."))
        case "installing": return card.picked.source === "shelf" ? (card.job.takesPoints ? qsTr("From %1, with a restore point first.") : qsTr("From %1. This computer doesn't take restore points.")).arg(language.say(card.job.shelf))
                                                                : qsTr("From Flathub.")
        case "removing": return qsTr("You can keep working.")
        case "done": return qsTr("It's in the app menu now.")
        case "removed": return card.yours ? qsTr("To have it back, install it again from Install an app.")
                                          : qsTr("To have it back, install it again from this card.")
        case "store": return card.job.storeMissing
                             ? qsTr("Adding it lets you get apps like Spotify, Zoom and Steam in one press, here or in Discover.")
                             : qsTr("Discover is in your apps, with Flathub's apps in it.")
        case "adding": return qsTr("This takes a minute or two on a good connection. You can keep working.")
        case "added": return qsTr("Discover is in your apps, and Install an app now finds Flathub's apps too.")
        case "failed": return card.carrying ? qsTr("It keeps going with this card closed. What changed shows when it's done.") : card.job.pointsState === "repaired" ? pointsAsk.sub : language.say(card.job.why)
        }
        return ""
    }
    working: card.stage === "searching" || card.job.pointsState === "repairing"
    underShown: card.stage === "installing" || card.stage === "removing" || card.stage === "adding"
    under: CardProgress {
        topPadding: 8
        barObjectName: "installProgress"
        done: card.job.done
        total: card.job.total
        now: language.say(card.job.now)
    }
    buttons: {
        if (card.pointless)
            return pointsAsk.buttons
        if (card.job.busy)
            return card.stage === "removing" && card.picked.source === "web" ? [{ name: "stopWaiting", text: qsTr("Stop waiting") }] : []
        const close = { name: "installClose", text: card.stage === "asking" || card.stage === "store" ? qsTr("Not now") : card.stage === "added" ? qsTr("Done") : qsTr("Close") }
        const openStore = { name: "openStore", text: qsTr("Open Discover"), main: true }, back = { name: "backToYours", text: qsTr("Back to your apps"), main: true }
        switch (card.stage) {
        case "asking": return [{ name: "findApps", text: card.removing ? qsTr("Find it") : qsTr("Find apps"), main: true, off: queryField.text.trim() === "" }, close]
        case "results": return card.yours ? [{ name: "installInstead", text: qsTr("Install an app") }, close] : [close]
        case "confirm": return [{ name: "confirmRemove", text: qsTr("Remove %1").arg(card.picked.name), main: true }, { name: "keepApp", text: card.yours ? qsTr("Keep it") : qsTr("Back") }]
        case "done": return [{ name: "openApp", text: qsTr("Open %1").arg(card.picked.name), main: true }, { name: "findAnother", text: qsTr("Find another") }, close]
        case "store": return [card.job.storeMissing ? { name: "addStore", text: qsTr("Add the app store"), main: true } : openStore, close]
        case "added": return [openStore, close]
        case "removed":
        case "failed": return card.yours ? [back, close] : [close]
        }
        return [close]
    }
    onActed: name => {
        switch (name) {
        case "stopWaiting": return card.job.stopWaiting()
        case "installClose": return card.job.close()
        case "openStore": return card.job.openStore()
        case "backToYours": return card.job.listYours()
        case "findApps": return card.search(queryField.text)
        case "installInstead":
        case "findAnother": return card.job.ask()
        case "confirmRemove": return card.job.confirmRemove()
        case "keepApp": return card.job.back()
        case "openApp": return card.job.openApp()
        case "addStore": return card.job.addStore()
        }
        pointsAsk.act(name)
    }

    // The shelf at home for the apps already here, the shop for new ones.
    picture: card.yours || card.removing ? shelf : shop
    Component {
        id: shelf
        AppsPicture {
            clock: card.clock
            apps: card.results
            picked: card.stage === "confirm" || card.stage === "removing" ? card.picked.key || "" : ""
            onAppPicked: key => {
                if (card.stage === "results")
                    card.job.remove(key)
            }
            onMoreAsked: card.toTiles()
        }
    }
    Component {
        id: shop
        InstallPicture {
            readonly property var app: card.stage === "installing" || card.stage === "done" || card.stage === "failed" ? card.picked
                                     : card.stage === "results" ? card.results.find(result => !result.installed) || null : null
            clock: card.clock
            shown: app !== null
            icon: app && app.icon ? app.icon : ""
            share: card.stage === "installing" && card.job.total > 0 ? card.job.done / card.job.total : 0
            done: card.stage === "done"
        }
    }

    // What the person needs, in their words.
    Rectangle {
        visible: card.typing
        width: parent.width
        height: 56
        radius: 28
        color: theme.inset
        border.width: queryField.activeFocus ? 2 : 0
        border.color: theme.accent
        Icon {
            id: lens
            anchors.left: parent.left
            anchors.leftMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            width: 20; height: 20
            path: Icons.search
            color: theme.quiet
        }
        TextInput {
            id: queryField
            activeFocusOnTab: true
            objectName: "installField"
            anchors.left: lens.right
            anchors.leftMargin: 12
            anchors.right: parent.right
            anchors.rightMargin: 56
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            verticalAlignment: TextInput.AlignVCenter
            clip: true
            text: card.job.query
            color: theme.text
            selectionColor: theme.palette.highlight
            selectedTextColor: theme.palette.highlightedText
            font.pixelSize: 17
            selectByMouse: true
            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("What do you need?")
            onAccepted: card.search(text)
            Component.onCompleted: if (card.stage === "asking") forceActiveFocus()
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                elide: Text.ElideRight
                visible: queryField.text === ""
                textFormat: Text.PlainText
                text: card.removing ? qsTr("Which app? Its name, as the app menu shows it") : qsTr("What do you need? A PDF editor, a photo app…")
                color: theme.quiet
                font: queryField.font
            }
        }
        // Empties the field, to start over.
        Item {
            visible: queryField.text !== ""
            anchors.right: parent.right
            anchors.rightMargin: 6
            anchors.verticalCenter: parent.verticalCenter
            width: 44; height: 44
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear")
            Accessible.onPressAction: wipe.clicked(null)
            Icon {
                anchors.centerIn: parent
                width: 18; height: 18
                path: "M18 6L6 18 M6 6l12 12"
                color: theme.quiet
            }
            MouseArea {
                id: wipe
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    queryField.clear()
                    queryField.forceActiveFocus()
                }
            }
        }
    }
    RestorePointChoice {
        id: pointsAsk
        job: card.job
        points: card.pointless ? card.job.pointsState : ""
    }

    // Ways to start, while nothing is asked yet.
    Tile {
        visible: card.stage === "asking" && !card.removing
        title: qsTr("Or pick one of these")
        TileGrid {
            Repeater {
                model: [{ text: qsTr("Photo editor"), query: "Photo editor", what: qsTr("Crop, fix and draw on pictures"), icon: Icons.image },
                        { text: qsTr("PDF editor"), query: "PDF editor", what: qsTr("Fill in, sign and rearrange pages"), icon: Icons.file },
                        { text: qsTr("Office suite"), query: "Office suite", what: qsTr("Documents, sheets and slides"), icon: Icons.layers },
                        { text: qsTr("Video player"), query: "Video player", what: qsTr("Films and clips of any kind"), icon: Icons.watch },
                        { text: qsTr("Password manager"), query: "Password manager", what: qsTr("One place for every sign-in"), icon: Icons.key },
                        { text: qsTr("E-book reader"), query: "E-book reader", what: qsTr("Books you already have"), icon: Icons.book }]
                GridCell {
                    required property var modelData
                    icon: modelData.icon
                    title: modelData.text
                    detail: modelData.what
                    acts: true
                    onClicked: card.search(modelData.query)
                }
            }
        }
    }
    Tile {
        visible: card.stage === "asking" && !card.removing
        title: qsTr("Already have it?")
        CardRow {
            objectName: "removeInstead"
            icon: Icons.trash
            title: qsTr("Remove an app instead")
            detail: qsTr("Say which, and %1 finds it on this computer").arg(productName)
            opens: true
            onClicked: card.job.askRemove()
        }
    }

    // Searching: where the apps will be.
    LookingTile {
        visible: card.stage === "searching"
        rows: 4
    }
    // A slow search says it is still at it, after a few seconds.
    NoteTile {
        objectName: "stillLooking"
        visible: card.stage === "searching" && stillTimer.slow
        text: card.yours || card.removing ? qsTr("Still looking at the apps on this computer…")
                                          : qsTr("Still looking in %1 and Flathub…").arg(language.say(card.job.shelf))
        Timer {
            id: stillTimer
            property bool slow: false
            interval: 3000
            running: card.stage === "searching"
            onRunningChanged: slow = false
            onTriggered: slow = true
        }
    }

    Tile {
        id: results
        objectName: "installResults"
        // Your apps stay in view while one is about to go, with a tick on it.
        readonly property bool deciding: card.yours && card.stage === "confirm"
        visible: (card.stage === "results" || deciding) && card.results.length > 0
        title: card.yours ? qsTr("Biggest first") : ""
        TileGrid {
            least: card.yours ? 300 : 330
            Repeater {
                model: results.visible ? card.results : []
                GridCell {
                    required property var modelData
                    required property int index
                    objectName: "install-" + index
                    icon: card.sign(modelData)
                    appIcon: modelData.icon || ""
                    title: modelData.name
                    // Where each came from, only when they don't all come from
                    // the same place.
                    detail: card.yours ? [language.say(modelData.size || ""), card.results.some(r => r.source !== card.results[0].source) ? language.say(modelData.sourceName) : ""].filter(part => part).join(" · ")
                          : language.say(modelData.summary) + (modelData.summary !== "" ? "\n" : "") + language.say(modelData.sourceName)
                            + (modelData.alsoFlathub ? " · " + qsTr("also on Flathub") : "")
                            // Among apps to install, one that only opens says why.
                            + (modelData.installed && !card.removing ? " · " + qsTr("Already installed") : "")
                    ticked: results.deciding && card.picked.key === modelData.key
                    faded: results.deciding && !ticked
                    button: results.deciding ? "" : card.removing ? qsTr("Remove") : modelData.installed ? qsTr("Open") : qsTr("Install")
                    Accessible.name: (card.removing ? qsTr("Remove %1") : modelData.installed ? qsTr("Open %1") : qsTr("Install %1")).arg(modelData.name)
                    onClicked: card.removing ? card.job.remove(modelData.key)
                             : modelData.installed ? card.job.openApp(modelData.key) : card.job.install(modelData.key)
                }
            }
        }
    }
    NoteTile {
        visible: card.stage === "results" && card.results.some(r => r.source === "shelf" && (card.removing || !r.installed))
        text: card.yours ? qsTr("Apps from %1 need your password, once per app.").arg(language.say(card.job.shelf))
                         : qsTr("Apps from %1 need your password.").arg(language.say(card.job.shelf))
    }
    // Nothing of the person's yet: what would be here.
    Tile {
        visible: card.stage === "results" && card.yours && card.results.length === 0
        title: qsTr("What shows here")
        CardRow { icon: Icons.download; title: qsTr("Apps you install"); detail: qsTr("From %1 or Flathub").arg(language.say(card.job.shelf)) }
        CardRow { icon: Icons.globe; title: qsTr("Web apps"); detail: qsTr("Sites you added from the browser") }
        CardRow { icon: Icons.phone; title: qsTr("Android apps"); detail: qsTr("Where this computer runs them") }
    }

    // What adding the app store brings.
    Tile {
        objectName: "storeParts"
        visible: card.stage === "store" && card.job.storeMissing
        title: qsTr("What it adds")
        CardRow {
            icon: Icons.apps
            title: "Discover"
            detail: qsTr("The app store window, in your apps")
        }
        CardRow {
            icon: Icons.globe
            title: "Flathub"
            detail: qsTr("Where most apps come from, kept apart from the system")
        }
    }
    TileGrid {
        visible: card.stage === "store" && card.job.storeMissing
        FactTile { icon: Icons.shield; title: qsTr("Restore point first"); detail: qsTr("So you can go back"); tone: theme.good }
        FactTile { icon: Icons.lock; title: qsTr("Needs your password"); detail: qsTr("Once") }
    }

    // Without the app store only the system's own shelf is searched: most
    // apps live on Flathub, so the results offer it.
    Tile {
        objectName: "storeOffer"
        visible: card.stage === "results" && !card.removing && !card.yours && card.job.storeMissing
        CardRow {
            objectName: "storeOfferPill"
            icon: Icons.globe
            title: qsTr("Most apps come from the app store")
            detail: qsTr("This computer doesn't have it yet.")
            button: qsTr("Add the app store")
            onClicked: card.job.askStore()
        }
    }

    CardRow {
        visible: card.stage === "installing" || card.stage === "removing" || (card.stage === "confirm" && !card.yours)
        icon: card.sign(card.picked)
        appIcon: card.picked.icon || ""
        title: card.picked.name || ""
        detail: [card.picked.summary, card.picked.sourceName].filter(part => part).map(part => language.say(part)).join("\n")
    }
    Tile {
        visible: card.stage === "done" || card.stage === "removed"
        title: qsTr("Next")
        CardRow {
            visible: !card.yours
            icon: Icons.apps
            title: qsTr("Your apps")
            detail: qsTr("Everything you added, biggest first")
            button: qsTr("Show them")
            onClicked: card.job.listYours()
        }
        CardRow {
            icon: Icons.undo
            title: qsTr("What changed")
            detail: qsTr("%1 is on today's list, with its way back").arg(card.picked.name)
            button: qsTr("Show it")
            onClicked: helpers.openChore("changes")
        }
    }
    LogTile {
        body: card.stage === "done" || card.stage === "removed" || card.stage === "added" || card.stage === "failed" ? card.job.log : ""
    }
}
