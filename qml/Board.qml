// the keyboard: every character that a password may have, as far as a US keyboard has it
import QtQuick 2.0

Column {
    id: keys
    property bool caps: false
    property bool signs: false
    property bool numbers: false                  // digits only, for a code
    property string last: "Next"                  // what the key at the bottom right says
    property int gap: 8
    property int keyH: 60
    property string key: ""                       // the one that was typed
    signal typed()
    signal back()
    signal next()
    spacing: gap
    function type(c) { key = c; typed() }
    Repeater {
        model: keys.numbers ? [["1", "2", "3"], ["4", "5", "6"], ["7", "8", "9"], ["DEL", "0", "NEXT"]]
            : keys.signs ? [["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"], ["!", "\"", "#", "$", "%", "&", "'", "(", ")", "*"], ["+", ",", "-", ".", "/", ":", ";", "<", "=", ">"], ["?", "@", "[", "\\", "]", "^", "_", "{", "}", "DEL"], ["SIGNS", "`", "|", "~", "SPACE", "NEXT"]]
            : [["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"], ["q", "w", "e", "r", "t", "y", "u", "i", "o", "p"], ["a", "s", "d", "f", "g", "h", "j", "k", "l", "-"], ["CAPS", "z", "x", "c", "v", "b", "n", "m", ".", "DEL"], ["SIGNS", ":", "/", "@", "SPACE", "NEXT"]]
        Row {
            id: line
            property var row_: modelData
            spacing: keys.gap
            Repeater {
                model: line.row_
                Rectangle {
                    objectName: "key:" + modelData
                    property real one: (keys.width - 9 * keys.gap) / 10
                    width: keys.numbers ? (keys.width - 2 * keys.gap) / 3 : modelData === "SPACE" ? 3 * one + 2 * keys.gap : modelData === "NEXT" ? 2 * one + keys.gap : modelData === "SIGNS" ? 2 * one + keys.gap : one
                    height: keys.keyH; radius: 12
                    color: hit.pressed ? "#80ffffff" : modelData === "CAPS" && keys.caps ? "#4aa3ff" : modelData === "NEXT" ? "#1f6db3" : "#30ffffff"
                    Ic { visible: modelData === "DEL"; anchors.centerIn: parent; size: 32; name: "backspace" }
                    T { visible: modelData !== "DEL"; anchors.centerIn: parent; font.pixelSize: modelData.length > 1 ? 21 : 28
                        text: modelData === "CAPS" ? "ABC" : modelData === "SIGNS" ? (keys.signs ? "abc" : "!?#") : modelData === "SPACE" ? "space" : modelData === "NEXT" ? keys.last : keys.caps ? modelData.toUpperCase() : modelData }
                    MouseArea {
                        id: hit; anchors.fill: parent
                        onClicked: modelData === "DEL" ? keys.back() : modelData === "CAPS" ? keys.caps = !keys.caps : modelData === "SIGNS" ? keys.signs = !keys.signs : modelData === "NEXT" ? keys.next()
                            : keys.type(modelData === "SPACE" ? " " : keys.caps ? modelData.toUpperCase() : modelData)
                    }
                }
            }
        }
    }
}
