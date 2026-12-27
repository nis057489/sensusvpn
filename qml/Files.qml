// taking the settings from a .conf file on a USB stick
import QtQuick 2.0

Item {
    id: pg
    property var files: null                      // null until the service has looked
    property string chosen: ""                    // tapped once, when it would take the place of settings that are there
    property bool done: false
    property bool busy: false
    function look() { app.request("GET", "files", function (o) { if (o && o.files && JSON.stringify(o.files) !== JSON.stringify(pg.files)) { pg.files = o.files; pg.chosen = "" } }) }
    function take(f) {
        if (busy) return
        if (app.st.complete && chosen !== f) { chosen = f; return }
        busy = true
        app.send("import?file=" + encodeURIComponent(f), function (r) { busy = false; chosen = ""; if (r && r.ok) done = true })
    }
    Timer { interval: 2000; repeat: true; triggeredOnStart: true; running: app.onScreen && !pg.done; onTriggered: pg.look() }

    Head { id: head; title: "From a USB stick"; onBack: app.page = "" }
    Column {
        visible: !pg.done; x: 28; y: head.height + 4; width: parent.width - 56; spacing: 16
        T { objectName: "how"; width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15
            text: pg.files === null ? "Looking..." : pg.files.length ? (app.tile ? "Tap a file:" : "Tap the file that your WireGuard server made for the car:") : "Put the .conf file that your WireGuard server made for the car on a USB stick, not in a folder, and plug it in." }
        Repeater {
            model: pg.files ? Math.min(pg.files.length, app.tile ? 3 : 8) : 0
            Rectangle {
                property var f: index < pg.files.length ? pg.files[index] : null
                objectName: "file:" + index
                width: parent ? parent.width : 0; height: 68; radius: 16; color: hit.pressed ? "#48ffffff" : "#2effffff"
                T { x: 24; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 48; elide: Text.ElideMiddle; text: !f ? "" : pg.chosen === f.file ? "Tap again: replaces the car's key and server" : f.name }
                MouseArea { id: hit; anchors.fill: parent; onClicked: pg.take(parent.f.file) }
            }
        }
    }
    Column {
        visible: pg.done; x: 28; y: head.height + 4; width: parent.width - 56; spacing: 20
        T { objectName: "taken"; width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; text: "The settings are in the car. Now delete the file from the stick: whoever has it can get into your network." }
        Btn { objectName: "ok"; kind: "fill"; label: "Done"; onClicked: app.page = "" }
    }
}
