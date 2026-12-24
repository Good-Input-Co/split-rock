import QtQuick
import QtQuick.Window
import co.goodinput.topbar

// The window's own bar, in place of the desktop's title bar: the app's icon,
// room for what the app puts there, and the three window buttons. It is the
// colour of the window, so nothing marks it at rest; where a paper runs under
// it, TopBarFade.qml shades the paper's edge.
//
// This folder is the same in every Good Input app; its README says where to
// change it.
Item {
    id: bar
    objectName: "topBar"

    // Any QWindow, a QQuickView too, which a property of type Window refuses.
    required property QtObject window      // null until the bar stands in one
    property url icon
    property bool iconEdge: false          // a white icon needs a hairline on a light window
    property string name: ""               // the window's name, for a screen reader and where it shows
    property bool named: true              // it may stand beside the icon
    // What a screen reader says. An app that speaks other languages hands
    // these over in its own way, all five.
    property var words: ({
        menu: name + ", window menu",
        minimize: "Minimize",
        maximize: "Maximize",
        restore: "Restore size",
        close: "Close"
    })
    property color ink: "#141414"
    property color ground: window ? window.color : "transparent"
    property color wash: Qt.alpha(ink, 0.10)
    property color press: Qt.alpha(ink, 0.18)
    property string family: Qt.application.font.family
    property bool solid: true              // false where the icon and buttons stand on the open desk
    // Where the window has something the bar must leave to it while it is not
    // solid, such as a paper: from the left, how wide, and how far down it starts.
    property rect clear: Qt.rect(0, 0, 0, 0)
    property bool own: true                // false hands the icon's press to the app: iconPressed
    property bool edges: true              // the window's edges resize it
    property bool canMinimize: true
    property bool canMaximize: true
    default property alias contents: room.data
    readonly property int tall: 44
    readonly property int before: 43       // what the icon takes, and the buttons
    readonly property int after: canMaximize && canMinimize ? 108 : canMaximize || canMinimize ? 76 : 44
    readonly property bool filled: window !== null && (window.visibility === Window.Maximized || window.visibility === Window.FullScreen)
    signal iconPressed()

    anchors.left: parent ? parent.left : undefined
    anchors.right: parent ? parent.right : undefined
    height: tall

    function toggleSize() {
        if (!canMaximize)
            return;
        if (filled)
            window.showNormal();
        else
            window.showMaximized();
    }
    function openMenu(x, y) { return WindowMenu.open(window, x, y); }

    // A press on the bar that is nobody's: past the drag distance, or held
    // still, the desktop has the window in its hand; twice, it fills the
    // screen; the other button opens its menu.
    component Grip: MouseArea {
        id: grip
        property bool gone: false
        property point from
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        function carry() {
            if (gone)
                return;
            gone = true;
            hold.stop();
            bar.window.startSystemMove();
        }
        onPressed: (mouse) => {
            const at = mapToItem(null, mouse.x, mouse.y);
            if (mouse.button === Qt.RightButton) {
                gone = true;
                bar.openMenu(at.x, at.y);
                return;
            }
            gone = false;
            from = Qt.point(mouse.x, mouse.y);
            hold.restart();
        }
        onPositionChanged: (mouse) => {
            if (pressed && !gone && Math.max(Math.abs(mouse.x - from.x), Math.abs(mouse.y - from.y)) >= Qt.styleHints.startDragDistance)
                carry();
        }
        onReleased: hold.stop()
        onCanceled: hold.stop()
        onDoubleClicked: (mouse) => {
            hold.stop();
            if (mouse.button === Qt.LeftButton) {
                gone = true;
                bar.toggleSize();
            }
        }
        Timer { id: hold; interval: 350; onTriggered: grip.carry() }
        // A finger goes past a MouseArea to whatever handlers lie under the
        // bar, unless one here takes it.
        TapHandler {
            acceptedDevices: PointerDevice.TouchScreen
            gesturePolicy: TapHandler.WithinBounds
            longPressThreshold: 0.35
            onPressedChanged: if (pressed) grip.gone = false
            onPointChanged: {
                const p = point.position, q = point.pressPosition;
                if (pressed && Math.max(Math.abs(p.x - q.x), Math.abs(p.y - q.y)) >= Qt.styleHints.startDragDistance)
                    grip.carry();
            }
            onLongPressed: grip.carry()
            onDoubleTapped: bar.toggleSize()
        }
    }

    Rectangle { anchors.fill: parent; visible: bar.solid; color: bar.ground }
    Grip { objectName: "topBarGrip"; anchors.fill: parent; visible: bar.solid }
    Grip { visible: !bar.solid; width: Math.max(bar.before, bar.clear.x); height: parent.height }
    Grip { visible: !bar.solid; x: Math.min(bar.width - bar.after, bar.clear.x + bar.clear.width); width: bar.width - x; height: parent.height }
    Grip { visible: !bar.solid && height > 0; x: bar.clear.x; width: bar.clear.width; height: Math.max(0, Math.min(parent.height, bar.clear.y)) }

    component Press: MouseArea {
        id: key
        property string label
        property bool face: true
        readonly property bool down: pressed || finger.pressed
        signal struck()                    // as it goes down
        height: bar.tall
        hoverEnabled: true
        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.onPressAction: { struck(); clicked(null); }
        onPressed: struck()
        TapHandler { // see Grip
            id: finger
            acceptedDevices: PointerDevice.TouchScreen
            gesturePolicy: TapHandler.WithinBounds
            onPressedChanged: if (pressed) key.struck()
            onTapped: key.clicked(null)
        }
        Rectangle {
            anchors.centerIn: parent
            width: 28
            height: 28
            radius: 14
            visible: key.face
            color: key.down ? bar.press : key.containsMouse ? bar.wash : "transparent"
        }
    }

    Press {
        id: corner
        objectName: "topBarIcon"
        width: bar.before
        face: false
        label: bar.words.menu
        onStruck: if (bar.own) bar.openMenu(9, 40); else bar.iconPressed()
        Image {
            id: picture
            x: 9
            y: 10
            width: 24
            height: 24
            source: bar.icon
            sourceSize: Qt.size(Math.ceil(24 * Screen.devicePixelRatio), Math.ceil(24 * Screen.devicePixelRatio))
            scale: corner.down ? 0.94 : 1
            Behavior on scale { NumberAnimation { duration: 90 } }
            Rectangle {
                anchors.fill: parent
                anchors.margins: 1.5
                visible: bar.iconEdge
                radius: 4.8
                color: "transparent"
                border.width: 1
                border.color: Qt.alpha(bar.ink, 0.2)
            }
        }
    }

    Text {
        id: title
        x: bar.before
        width: Math.min(implicitWidth, Math.max(0, (bar.solid ? bar.width - bar.after : bar.clear.x - 8) - x))
        height: bar.tall
        visible: bar.named && width >= Math.min(implicitWidth, 40)
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideMiddle
        textFormat: Text.PlainText
        text: bar.name
        color: bar.ink
        font.family: bar.family
        font.pixelSize: 14
        font.weight: Font.Medium
    }

    Item {
        id: room
        x: bar.before + (title.visible ? title.width + 16 : 0)
        width: Math.max(0, bar.width - bar.after - x)
        height: bar.tall
    }

    component Mark: Canvas {
        required property var lines            // strokes on a 24 px square
        property bool closed: false
        anchors.centerIn: parent
        width: 16
        height: 16
        onLinesChanged: requestPaint()
        Connections { target: bar; function onInkChanged() { requestPaint(); } }
        onPaint: {
            const c = getContext("2d");
            c.reset();
            c.scale(width / 24, height / 24);
            c.strokeStyle = bar.ink;
            c.lineWidth = 2.25;
            c.lineCap = "round";
            c.lineJoin = "round";
            c.beginPath();
            for (const line of lines) {
                c.moveTo(line[0], line[1]);
                for (let i = 2; i < line.length; i += 2)
                    c.lineTo(line[i], line[i + 1]);
            }
            if (closed)
                c.closePath();
            c.stroke();
        }
    }
    // The outer edge of the last one is the window's own, so a corner is
    // enough to aim at.
    Press {
        objectName: "topBarMinimize"
        visible: bar.canMinimize
        x: bar.width - (bar.canMaximize ? 104 : 72)
        width: 32
        label: bar.words.minimize
        onClicked: bar.window.showMinimized()
        Mark { lines: [[5.5, 9, 12, 15.5, 18.5, 9]] }
    }
    Press {
        objectName: "topBarMaximize"
        visible: bar.canMaximize
        x: bar.width - 72
        width: 32
        label: bar.filled ? bar.words.restore : bar.words.maximize
        onClicked: bar.toggleSize()
        Mark { closed: bar.filled; lines: bar.filled ? [[12, 4.5, 19.5, 12, 12, 19.5, 4.5, 12]] : [[5.5, 15, 12, 8.5, 18.5, 15]] }
    }
    Press {
        objectName: "topBarClose"
        x: bar.width - 40
        width: 32
        label: bar.words.close
        onClicked: bar.window.close()
        Mark { lines: [[6, 6, 18, 18], [18, 6, 6, 18]] }
    }

    // The edges and corners, as a window's frame would.
    Item {
        parent: bar.window ? bar.window.contentItem : bar
        anchors.fill: parent
        z: 1000
        Repeater {
            model: bar.edges && !bar.filled ? [
                { at: Qt.LeftEdge, shape: Qt.SizeHorCursor },
                { at: Qt.RightEdge, shape: Qt.SizeHorCursor },
                { at: Qt.TopEdge, shape: Qt.SizeVerCursor },
                { at: Qt.BottomEdge, shape: Qt.SizeVerCursor },
                { at: Qt.TopEdge | Qt.LeftEdge, shape: Qt.SizeFDiagCursor },
                { at: Qt.BottomEdge | Qt.RightEdge, shape: Qt.SizeFDiagCursor },
                { at: Qt.TopEdge | Qt.RightEdge, shape: Qt.SizeBDiagCursor },
                { at: Qt.BottomEdge | Qt.LeftEdge, shape: Qt.SizeBDiagCursor }
            ] : []
            MouseArea {
                required property var modelData
                readonly property bool atLeft: modelData.at & Qt.LeftEdge
                readonly property bool atRight: modelData.at & Qt.RightEdge
                readonly property bool atTop: modelData.at & Qt.TopEdge
                readonly property bool atBottom: modelData.at & Qt.BottomEdge
                readonly property bool two: (atLeft || atRight) && (atTop || atBottom)
                readonly property int thick: two ? 8 : atTop ? 3 : 5
                x: atRight ? parent.width - width : atLeft ? 0 : 8
                y: atBottom ? parent.height - height : atTop ? 0 : 8
                width: atLeft || atRight ? thick : parent.width - 16
                height: atTop || atBottom ? thick : parent.height - 16
                cursorShape: modelData.shape
                onPressed: bar.window.startSystemResize(modelData.at)
            }
        }
        // Those are too thin for a finger, so a bottom corner takes one from
        // further in. Shuffle has ways of its own to size a window by touch.
        Repeater {
            model: bar.edges && !bar.filled && !WindowMenu.namedElsewhere ? [Qt.LeftEdge, Qt.RightEdge] : []
            Item {
                id: hold
                required property int modelData
                x: modelData === Qt.LeftEdge ? 0 : parent.width - width
                y: parent.height - height
                width: 20
                height: 20
                PointHandler {
                    acceptedDevices: PointerDevice.TouchScreen
                    onActiveChanged: if (active) bar.window.startSystemResize(Qt.BottomEdge | hold.modelData)
                }
            }
        }
    }
}
