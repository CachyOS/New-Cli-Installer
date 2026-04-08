import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Page scaffold: optional heading plus the page's content in one vertical
// scroller. The column is at least viewport-high, so Layout.fillHeight children
// take the spare room and the page scrolls only when the content needs more.
// On wide windows the content stays a readable width, centred.
NScrollView {
    id: root

    property string title
    property string subtitle
    property real maximumContentWidth: 880
    default property alias content: column.data

    padding: Style.marginXL
    spacing: Style.marginL
    contentHeight: Math.max(column.implicitHeight, root.availableHeight)

    ColumnLayout {
        id: column
        x: Math.max(0, Math.round((root.availableWidth - width) / 2))
        width: Math.min(root.availableWidth, root.maximumContentWidth)
        height: Math.max(column.implicitHeight, root.availableHeight)
        spacing: root.spacing

        PageTitle {
            Layout.fillWidth: true
            Layout.bottomMargin: Style.marginS
            visible: root.title !== ""
            title: root.title
            subtitle: root.subtitle
        }
    }
}
