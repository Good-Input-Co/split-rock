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
    readonly property string removeWords: (card.job.takesPoints ? "A restore point is taken first. Only this app goes, with its settings for the whole computer; your own stay."
                                                                : "This computer doesn't take restore points. Only this app goes, with its settings for the whole computer; your own stay.")
                                          + " If another app needs it, nothing is removed."
    // What made the picked app is gone, so only what it left can be cleared.
    readonly property bool leftover: card.picked.leftover === true
    readonly property string maker: card.picked.source === "android" ? "Waydroid, which runs Android apps," : "The browser that made it"
    // Stopped before anything changed: no restore point could be taken.
    readonly property bool pointless: card.stage === "failed" && card.job.pointsState !== ""

    readonly property bool typing: !card.yours && !card.store && (card.stage === "asking" || card.stage === "results" || (card.stage === "searching" && card.job.flathub === "looking") || (card.stage === "failed" && !card.pointless))
    function sign(app) {
        return app.source === "shelf" ? Icons.box : app.source === "android" ? Icons.phone : Icons.globe
    }

    // One app in a list of results: the one after "from" others.
    component AppCell: GridCell {
        required property int index
        property int from: 0
        readonly property var app: card.results[from + index] || ({})
        objectName: "install-" + (from + index)
        icon: card.sign(app)
        appIcon: app.icon || ""
        title: app.name || ""
        // Where each came from, only when they don't all come from the same
        // place.
        detail: card.yours ? [app.size, card.results.some(r => r.source !== card.results[0].source) ? app.sourceName : ""].filter(part => part).join(" · ")
              : (app.summary ? app.summary + "\n" : "") + (app.sourceName || "")
                // Among apps to install, one that only opens says why.
                + (app.installed && !card.removing ? " · Already installed" : "")
        ticked: results.deciding && card.picked.key === app.key
        faded: results.deciding && !ticked
        button: results.deciding ? "" : card.removing ? "Remove" : app.installed ? "Open" : "Install"
        Accessible.name: (card.removing ? "Remove " : app.installed ? "Open " : "Install ") + title
        onClicked: card.removing ? card.job.remove(app.key)
                 : app.installed ? card.job.openApp(app.key) : card.job.install(app.key)
    }

    function search(text) {
        if (text.trim() !== "")
            card.job.search(text)
    }

    headingName: "installHeading"
    heading: {
        switch (card.stage) {
        case "searching": return card.yours ? "Your apps" : "Looking for " + card.job.query
        case "results":
            if (card.yours)
                return card.results.length === 0 ? "No apps you added" : card.results.length === 1 ? "1 app you added" : card.results.length + " apps you added"
            if (card.removing)
                return card.results.length === 0 ? "Nothing installed fits “" + card.job.query + "”"
                                                 : "Remove which app?"
            return card.results.length === 0 ? "Nothing found for “" + card.job.query + "”"
                                             : "Apps for “" + card.job.query + "”"
        case "confirm": return card.leftover ? "Clear what's left of " + card.picked.name + "?" : "Remove " + card.picked.name + "?"
        case "installing": return "Installing " + card.picked.name
        case "removing": return "Removing " + card.picked.name
        case "done": return card.picked.name + " is installed"
        case "removed": return card.picked.name + " is removed"
        case "store": return card.job.storeMissing ? "This computer has no app store yet" : "This computer has the app store"
        case "adding": return "Adding the app store"
        case "added": return "The app store is added"
        case "failed": return card.carrying ? (card.store ? "Adding the app store" : card.removing ? "Removing " + card.picked.name
                                               : "Installing " + card.picked.name) + " carries on by itself"
                            : card.pointless ? pointsAsk.heading
                            : card.store ? "Adding the app store didn't finish"
                            : card.picked.gone ? card.picked.name + " is already gone"
                            : card.removing ? "Removing didn't finish" : "Installing didn't finish"
        }
        return card.removing ? "Remove an app" : "Install an app"
    }
    sub: {
        switch (card.stage) {
        case "asking": return card.removing ? "Say which app, and " + productName + " finds it on this computer."
                                            : "Say what you need, and " + productName + " finds the apps for it."
        case "searching": return card.job.flathub === "looking" ? "Nothing from " + card.job.shelf + (card.removing ? " fits" : "") + ", so Flathub is next. The first look of the day takes longer."
                               : card.yours ? "Looking at the apps you added." : card.removing ? "Among the apps installed on this computer."
                                               : "From " + card.job.shelf + " and Flathub."
        case "results":
            if (card.yours)
                return card.results.length === 0 ? "Apps you install from " + card.job.shelf + " or Flathub, web apps and Android apps show here."
                     : "They take " + card.job.yoursSize + ". Pick one to remove it. Nothing goes until you say yes."
            if (card.removing)
                return card.results.length === 0 ? "Try its name as the app menu shows it. Parts the system needs aren't listed."
                                                 : "Pick the one to remove. Nothing is removed until you say yes."
            // Where the page opens, whatever is under the rows. Each is short, so
            // the rows stay put as one takes the other's place.
            if (card.job.flathub === "looking")
                return "Still looking in Flathub. More may come under these."
            if (card.job.flathub !== "" && card.job.first > 0 && !card.removing)
                return "Apps from " + card.job.shelf + " update with the rest of the computer."
            return card.results.length === 0 ? "Try other words, such as what you want to do with it."
                                             : "Apps from " + card.job.shelf + " come first: they update with the rest of the computer."
        case "confirm": return card.leftover ? card.maker + " isn't on this computer any more, so only a shortcut is left." : (card.yours && card.picked.size !== "" ? card.picked.size + " comes free. " : "") + (card.picked.source === "shelf"
                               ? card.removeWords
                               : card.picked.source === "web" ? "It opens: press ⋮ at its top right, then Uninstall. The website and your sign-in stay."
                               : card.picked.source === "android" ? "Android removes it, with what it kept on this computer. Android starts for a moment if it isn't running."
                               : "It's from Flathub, and its own settings stay. To have it back, install it again.")
        case "installing": return card.picked.source === "shelf" ? "From " + card.job.shelf + (card.job.takesPoints ? ", with a restore point first." : ". This computer doesn't take restore points.")
                                                                : "From Flathub."
        case "removing": return "You can keep working."
        case "done": return "It's in the app menu now."
        case "removed": return card.leftover ? "Its shortcut is cleared. Undo is in What changed, if you want it back."
                             : card.picked.source === "web" ? "To have it back, open its website and install it from the browser's menu."
                             : card.picked.source === "android" ? "To have it back, install it again from Android's app store."
                             : card.yours ? "To have it back, install it again from Install an app."
                                          : "To have it back, install it again from this card."
        case "store": return card.job.storeMissing
                             ? "Adding it lets you get apps like Spotify, Zoom and Steam in one press, here or in Discover."
                             : "Discover is in your apps, with Flathub's apps in it."
        case "adding": return "This takes a minute or two on a good connection. You can keep working."
        case "added": return "Discover is in your apps, and Install an app now finds Flathub's apps too."
        case "failed": return card.carrying ? "It keeps going with this card closed. What changed shows when it's done." : card.job.pointsState === "repaired" ? pointsAsk.sub : card.job.why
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
        now: card.job.now
    }
    buttons: {
        if (card.pointless)
            return pointsAsk.buttons
        if (card.job.busy)
            return card.stage === "removing" && card.picked.source === "web" && !card.leftover ? [{ name: "stopWaiting", text: "Stop waiting" }] : []
        const close = { name: "installClose", text: card.stage === "asking" || card.stage === "store" ? "Not now" : card.stage === "added" ? "Done" : "Close" }
        const openStore = { name: "openStore", text: "Open Discover", main: true }, back = { name: "backToYours", text: "Back to your apps", main: true }
        switch (card.stage) {
        case "asking": return [{ name: "findApps", text: card.removing ? "Find it" : "Find apps", main: true, off: queryField.text.trim() === "" }, close]
        case "results": return card.yours ? [{ name: "installInstead", text: "Install an app" }, close] : [close]
        case "confirm": return [{ name: "confirmRemove", text: card.leftover ? "Clear the shortcut" : "Remove " + card.picked.name, main: true }, { name: "keepApp", text: card.yours ? "Keep it" : "Back" }]
        case "done": return [{ name: "openApp", text: "Open " + card.picked.name, main: true }, { name: "findAnother", text: "Find another" }, close]
        case "store": return [card.job.storeMissing ? { name: "addStore", text: "Add the app store", main: true } : openStore, close]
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
            Accessible.name: "What do you need?"
            onAccepted: card.search(text)
            Component.onCompleted: if (card.stage === "asking") forceActiveFocus()
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                elide: Text.ElideRight
                visible: queryField.text === ""
                textFormat: Text.PlainText
                text: card.removing ? "Which app? Its name, as the app menu shows it" : "What do you need? A PDF editor, a photo app…"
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
            Accessible.name: "Clear"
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
        title: "Or pick one of these"
        TileGrid {
            Repeater {
                model: [{ text: "Photo editor", what: "Crop, fix and draw on pictures", icon: Icons.image },
                        { text: "PDF editor", what: "Fill in, sign and rearrange pages", icon: Icons.file },
                        { text: "Office suite", what: "Documents, sheets and slides", icon: Icons.layers },
                        { text: "Video player", what: "Films and clips of any kind", icon: Icons.watch },
                        { text: "Password manager", what: "One place for every sign-in", icon: Icons.key },
                        { text: "E-book reader", what: "Books you already have", icon: Icons.book }]
                GridCell {
                    required property var modelData
                    icon: modelData.icon
                    title: modelData.text
                    detail: modelData.what
                    acts: true
                    onClicked: card.search(modelData.text)
                }
            }
        }
    }
    Tile {
        visible: card.stage === "asking" && !card.removing
        title: "Already have it?"
        CardRow {
            objectName: "removeInstead"
            icon: Icons.trash
            title: "Remove an app instead"
            detail: "Say which, and " + productName + " finds it on this computer"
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
        text: card.job.flathub === "looking" ? "Still looking in Flathub…"
                : card.yours || card.removing ? "Still looking at the apps on this computer…"
                                          : "Still looking in " + card.job.shelf + "…"
        Timer {
            id: stillTimer
            property bool slow: false
            interval: 3000
            running: card.stage === "searching"
            // It stops running as it goes off, which must not undo it.
            onRunningChanged: if (running) slow = false
            onTriggered: slow = true
        }
    }

    // What clearing takes, and what it leaves.
    TileGrid {
        objectName: "leftoverParts"
        visible: card.stage === "confirm" && card.leftover
        FactTile {
            icon: Icons.trash
            title: card.picked.leftIcons > 0 ? "Its shortcut and icons go" : "Its shortcut goes"
            detail: "Nothing else on this computer"
        }
        FactTile { icon: Icons.undo; title: "Can be put back"; detail: "With Undo in What changed"; tone: theme.good }
        FactTile {
            visible: card.picked.source === "web"
            icon: Icons.globe
            title: "Your account stays"
            detail: "The website isn't touched"
        }
    }

    Tile {
        id: results
        objectName: "installResults"
        // Your apps stay in view while one is about to go, with a tick on it.
        readonly property bool deciding: card.yours && card.stage === "confirm"
        visible: (card.stage === "results" || deciding) && card.job.first > 0
        title: card.yours ? "Biggest first" : ""
        TileGrid {
            least: card.yours ? 300 : 330
            // By count and not by the list: a list that grows makes every row
            // anew, and one being pressed would be gone from under the finger.
            Repeater {
                model: results.visible ? card.job.first : 0
                AppCell { }
            }
        }
    }
    NoteTile {
        visible: card.stage === "results" && card.results.some(r => r.source === "shelf" && (card.removing || !r.installed))
        text: card.yours ? "Apps from " + card.job.shelf + " need your password, once per app."
                         : "Apps from " + card.job.shelf + " need your password."
    }
    // Flathub answers after the system's own shelf, and its apps go here,
    // under everything already shown.
    LookingTile {
        objectName: "flathubLooking"
        visible: card.stage === "results" && card.job.flathub === "looking"
        title: "Still looking in Flathub…"
        rows: 2
    }
    Tile {
        id: fromFlathub
        objectName: "flathubResults"
        visible: card.stage === "results" && card.results.length > card.job.first
        title: "From Flathub"
        TileGrid {
            least: 330
            Repeater {
                model: fromFlathub.visible ? card.results.length - card.job.first : 0
                AppCell { from: card.job.first }
            }
        }
    }
    NoteTile {
        objectName: "flathubNote"
        visible: card.stage === "results" && !card.job.storeMissing && (card.job.flathub === "failed" || (card.job.flathub === "done" && card.job.first > 0 && card.results.length === card.job.first))
        text: card.job.flathub === "failed" ? "Flathub couldn't be looked through. Check the internet connection, then search again."
            : card.removing ? "Nothing more from Flathub fits." : "Flathub has nothing more for this."
    }
    // Nothing of the person's yet: what would be here.
    Tile {
        visible: card.stage === "results" && card.yours && card.results.length === 0
        title: "What shows here"
        CardRow { icon: Icons.download; title: "Apps you install"; detail: "From " + card.job.shelf + " or Flathub" }
        CardRow { icon: Icons.globe; title: "Web apps"; detail: "Sites you added from the browser" }
        CardRow { icon: Icons.phone; title: "Android apps"; detail: "Where this computer runs them" }
    }

    // What adding the app store brings.
    Tile {
        objectName: "storeParts"
        visible: card.stage === "store" && card.job.storeMissing
        title: "What it adds"
        CardRow {
            icon: Icons.apps
            title: "Discover"
            detail: "The app store window, in your apps"
        }
        CardRow {
            icon: Icons.globe
            title: "Flathub"
            detail: "Where most apps come from, kept apart from the system"
        }
    }
    TileGrid {
        visible: card.stage === "store" && card.job.storeMissing
        FactTile { icon: Icons.shield; title: "Restore point first"; detail: "So you can go back"; tone: theme.good }
        FactTile { icon: Icons.lock; title: "Needs your password"; detail: "Once" }
    }

    // Without the app store only the system's own shelf is searched: most
    // apps live on Flathub, so the results offer it.
    Tile {
        objectName: "storeOffer"
        visible: card.stage === "results" && !card.removing && !card.yours && card.job.storeMissing
        CardRow {
            objectName: "storeOfferPill"
            icon: Icons.globe
            title: "Most apps come from the app store"
            detail: "This computer doesn't have it yet."
            button: "Add the app store"
            onClicked: card.job.askStore()
        }
    }

    CardRow {
        visible: card.stage === "installing" || card.stage === "removing" || (card.stage === "confirm" && !card.yours)
                 || (card.stage === "failed" && card.removing && card.picked.installed === true && !card.picked.gone)
        icon: card.sign(card.picked)
        appIcon: card.picked.icon || ""
        title: card.picked.name || ""
        detail: [card.picked.summary, card.picked.sourceName].filter(part => part).join("\n")
    }
    Tile {
        // What changed lists no web or Android app that was removed the usual
        // way, so nothing points there for one.
        readonly property bool listed: card.stage === "done" || card.leftover || (card.picked.source !== "web" && card.picked.source !== "android")
        id: next
        visible: card.stage === "done" || (card.stage === "removed" && (listed || !card.yours))
        title: "Next"
        CardRow {
            visible: !card.yours
            icon: Icons.apps
            title: "Your apps"
            detail: "Everything you added, biggest first"
            button: "Show them"
            onClicked: card.job.listYours()
        }
        CardRow {
            visible: next.listed
            icon: Icons.undo
            title: "What changed"
            detail: card.picked.name + " is on today's list, with its way back"
            button: "Show it"
            onClicked: helpers.openChore("changes")
        }
    }
    LogTile {
        body: card.stage === "done" || card.stage === "removed" || card.stage === "added" || card.stage === "failed" ? card.job.log : ""
    }
}
