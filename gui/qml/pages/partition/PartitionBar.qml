pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import "../../components/Format.js" as Fmt
import "../../components/Partitions.js" as Pt

// The disk as size-weighted segments on a track; gaps are unallocated space.
// Rows are PartitionEditor.partitions or .layout maps; a layout row with
// `created` set is what the installer adds. The legend names every segment,
// so slivers too narrow for a label are still told apart.
ColumnLayout {
    id: root

    property string caption
    property list<var> partitions
    // PartitionEditor.freeRegions; drawn as selectable gaps when given
    property list<var> freeRegions
    property real totalBytes: 0
    property int selectedNumber: -1
    // index into freeRegions, -1 for none
    property int selectedFree: -1
    property bool clickable: false

    signal partitionClicked(int number)
    signal freeClicked(int index)

    readonly property real total: Math.max(1, root.totalBytes)

    function isCreated(index: int): bool {
        return root.partitions[index]?.created === true;
    }

    function segmentName(index: int, label: string, fstype: string): string {
        return root.isCreated(index) ? qsTr("CachyOS") : Pt.partitionName(label, fstype);
    }

    function segmentColor(index: int, fstype: string): color {
        if (root.isCreated(index))
            return Colors.mPrimary;
        const known = Pt.fsColor(fstype);
        return known !== "" ? known : Colors.mSecondary;
    }

    spacing: Style.marginS

    NText {
        Layout.fillWidth: true
        visible: root.caption !== ""
        text: root.caption
        pointSize: Style.fontSizeS
        font.weight: Style.fontWeightSemiBold
        color: Colors.mOnSurfaceVariant
    }

    Rectangle {
        id: track

        Layout.fillWidth: true
        Layout.preferredHeight: 40
        radius: Style.radiusXS
        color: Qt.alpha(Colors.mOnSurfaceVariant, 0.1)
        border.color: Colors.mOutline
        border.width: Style.borderS
        clip: true
        Accessible.role: Accessible.Graphic
        Accessible.name: root.caption !== "" ? root.caption : qsTr("Disk layout")

        Repeater {
            model: root.freeRegions

            Rectangle {
                id: gap

                required property int index
                required property real startBytes
                required property real sizeBytes
                readonly property bool picked: gap.index === root.selectedFree

                x: track.width * (gap.startBytes / root.total)
                width: Math.max(1, track.width * (gap.sizeBytes / root.total))
                height: track.height
                color: gap.picked ? Qt.alpha(Colors.mPrimary, 0.2) : "transparent"
                border.color: gap.picked ? Colors.mPrimary : "transparent"
                border.width: Style.borderM

                NText {
                    anchors.centerIn: parent
                    width: parent.width - Style.marginS
                    visible: gap.width > 56
                    text: qsTr("Free")
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    pointSize: Style.fontSizeXS
                    color: Colors.mOnSurfaceVariant
                }

                TapHandler {
                    enabled: root.clickable
                    onTapped: root.freeClicked(gap.index)
                }

                HoverHandler {
                    enabled: root.clickable
                    cursorShape: Qt.PointingHandCursor
                }
            }
        }

        Repeater {
            model: root.partitions

            Rectangle {
                id: seg

                required property int index
                required property int number
                required property real startBytes
                required property real sizeBytes
                required property real usedBytes
                required property string fstype
                required property string label
                readonly property bool created: root.isCreated(seg.index)
                readonly property bool picked: !seg.created && seg.number === root.selectedNumber
                readonly property color fill: root.segmentColor(seg.index, seg.fstype)

                x: track.width * (seg.startBytes / root.total)
                width: Math.max(2, track.width * (seg.sizeBytes / root.total))
                height: track.height
                color: seg.picked || seg.created ? seg.fill : Qt.alpha(seg.fill, 0.75)
                border.color: seg.picked ? Colors.mOnSurface : Colors.mSurface
                border.width: seg.picked ? Style.borderL : Style.borderS

                // used space, as a darker band along the bottom
                Rectangle {
                    anchors.left: parent.left
                    anchors.bottom: parent.bottom
                    anchors.margins: seg.border.width
                    visible: seg.usedBytes > 0 && seg.sizeBytes > 0
                    width: Math.max(0, (seg.width - 2 * seg.border.width) * Math.min(1, seg.usedBytes / Math.max(1, seg.sizeBytes)))
                    height: Math.round(seg.height * 0.22)
                    color: Qt.darker(seg.fill, 1.5)
                }

                NText {
                    anchors.centerIn: parent
                    width: parent.width - Style.marginS
                    visible: seg.width > 64
                    text: root.segmentName(seg.index, seg.label, seg.fstype)
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    pointSize: Style.fontSizeXS
                    font.weight: Style.fontWeightSemiBold
                    color: seg.created ? Colors.mOnPrimary : Colors.mOnSurface
                }

                TapHandler {
                    enabled: root.clickable && !seg.created
                    onTapped: root.partitionClicked(seg.number)
                }

                HoverHandler {
                    enabled: root.clickable && !seg.created
                    cursorShape: Qt.PointingHandCursor
                }
            }
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Style.marginL

        Repeater {
            model: root.partitions

            Row {
                id: entry

                required property int index
                required property string device
                required property real sizeBytes
                required property string fstype
                required property string label

                spacing: Style.marginXS

                Rectangle {
                    anchors.verticalCenter: entry.verticalCenter
                    width: 10
                    height: 10
                    radius: 3
                    color: root.segmentColor(entry.index, entry.fstype)
                }

                NText {
                    anchors.verticalCenter: entry.verticalCenter
                    text: entry.device !== ""
                        ? qsTr("%1 · %2 · %3").arg(root.segmentName(entry.index, entry.label, entry.fstype)).arg(entry.device).arg(Fmt.formatSize(entry.sizeBytes))
                        : qsTr("%1 · %2").arg(root.segmentName(entry.index, entry.label, entry.fstype)).arg(Fmt.formatSize(entry.sizeBytes))
                    pointSize: Style.fontSizeXS
                    color: Colors.mOnSurfaceVariant
                }
            }
        }
    }
}
