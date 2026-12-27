// one page: the button that starts the test, and what came of each part
import QtQuick 2.0

Item {
    id: app
    property string base: "http://127.0.0.1:47149/api/"
    property bool tile: false                     // the half screen
    property bool onScreen: true
    signal fullScreenAsked()
    property var st: null
    property bool fresh: st !== null && !st.runs && !st.done

    function request(method, path, done) {
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== 4) return
            var o = null
            try { o = JSON.parse(xhr.responseText) } catch (e) { o = null }
            if (o && done) done(o)
        }
        xhr.open(method, base + path)
        xhr.send()
    }
    function poll() { request("GET", "state", function (o) { app.st = o }) }
    Timer { interval: 1000; repeat: true; triggeredOnStart: true; running: app.onScreen; onTriggered: app.poll() }

    T { visible: !app.tile; x: 28; y: 26; kind: "title"; text: "VPN Test" }
    T { visible: app.st === null; anchors.centerIn: parent; text: "Starting..." }
    Column {
        visible: app.fresh || (app.tile && app.st !== null)
        x: 28; y: app.tile ? 12 : 100; width: parent.width - 56; spacing: app.tile ? 14 : 24
        T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; font.pixelSize: app.tile ? 21 : 24
            text: app.tile && !app.fresh ? (app.st && app.st.runs ? "The test is running." : "The test is over. The results are on the full screen.")
                : "Finds out whether WireGuard can work on this unit. It takes about a minute.\n\nIt goes online and sends a few small packets to two public servers, stun.l.google.com and stun.cloudflare.com. Like any server, they see the car's internet address." }
        T { visible: !app.tile; width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; kind: "small"; text: "This is not a VPN yet." }
    }
    Column {
        visible: !app.fresh && !app.tile && app.st !== null
        x: 20; y: 96; width: parent.width - 40; spacing: 8
        Repeater {
            model: app.st ? app.st.steps : []
            Rectangle {
                width: parent.width; height: 78; radius: 14; color: "#1cffffff"
                Rectangle { x: 20; anchors.verticalCenter: parent.verticalCenter; width: 20; height: 20; radius: 10
                    color: modelData.state === "good" ? "#37d67a" : modelData.state === "bad" ? "#ff6b5e" : modelData.state === "unclear" ? "#ffb84d" : modelData.state === "runs" ? "#4aa3ff" : "#50ffffff" }
                T { x: 60; y: 9; width: parent.width - 76; font.bold: true; text: modelData.title }
                T { x: 60; y: 42; width: parent.width - 76; kind: "small"; font.pixelSize: 19; text: modelData.text !== "" ? modelData.text : modelData.state === "runs" ? "Trying..." : "Waiting" }
            }
        }
    }
    Row {
        x: 20; anchors.bottom: parent.bottom; anchors.bottomMargin: 20; spacing: 14
        Btn { objectName: "start"; visible: app.st !== null; on: app.st !== null && !app.st.runs; kind: "fill"; label: app.st && app.st.runs ? "Running..." : app.fresh ? "Start the test" : "Again"; onClicked: { app.request("POST", "start", function () { app.poll() }); if (app.tile) app.fullScreenAsked() } }
        Btn { visible: app.tile; label: "Full screen"; onClicked: app.fullScreenAsked() }
    }
}
