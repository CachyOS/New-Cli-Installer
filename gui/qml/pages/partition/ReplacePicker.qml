pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller
import "../../components/Format.js" as Fmt
import "../../components/Partitions.js" as Pt

// Pick the existing partition to format as the root; mounted ones are locked.
ColumnLayout {
    id: root

    required property PartitionEditor editor

    spacing: Style.marginS

    NText {
        Layout.fillWidth: true
        text: root.editor.partitions.length === 0 && !root.editor.loadingTable
            ? qsTr("There are no partitions on this disk to replace.")
            : qsTr("Pick the partition CachyOS replaces. Only that partition is formatted.")
        color: Colors.mOnSurfaceVariant
        wrapMode: Text.Wrap
    }

    ListView {
        id: list

        Layout.fillWidth: true
        implicitHeight: list.contentHeight
        interactive: false
        spacing: Style.marginXS
        model: root.editor.partitions
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Partitions to replace")

        delegate: Card {
            id: row

            required property int number
            required property string device
            required property real sizeBytes
            required property string fstype
            required property string label
            required property bool mounted

            width: list.width
            implicitHeight: rowLayout.implicitHeight + 2 * Style.marginM
            selectable: true
            enabled: !row.mounted
            selected: root.editor.target === row.number
            Accessible.name: qsTr("%1, %2").arg(row.device).arg(Pt.partitionName(row.label, row.fstype))
            onClicked: root.editor.setReplace(row.number)

            RowLayout {
                id: rowLayout

                anchors.fill: parent
                anchors.leftMargin: Style.marginL
                anchors.rightMargin: Style.marginL
                spacing: Style.marginM

                Rectangle {
                    implicitWidth: 10
                    implicitHeight: 10
                    radius: 3
                    color: Pt.fsColor(row.fstype) !== "" ? Pt.fsColor(row.fstype) : Colors.mSecondary
                }

                NText {
                    Layout.fillWidth: true
                    text: qsTr("%1 · %2").arg(row.device).arg(Pt.partitionName(row.label, row.fstype))
                    font.weight: Style.fontWeightSemiBold
                    elide: Text.ElideRight
                }

                NText {
                    text: row.mounted ? qsTr("%1 · in use").arg(Fmt.formatSize(row.sizeBytes)) : Fmt.formatSize(row.sizeBytes)
                    color: Colors.mOnSurfaceVariant
                }
            }
        }
    }
}
