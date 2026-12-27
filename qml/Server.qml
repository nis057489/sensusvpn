// typing in the server's details
import QtQuick 2.0

Item {
    id: pg
    property int at: 0
    property bool busy: false
    property bool pskTouched: false
    property var names: ["Server", "Its public key", "Car's address", "Name server", "Preshared key"]
    property var values: ["", "", "", "", ""]
    property string wrong: ""
    property var help: ["Its name or numbers, as seen from the internet, such as my-house.duckdns.org. With another port than 51820: add :port.",
        "44 letters, with = at the end. Capitals matter.", "The one that the server gives this car, such as 10.0.0.5.",
        "Only if apps should use names inside your network. Mostly it can stay empty.", "Only if your server uses one. Mostly it can stay empty."]
    function set(i, v) { var a = values.slice(0); a[i] = v; values = a; wrong = ""; if (i === 4) pskTouched = true }
    function key(i) { return i === 1 || i === 4 }
    function failed(i, r) { busy = false; at = i; wrong = r ? r.error : "The app's service does not answer." }
    function save() {
        var e = encodeURIComponent
        if (busy) return
        busy = true; wrong = ""
        app.send("server?server=" + e(values[0]) + "&peer=" + e(values[1]), function (r) {
            if (!r || !r.ok) { failed(r && r.error.indexOf("key") >= 0 ? 1 : 0, r); return }
            app.send("address?address=" + e(values[2]) + "&dns=" + e(values[3]), function (r) {
                if (!r || !r.ok) { failed(r && r.error.indexOf("name server") >= 0 ? 3 : 2, r); return }
                if (pskTouched) app.send("psk?psk=" + e(values[4]), function (r) { if (!r || !r.ok) failed(4, r); else done() }, true)
                else done()
            }, true)
        }, true)
    }
    function done() { app.send("on?on=1", function () { busy = false; app.page = "" }) }
    Component.onCompleted: if (app.st) values = [app.st.server + (app.st.server !== "" && app.st.port !== 51820 ? ":" + app.st.port : ""), app.st.peer, app.st.address, app.st.dns, ""]

    Head { id: head; title: "Your server"; onBack: app.page = "" }
    Column {
        visible: app.tile; anchors.centerIn: parent; anchors.verticalCenterOffset: 30; width: parent.width - 96; spacing: 20
        T { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "The keyboard needs the full screen." }
        Btn { anchors.horizontalCenter: parent.horizontalCenter; kind: "fill"; label: "Open it"; onClicked: app.fullScreenAsked() }
    }
    Column {
        id: fields
        visible: !app.tile; x: 16; y: head.height; width: parent.width - 32; spacing: 6
        Repeater {
            model: 5
            Rectangle {
                property bool here: pg.at === index
                objectName: "field:" + index
                width: fields.width; height: 56; radius: 14; color: here ? "#60000000" : "#30000000"; border.width: 2; border.color: here ? "#ffffff" : "#50ffffff"
                T { x: 18; anchors.verticalCenter: parent.verticalCenter; font.pixelSize: 21; color: "#c0ffffff"; text: pg.names[index] }
                T { objectName: "typed:" + index; x: 180; width: parent.width - 196; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideLeft; font.pixelSize: 24
                    color: pg.values[index] === "" && !parent.here ? "#90ffffff" : "#ffffff"
                    text: pg.values[index] === "" && !parent.here ? (index === 4 && app.st && app.st.psk && !pg.pskTouched ? "kept" : index > 2 ? "none" : "") : pg.values[index] + (parent.here && !pg.busy ? "|" : "") }
                MouseArea { anchors.fill: parent; onClicked: pg.at = index }
            }
        }
        T {
            objectName: "told"
            x: 8; width: parent.width - 16; wrapMode: Text.Wrap; maximumLineCount: 3; lineHeight: 1.1; font.pixelSize: 20
            color: pg.wrong !== "" ? "#ffd98a" : "#d8ffffff"
            text: pg.wrong !== "" ? pg.wrong : pg.key(pg.at) && pg.values[pg.at] !== "" ? pg.values[pg.at].length + " of 44:  " + app.groups(pg.values[pg.at]) : pg.help[pg.at]
        }
    }
    Board {
        id: keys
        objectName: "keys"
        visible: !app.tile; anchors.bottom: parent.bottom; anchors.bottomMargin: 8; x: 10; width: parent.width - 20; opacity: pg.busy ? 0.4 : 1
        last: pg.at === 4 || (app.st !== null && app.st.complete) || (pg.at === 2 && pg.values[2] !== "") ? "Save" : "Next"
        onTyped: if (!pg.busy && pg.values[pg.at].length < (pg.key(pg.at) ? 44 : 100)) pg.set(pg.at, pg.values[pg.at] + key)
        onBack: if (!pg.busy) pg.set(pg.at, pg.values[pg.at].slice(0, -1))
        onNext: if (last === "Save") pg.save(); else pg.at++
    }
}
