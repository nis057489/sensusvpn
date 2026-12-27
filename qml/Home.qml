// is it connected, the switch, and the way to the settings
import QtQuick 2.0

Item {
    id: pg
    property var st: app.st
    property bool up: st.state === "up"
    property bool sure: false                     // "forget" has been tapped once
    function says() { return !st.complete ? "Not set up yet" : st.state === "off" ? "Off" : up ? "Connected" : "Connecting..." }

    T { id: name; visible: !app.tile; x: 28; y: 26; kind: "title"; text: "VPN" }
    Rectangle {
        id: card
        x: 20; y: app.tile ? 14 : 92; width: parent.width - 40; height: 132; radius: 20; color: "#1cffffff"
        Rectangle { x: 24; anchors.verticalCenter: parent.verticalCenter; width: 28; height: 28; radius: 14; color: pg.up ? "#37d67a" : pg.st.state === "off" ? "#50ffffff" : "#ffb84d" }
        T { objectName: "state"; x: 76; y: pg.st.complete ? 22 : 46; width: parent.width - 230; kind: "title"; text: pg.says() }
        T { visible: pg.st.complete; x: 76; y: 74; width: parent.width - 230; kind: "small"; text: pg.st.server }
        Rectangle {
            property bool on: pg.st.on
            visible: pg.st.complete; anchors.right: parent.right; anchors.rightMargin: 20; anchors.verticalCenter: parent.verticalCenter; width: 116; height: 60; radius: 30; color: on ? "#ffffff" : "#40000000"; border.width: 2; border.color: "#b0ffffff"
            Rectangle { width: 44; height: 44; radius: 22; y: 8; x: parent.on ? parent.width - 52 : 8; color: parent.on ? "#1f6db3" : "#ffffff"; Behavior on x { NumberAnimation { duration: 120 } } }
            MouseArea { objectName: "switch"; anchors.fill: parent; onClicked: app.send("on?on=" + (parent.on ? 0 : 1)) }
        }
    }
    Column {
        id: col
        x: 28; y: card.y + card.height + 24; width: parent.width - 56; spacing: app.tile ? 14 : 20
        T { objectName: "why"; visible: pg.st.why !== "" && pg.st.on; width: parent.width; wrapMode: Text.Wrap; color: "#ffd98a"; text: pg.st.why }
        T { visible: pg.up; width: parent.width; text: "Received " + app.amount(pg.st.in_mb, pg.st["in"]) + ", sent " + app.amount(pg.st.out_mb, pg.st.out) }
        T { visible: !pg.st.complete; width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15
            text: "Connects homebrew apps to your own WireGuard server, for example at home." + (app.tile ? "" : "\n\n1.  Give the car's key to your server.\n2.  Type in your server's details.\n\nOr bring a .conf file from your server on a USB stick.") }
        Row {
            spacing: 14
            Btn { objectName: "key"; kind: pg.st.complete ? "soft" : "fill"; label: "The car's key"; onClicked: { app.page = "key"; if (app.tile) app.fullScreenAsked() } }
            Btn { objectName: "server"; kind: pg.st.complete ? "soft" : "fill"; label: "Your server"; onClicked: { app.page = "server"; if (app.tile) app.fullScreenAsked() } }
            Btn { objectName: "files"; label: "USB stick"; onClicked: app.page = "files" }
        }
        T { visible: !app.tile; width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; kind: "small"
            text: "Only homebrew apps that offer it go through the VPN, such as Smart Home. CarPlay, Android Auto and the car's own apps do not. Open this app once after the car has started." }
        Btn { objectName: "forget"; visible: !app.tile && pg.st.complete; label: pg.sure ? "Tap again: forgets the key too" : "Forget everything"; onClicked: if (pg.sure) { pg.sure = false; app.send("forget") } else pg.sure = true }
        T { visible: !app.tile; width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; kind: "small"
            text: "VPN " + pg.st.version + ", unofficial. The car's secret key is kept in the app's folder on the unit, where other homebrew apps can read it. Forget everything before you sell the car." }
    }
}
