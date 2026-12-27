// the top of a page: back, and its name
import QtQuick 2.0

Item {
    id: head
    property string title: ""
    signal back()
    width: parent ? parent.width : 0; height: app.tile ? 70 : 84
    Btn { objectName: "back"; x: 8; anchors.verticalCenter: parent.verticalCenter; height: app.tile ? 64 : 72; kind: "icon"; icon: "arrow_back"; onClicked: head.back() }
    T { x: 90; kind: "title"; width: parent.width - 110; anchors.verticalCenter: parent.verticalCenter; text: head.title }
}
