// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import "qrc:/goodinput/scene"

// What changed's picture: the last two weeks on the kitchen calendar, today
// the last of them, with a dot for each change on its day. A day that has any
// can be picked.
ScenePicture {
    id: scene
    room: "changes"
    windows: [{ x: -330, y: -70, width: 210, height: 170, view: Qt.rect(29.4, 0, 370.6, 300), high: Qt.point(118, 66) }]
    light: [Qt.rect(-40, -20, 110, 120), Qt.rect(280, 40, 110, 120)]
    lamp: true
    // The colours of each day's changes, by its date as yyyy-MM-dd.
    property var marks: ({})
    property string picked: ""
    signal dayPicked(string date)

    // Looked at again with the day outside.
    readonly property var days: {
        const today = scene.day ? new Date() : null, days = []
        for (let back = 13; back >= 0; --back)
            days.push(new Date(today.getFullYear(), today.getMonth(), today.getDate() - back))
        return days
    }
    function month(date) { return date.toLocaleDateString(Qt.locale(), "MMMM") }

    SceneLayer { picture: scene; name: "page"; box: Qt.rect(10, -102, 292, 390) }
    Lake {
        x: 24; y: -42; width: 252; height: 118
        clock: scene.clock
        zoom: scene.unit
        view: Qt.rect(90, 60.4, 340, 159.2)
        high: Qt.point(150, 96)
    }
    SceneLayer { picture: scene; name: "rings"; box: Qt.rect(10, -60, 284, 342) }
    Text {
        x: 28; y: 80
        width: 244
        elide: Text.ElideRight
        textFormat: Text.PlainText
        text: scene.month(scene.days[0]) === scene.month(scene.days[13]) ? scene.month(scene.days[13]) : qsTr("%1 and %2", "two months").arg(scene.month(scene.days[0])).arg(scene.month(scene.days[13]))
        color: "#C2553D"
        font.pixelSize: 20
        font.weight: Font.Bold
    }
    Repeater {
        model: 7
        Text {
            required property int index
            x: 20 + index * 36; y: 109
            width: 36
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: scene.days[index].toLocaleDateString(Qt.locale(), "ddd").charAt(0).toUpperCase()
            color: "#6b6b78"
            font.pixelSize: 13
            font.weight: Font.Bold
        }
    }
    Repeater {
        model: 14
        Rectangle {
            id: cell
            required property int index
            readonly property date date: scene.days[index]
            readonly property string name: Qt.formatDate(date, "yyyy-MM-dd")
            readonly property string day: date.toLocaleDateString(Qt.locale(), qsTr("dddd, MMMM d", "how a day is written"))
            readonly property var dots: scene.marks[name] || []
            readonly property bool on: scene.picked === name
            objectName: "day-" + name
            // Clear of the page's edge at 278 and of its turned corner.
            x: 22 + index % 7 * 36
            y: 134 + Math.floor(index / 7) * 64
            width: 32
            height: 56
            radius: 7
            color: on ? "#141414" : dots.length === 0 ? "transparent" : over.containsMouse ? "#D5D5E2" : "#E4E4EE"
            Accessible.role: Accessible.Button
            Accessible.name: dots.length === 1 ? qsTr("%1, 1 change").arg(day) : qsTr("%1, %2 changes").arg(day).arg(dots.length)
            Accessible.ignored: dots.length === 0
            Accessible.onPressAction: over.clicked(null)
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 6
                textFormat: Text.PlainText
                text: cell.date.getDate()
                color: cell.on ? "#F8F8FF" : cell.dots.length > 0 ? "#141414" : "#8A8A96"
                font.pixelSize: 18
                font.weight: Font.Bold
            }
            // Today, ringed by hand.
            Drawn {
                visible: cell.index === 13
                day: scene.day
                zoom: scene.unit
                box: Qt.rect(-1, 0, 34, 34)
                drawing: '<path d="M3 17q2-15 15-14 15 2 14 15-2 14-16 13-14-1-13-14" fill="none" stroke="#E8755A" stroke-width="2.5" stroke-linecap="round"/>'
            }
            // One for each change, as far as eight have room.
            Grid {
                anchors.horizontalCenter: parent.horizontalCenter
                y: cell.dots.length > 3 ? 36 : 41
                columns: cell.dots.length > 6 ? 4 : 3
                spacing: 2
                Repeater {
                    model: cell.dots.slice(0, 8)
                    Rectangle {
                        required property var modelData
                        width: cell.dots.length > 6 ? 5.5 : 7
                        height: width
                        radius: width / 2
                        color: modelData
                    }
                }
            }
            MouseArea {
                id: over
                anchors.fill: parent
                enabled: cell.dots.length > 0
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: scene.dayPicked(cell.on ? "" : cell.name)
            }
        }
    }
}
