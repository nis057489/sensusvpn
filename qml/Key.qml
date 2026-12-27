// the car's public key, for the server: to scan with a phone, and to read
import QtQuick 2.0

Item {
    id: pg
    Head { id: head; title: "The car's key"; onBack: app.page = "" }
    T { visible: app.tile; anchors.centerIn: parent; width: parent.width - 96; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: "This needs the full screen." }
    Column {
        visible: !app.tile
        x: 28; y: head.height + 4; width: parent.width - 56; spacing: 18
        T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; text: "Scan it with your phone's camera and copy the text. On your WireGuard server, add a peer with this public key." }
        Rectangle {
            id: paper
            property int dot: 11
            objectName: "qr"
            anchors.horizontalCenter: parent.horizontalCenter; width: 37 * dot; height: width; color: "#ffffff"
            Repeater {
                model: app.tile ? [] : app.qr
                Item {
                    id: line
                    property string bits: modelData
                    property int row: index
                    Repeater {
                        model: 29
                        Rectangle { visible: line.bits.charAt(index) === "1"; x: (index + 4) * paper.dot; y: (line.row + 4) * paper.dot; width: paper.dot; height: paper.dot; color: "#000000"; antialiasing: false }
                    }
                }
            }
        }
        T { objectName: "keytext"; width: parent.width; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; font.pixelSize: 23; text: app.st ? app.groups(app.st.key) : "" }
        T { width: parent.width; wrapMode: Text.Wrap; lineHeight: 1.15; kind: "small"; text: "Allowed IPs on the server: the address that you give the car, such as 10.0.0.5/32. This key is not secret. It only lets this car in." }
        Btn { objectName: "next"; anchors.horizontalCenter: parent.horizontalCenter; kind: "fill"; label: "Next: your server"; onClicked: app.page = "server" }
    }
}
