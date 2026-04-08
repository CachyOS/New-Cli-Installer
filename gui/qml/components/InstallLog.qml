pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// The install log in a monospace list. It follows new lines only while it is
// scrolled to the bottom, so reading back is not yanked away.
Rectangle {
    id: root

    readonly property int count: view.count

    // The clipboard is reached through a TextEdit; the log has no copy of its own.
    function copyAll(): void {
        const log = InstallerBackend.log;
        const lines = [];
        for (let i = 0; i < log.rowCount(); ++i)
            lines.push(String(log.data(log.index(i, 0), Qt.DisplayRole)));
        clipboard.text = lines.join("\n");
        clipboard.selectAll();
        clipboard.copy();
        clipboard.text = "";
    }

    radius: Style.radiusXS
    color: Colors.mSurfaceVariant
    border.color: Colors.mOutline
    border.width: Style.borderS
    implicitHeight: 240

    TextEdit {
        id: clipboard
        visible: false
    }

    ListView {
        id: view

        // updated only when the view scrolls, so a new line arriving at the bottom keeps it true
        property bool atBottom: true

        anchors.fill: parent
        anchors.margins: Style.borderS
        leftMargin: Style.marginM
        rightMargin: Style.marginL
        topMargin: Style.marginS
        bottomMargin: Style.marginS
        clip: true
        reuseItems: true
        boundsBehavior: Flickable.StopAtBounds
        model: InstallerBackend.log
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Installation log")

        ScrollBar.vertical: ScrollBar {}

        onContentYChanged: view.atBottom = view.contentY + view.height >= view.contentHeight + view.bottomMargin - Style.marginL
        // rows get their size only once laid out, so scroll after this pass
        onCountChanged: {
            if (view.atBottom)
                Qt.callLater(view.positionViewAtEnd);
        }
        Component.onCompleted: Qt.callLater(view.positionViewAtEnd)

        delegate: NText {
            required property string line

            width: view.width - view.leftMargin - view.rightMargin
            text: line
            family: "monospace"
            pointSize: Style.fontSizeXS
            color: Colors.mOnSurfaceVariant
            wrapMode: Text.WrapAnywhere
            textFormat: Text.PlainText
        }
    }
}
