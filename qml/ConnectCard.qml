// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "Icons.js" as Icons

// The Connect a device card: what can be connected, each opening the
// desktop's own settings page for it, which does the pairing or adding
// (src/app/ConnectDevice.h).
CardFrame {
    id: card
    objectName: "connectCard"
    readonly property var job: helpers.device
    readonly property string stage: card.job.stage
    hue: "blue"

    function glyph(id) {
        switch (id) {
        case "bluetooth": return Icons.bluetooth
        case "phone": return Icons.phone
        case "printer": return Icons.printer
        case "screen": return Icons.screen
        case "controller": return Icons.gamepad
        }
        return Icons.plug
    }

    CardHead {
        headingObjectName: "connectHeading"
        tone: card.tone
        icon: Icons.plug
        heading: card.stage === "nothing" ? "Nothing to set up here" : "What are you connecting?"
        sub: card.stage === "nothing" ? "This computer has none of the settings pages for devices."
                                      : "Each opens its own settings, where you pair it or add it."
    }

    Column {
        objectName: "connectChoices"
        visible: card.stage === "ready"
        width: card.innerWidth
        spacing: 4
        Repeater {
            model: card.stage === "ready" ? card.job.choices : []
            CardRow {
                required property var modelData
                objectName: "connect-" + modelData.id
                width: card.innerWidth
                icon: card.glyph(modelData.id)
                tone: card.tone
                title: modelData.title
                detail: modelData.detail
                opens: true
                onClicked: card.job.open(modelData.id)
            }
        }
    }

    Flow {
        width: card.innerWidth
        spacing: 8
        Pill {
            objectName: "connectClose"
            implicitHeight: 40
            padding: 16
            fontSize: 14
            text: "Close"
            onClicked: card.job.close()
        }
    }
}
