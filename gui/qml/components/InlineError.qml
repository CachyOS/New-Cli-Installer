import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Wrapped validation message; takes no room while it has nothing to say.
NText {
    id: root

    Layout.fillWidth: true
    visible: root.text !== ""
    pointSize: Style.fontSizeS
    color: Colors.mError
    wrapMode: Text.Wrap
    Accessible.role: Accessible.AlertMessage
    Accessible.name: root.text
}
