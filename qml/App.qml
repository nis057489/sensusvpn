// the app: asks the service once a second, and says which page is shown
import QtQuick 2.0

Item {
    id: app
    property string base: "http://127.0.0.1:47149/api/"
    property bool tile: false                     // the half screen
    property bool onScreen: true
    signal fullScreenAsked()
    property var st: null                         // the service's state, null until it answers
    property var qr: []                           // the car's key as a picture; apart, because it is drawn from many pieces
    property string page: ""                      // "", key, server, files
    property string toast: ""
    property int silent: 0

    function request(method, path, done) {
        var xhr = new XMLHttpRequest()
        xhr.onreadystatechange = function () {
            if (xhr.readyState !== 4) return
            var o = null
            try { o = JSON.parse(xhr.responseText) } catch (e) { o = null }
            if (done) done(o)
        }
        xhr.open(method, base + path)
        xhr.send()
    }
    function send(path, done, quiet) {
        request("POST", path, function (r) { if (r && !r.ok && !quiet) app.say(r.error); poll(); if (done) done(r) })
    }
    function poll() {
        request("GET", "state", function (s) {
            if (!s) { silent++; return }
            silent = 0
            if (!st || st.key !== s.key) qr = s.qr
            st = s
        })
    }
    function say(text) { toast = text; toastTime.restart() }
    function groups(k) { return k.replace(/(....)/g, "$1 ") }
    function amount(mb, bytes) { var v = mb + bytes / 1000000; return v < 1 ? Math.round(v * 1000) + " kB" : v < 1000 ? v.toFixed(1) + " MB" : (v / 1000).toFixed(1) + " GB" }

    Timer { interval: 1000; repeat: true; triggeredOnStart: true; running: app.onScreen; onTriggered: app.poll() }
    Timer { id: toastTime; interval: 7000; onTriggered: app.toast = "" }

    Loader { anchors.fill: parent; source: !app.st ? "" : app.page === "key" ? "Key.qml" : app.page === "server" ? "Server.qml" : app.page === "files" ? "Files.qml" : "Home.qml" }
    T {
        visible: !app.st; anchors.centerIn: parent; width: parent.width - 80; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap
        text: app.silent < 15 ? "Starting..." : "The app's service does not answer. Close the app and open it again."
    }
    Rectangle {
        visible: app.toast !== ""; anchors.horizontalCenter: parent.horizontalCenter; anchors.bottom: parent.bottom; anchors.bottomMargin: 20
        width: Math.min(parent.width - 40, said.implicitWidth + 56); height: said.height + 32; radius: 16; color: "#f0304050"
        T { id: said; anchors.centerIn: parent; width: Math.min(implicitWidth, app.width - 96); wrapMode: Text.Wrap; maximumLineCount: 3; horizontalAlignment: Text.AlignHCenter; text: app.toast }
        MouseArea { anchors.fill: parent; onClicked: app.toast = "" }
    }
}
