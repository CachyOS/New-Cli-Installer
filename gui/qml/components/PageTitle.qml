import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Page heading: large title with an optional muted subtitle; both wrap.
ColumnLayout {
    id: root

    property string title
    property string subtitle

    spacing: Style.marginXS

    NText {
        Layout.fillWidth: true
        text: root.title
        pointSize: Style.fontSizeXXXL
        font.weight: Style.fontWeightBold
        Accessible.role: Accessible.Heading
        Accessible.name: root.title
    }

    NText {
        Layout.fillWidth: true
        visible: root.subtitle !== ""
        text: root.subtitle
        pointSize: Style.fontSizeL
        color: Colors.mOnSurfaceVariant
    }
}
