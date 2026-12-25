// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Install an app card: what the person needs, the apps for it with where
// each comes from, and one tap to install one; or, asked to remove an app, the
// installed apps that fit, and a yes before one is removed; or, as Your apps,
// the apps the person added, biggest first; or, as Add the app store, what
// adding Discover and Flathub brings, and a yes (src/app/AppInstall.h).
CardFrame {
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
    readonly property string removeWords: (card.job.takesPoints ? "A restore point is taken first, and only this app is removed."  // not translated: a second reader first
                                                                : "This computer doesn't take restore points. Only this app is removed.")  // not translated: a second reader first
                                          + " If another app needs it, nothing is removed."  // not translated: a second reader first
    // Stopped before anything changed: no restore point could be taken.
    readonly property bool pointless: card.stage === "failed" && card.job.pointsState !== ""
    hue: card.pointless ? "amber" : card.stage === "failed" && !card.carrying ? "coral" : "violet"

    function search(text) {
        if (text.trim() !== "")
            card.job.search(text)
    }

    CardHead {
        headingObjectName: "installHeading"
        tone: card.tone
        icon: card.stage === "done" || card.stage === "removed" || card.stage === "added" ? Icons.check : card.stage === "failed" && !card.carrying ? Icons.alert
            : card.yours && card.stage !== "confirm" ? Icons.apps : card.removing ? Icons.trash : Icons.download
        spinning: false
        heading: {
            switch (card.stage) {
            case "searching": return card.yours ? qsTr("Your apps") : qsTr("Looking for %1").arg(card.job.query)
            case "results":
                if (card.yours)
                    return card.results.length === 0 ? qsTr("No apps you added") : qsTr("Your apps")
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
                                                : (card.removing ? qsTr("Removing %1 carries on by itself")
                                                                 : qsTr("Installing %1 carries on by itself")).arg(card.picked.name)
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
                         : card.results.length === 1 ? qsTr("1 app you added takes %1. Biggest first.").arg(language.say(card.job.yoursSize))
                         : qsTr("%1 apps you added take %2. Biggest first.").arg(card.results.length).arg(language.say(card.job.yoursSize))
                if (card.removing)
                    return card.results.length === 0 ? qsTr("Try its name as the app menu shows it. Parts the system needs aren't listed.")
                                                     : qsTr("Tap the one to remove. Nothing is removed until you say yes.")
                return card.results.length === 0 ? qsTr("Try other words, such as what you want to do with it.")
                                                 : qsTr("Apps from %1 come first: they update with the rest of the computer.").arg(language.say(card.job.shelf))
            case "confirm": return card.yours && card.picked.size !== "" ? qsTr("%1 comes free.").arg(language.say(card.picked.size)) : card.picked.source === "shelf"
                                   ? card.removeWords
                                   : card.picked.source === "web" ? "It opens: tap ⋮ at its top right, then Uninstall. The website and your sign-in stay."  // not translated: a second reader first
                                   : card.picked.source === "android" ? "Android removes it, with what it kept on this computer. Android starts for a moment if it isn't running."  // not translated: a second reader first
                                   : "It's removed from Flathub's apps on this computer. Its own settings stay."  // not translated: a second reader first
            case "installing": return card.picked.source === "shelf" ? "From " + card.job.shelf + (card.job.takesPoints ? ", with a restore point first." : ". This computer doesn't take restore points.")  // not translated: a second reader first
                                                                    : qsTr("From Flathub.")
            case "removing": return qsTr("You can keep working.")
            case "done": return qsTr("It's in the app menu now.")
            case "removed": return card.yours ? qsTr("To have it back, install it again from Install an app.")
                                              : qsTr("To have it back, install it again from this card.")
            case "store": return card.job.storeMissing
                                 ? qsTr("Adding it lets you get apps like Spotify, Zoom and Steam with one tap, here or in Discover.")
                                 : qsTr("Discover is in your apps, with Flathub's apps in it.")
            case "adding": return qsTr("This takes a minute or two on a good connection. You can keep working.")
            case "added": return qsTr("Discover is in your apps, and Install an app now finds Flathub's apps too.")
            case "failed": return card.carrying ? qsTr("It keeps going with this card closed. What changed shows when it's done.") : card.job.pointsState === "repaired" ? pointsAsk.sub : language.say(card.job.why)
            }
            return ""
        }
    }

    // What the person needs, in their words.
    Rectangle {
        visible: !card.yours && !card.store && (card.stage === "asking" || card.stage === "results" || (card.stage === "failed" && !card.pointless))
        width: card.innerWidth
        height: 44
        radius: 22
        color: theme.inset
        border.width: 1
        border.color: queryField.activeFocus ? card.tone : theme.hairline
        Behavior on border.color { ColorAnimation { duration: 140 } }
        Icon {
            id: lens
            anchors.left: parent.left
            anchors.leftMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18
            path: Icons.search
            color: theme.quiet
        }
        TextInput {
            id: queryField
            objectName: "installField"
            anchors.left: lens.right
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            clip: true
            text: card.job.query
            color: theme.text
            selectionColor: theme.palette.highlight
            selectedTextColor: theme.palette.highlightedText
            font.pixelSize: 16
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
    }

    // Ways to start, while nothing is asked yet.
    Flow {
        visible: card.stage === "asking" && !card.removing
        width: card.innerWidth
        spacing: 8
        Repeater {
            // The lists of apps are searched in English.
            model: [{ text: qsTr("PDF editor"), query: "PDF editor", hue: "violet" },
                    { text: qsTr("Photo editor"), query: "Photo editor", hue: "pink" },
                    { text: qsTr("Video player"), query: "Video player", hue: "coral" },
                    { text: qsTr("Office suite"), query: "Office suite", hue: "blue" },
                    { text: qsTr("Password manager"), query: "Password manager", hue: "green" }]
            Rectangle {
                height: 36
                width: ideaText.implicitWidth + 30
                radius: 18
                color: ideaArea.pressed ? theme.soft(theme.hue(modelData.hue), 0.30) : theme.soft(theme.hue(modelData.hue))
                Accessible.role: Accessible.Button
                Accessible.name: modelData.text
                Text {
                    id: ideaText
                    anchors.centerIn: parent
                    textFormat: Text.PlainText
                    text: modelData.text
                    color: theme.text
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }
                MouseArea {
                    id: ideaArea
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: card.search(modelData.query)
                }
            }
        }
    }

    // Searching: soft bars where the apps will be.
    Column {
        visible: card.stage === "searching"
        width: card.innerWidth
        spacing: 8
        Repeater {
            model: 3
            Rectangle {
                width: card.innerWidth
                height: 56; radius: theme.cardRadius
                color: theme.inset
                SequentialAnimation on opacity {
                    loops: Animation.Infinite
                    NumberAnimation { from: 0.5; to: 1; duration: 700; easing.type: Easing.InOutSine }
                    NumberAnimation { from: 1; to: 0.5; duration: 700; easing.type: Easing.InOutSine }
                }
            }
        }
    }

    // A slow search says it is still at it, after a few seconds.
    Text {
        objectName: "stillLooking"
        visible: card.stage === "searching" && stillTimer.slow
        width: card.innerWidth
        wrapMode: Text.WordWrap
        textFormat: Text.PlainText
        text: card.yours || card.removing ? qsTr("Still looking at the apps on this computer…")
                                          : qsTr("Still looking in %1 and Flathub…").arg(language.say(card.job.shelf))
        color: theme.quiet
        font.pixelSize: 13
        Timer {
            id: stillTimer
            property bool slow: false
            interval: 3000
            running: card.stage === "searching"
            onRunningChanged: slow = false
            onTriggered: slow = true
        }
    }

    Column {
        objectName: "installResults"
        visible: card.stage === "results" && card.results.length > 0
        width: card.innerWidth
        spacing: 8
        Repeater {
            model: card.stage === "results" ? card.results : []
            CardRow {
                objectName: "install-" + index
                tone: modelData.source === "shelf" ? card.tone : theme.hue("teal")
                icon: modelData.source === "shelf" ? Icons.box : modelData.source === "android" ? Icons.phone : Icons.globe
                appIcon: modelData.icon
                title: modelData.name
                // Where each came from, only when they don't all come from
                // the same place.
                detail: card.yours ? (card.results.some(r => r.source !== card.results[0].source) ? language.say(modelData.sourceName) : "")
                      : language.say(modelData.summary) + (modelData.summary !== "" ? "\n" : "") + language.say(modelData.sourceName)
                        + (modelData.alsoFlathub ? " · " + qsTr("also on Flathub") : "")
                // What a tap does, as a button; Your apps' size in quiet
                // words before it. The whole row is the button's tap.
                trailing: card.yours ? language.say(modelData.size) : ""
                button: card.removing ? qsTr("Remove") : modelData.installed ? qsTr("Open") : qsTr("Install")
                Accessible.name: (card.removing ? qsTr("Remove %1") : modelData.installed ? qsTr("Open %1") : qsTr("Install %1")).arg(modelData.name)
                onClicked: card.removing ? card.job.remove(modelData.key)
                         : modelData.installed ? card.job.openApp(modelData.key) : card.job.install(modelData.key)
            }
        }
    }

    // What adding the app store brings.
    Column {
        objectName: "storeParts"
        visible: card.stage === "store" && card.job.storeMissing
        width: card.innerWidth
        spacing: 8
        CardRow {
            tone: card.tone
            icon: Icons.apps
            title: "Discover"
            detail: qsTr("The app store window, in your apps")
        }
        CardRow {
            tone: theme.hue("teal")
            icon: Icons.globe
            title: "Flathub"
            detail: qsTr("Where most apps come from, kept apart from the system")
        }
    }

    CardFact {
        visible: card.stage === "store" && card.job.storeMissing
        icon: Icons.lock
        label: "A restore point is taken first. The system asks for your password once."  // not translated: a second reader first
    }

    // Without the app store only the system's own shelf is searched: most
    // apps live on Flathub, so the results offer it.
    Rectangle {
        objectName: "storeOffer"
        visible: card.stage === "results" && !card.removing && !card.yours && card.job.storeMissing
        width: card.innerWidth
        height: offerRow.implicitHeight + 24
        radius: theme.cardRadius
        color: theme.inset
        Row {
            id: offerRow
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 32
            spacing: 12
            Text {
                width: parent.width - offerPill.width - parent.spacing
                anchors.verticalCenter: parent.verticalCenter
                wrapMode: Text.WordWrap
                text: qsTr("Most apps come from the app store, and this computer doesn't have it yet.")
                color: theme.quiet
                font.pixelSize: 14
                lineHeight: 1.3
            }
            Pill {
                id: offerPill
                objectName: "storeOfferPill"
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: 40
                padding: 16
                fontSize: 15
                filled: true
                tone: card.tone
                toneInk: theme.hueInk
                text: qsTr("Add the app store")
                onClicked: card.job.askStore()
            }
        }
    }

    // The app a yes removes, as Your apps listed it.
    CardRow {
        objectName: "yoursPicked"
        visible: card.yours && card.stage === "confirm"
        tone: card.picked.source === "shelf" ? card.tone : theme.hue("teal")
        icon: card.picked.source === "shelf" ? Icons.box : card.picked.source === "android" ? Icons.phone : Icons.globe
        appIcon: card.picked.icon || ""
        title: card.picked.name || ""
        detail: card.picked.source === "shelf"
                ? card.removeWords
                : card.picked.source === "web" ? "A web app. It opens: tap ⋮ at its top right, then Uninstall. The website and your sign-in stay."  // not translated: a second reader first
                : card.picked.source === "android" ? "An Android app. Android removes it, with what it kept on this computer."  // not translated: a second reader first
                : "From Flathub. Its own settings stay."  // not translated: a second reader first
        trailing: language.say(card.picked.size || "")
    }

    CardFact {
        visible: card.stage === "results" && card.results.some(r => r.source === "shelf" && (card.removing || !r.installed))
        icon: Icons.lock
        label: card.yours ? qsTr("Apps from %1 need your password, once per app").arg(language.say(card.job.shelf))
                          : qsTr("Apps from %1 need your password").arg(language.say(card.job.shelf))
    }

    CardProgress {
        visible: card.stage === "installing" || card.stage === "removing" || card.stage === "adding"
        barObjectName: "installProgress"
        tone: card.tone
        done: card.job.done
        total: card.job.total
        now: language.say(card.job.now)
    }

    Fold {
        width: card.innerWidth
        title: qsTr("Show what it did")
        body: card.stage === "done" || card.stage === "removed" || card.stage === "added" || card.stage === "failed" ? card.job.log : ""
    }

    RestorePointChoice {
        id: pointsAsk
        job: card.job
        tone: card.tone
        visible: card.pointless
    }

    Flow {
        width: card.innerWidth
        spacing: 10
        visible: !card.job.busy && !card.pointless
        Pill {
            objectName: "openApp"
            visible: card.stage === "done"
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            iconPath: Icons.external
            text: qsTr("Open %1").arg(card.picked.name)
            onClicked: card.job.openApp()
        }
        Pill {
            objectName: "addStore"
            visible: card.stage === "store" && card.job.storeMissing
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            iconPath: Icons.download
            text: qsTr("Add the app store")
            onClicked: card.job.addStore()
        }
        Pill {
            objectName: "openStore"
            visible: card.stage === "added" || (card.stage === "store" && !card.job.storeMissing)
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            iconPath: Icons.external
            text: qsTr("Open Discover")
            onClicked: card.job.openStore()
        }
        Pill {
            visible: card.stage === "asking"
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: card.tone
            toneInk: theme.hueInk
            enabled: queryField.text.trim() !== ""
            iconPath: Icons.search
            text: card.removing ? qsTr("Find it") : qsTr("Find apps")
            onClicked: card.search(queryField.text)
        }
        Pill {
            objectName: "confirmRemove"
            visible: card.stage === "confirm"
            implicitHeight: 44
            padding: 16
            fontSize: 16
            filled: true
            tone: theme.bad
            toneInk: theme.hueInk
            iconPath: Icons.trash
            text: qsTr("Remove")
            onClicked: card.job.confirmRemove()
        }
        Pill {
            visible: card.stage === "confirm"
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: card.yours ? qsTr("Keep it") : qsTr("Back")
            onClicked: card.job.back()
        }
        Pill {
            visible: card.stage === "done"
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Find another")
            onClicked: card.job.ask()
        }
        Pill {
            objectName: "backToYours"
            visible: card.yours && (card.stage === "removed" || card.stage === "failed")
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Back to your apps")
            onClicked: card.job.listYours()
        }
        Pill {
            objectName: "removeInstead"
            visible: card.stage === "asking" && !card.removing
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Remove an app instead")
            onClicked: card.job.askRemove()
        }
        Pill {
            objectName: "stopWaiting"
            visible: card.stage === "removing" && card.picked.source === "web"
            implicitHeight: 44
            padding: 16
            fontSize: 15
            text: qsTr("Stop waiting")
            onClicked: card.job.stopWaiting()
        }
        Pill {
            objectName: "installClose"
            implicitHeight: 44
            padding: 16
            fontSize: 15
            visible: card.stage !== "confirm"
            text: card.stage === "asking" || card.stage === "results" || card.stage === "store" ? qsTr("Not now")
                : card.stage === "added" ? qsTr("Done") : qsTr("Close")
            onClicked: card.job.close()
        }
    }
}
