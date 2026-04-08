pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller
import "../../components/Format.js" as Fmt
import "../../components/Partitions.js" as Pt

// Pick a partition to shrink, then drag the divider: the left part stays,
// the right part becomes CachyOS. Dragging only previews (previewShrink);
// releasing plans it once (commitShrink).
ColumnLayout {
    id: root

    required property PartitionEditor editor

    // the divider never proposes a root nobody can install into
    readonly property real minInstallBytes: 5 * 1024 * 1024 * 1024
    readonly property real gib: 1024 * 1024 * 1024

    readonly property list<var> candidates: root.shrinkable(root.editor.partitions)
    readonly property int target: root.editor.target
    readonly property real targetSize: root.field(root.editor.partitions, root.target, "sizeBytes", 0)
    readonly property string targetDevice: root.field(root.editor.partitions, root.target, "device", "")
    readonly property string targetName: Pt.partitionName(root.field(root.editor.partitions, root.target, "label", ""),
        root.field(root.editor.partitions, root.target, "fstype", ""))
    readonly property string targetFs: root.field(root.editor.partitions, root.target, "fstype", "")

    readonly property bool busy: root.bound(root.editor.shrinkBounds, root.target, "busy", false)
    readonly property string boundsError: root.bound(root.editor.shrinkBounds, root.target, "error", "")
    readonly property real minKeep: root.bound(root.editor.shrinkBounds, root.target, "min", 0)
    readonly property real maxKeep: Math.max(root.minKeep,
        Math.min(root.bound(root.editor.shrinkBounds, root.target, "max", 0), root.targetSize - root.minInstallBytes))
    readonly property bool measured: root.minKeep > 0 && !root.busy && root.boundsError === ""
    readonly property real keep: root.editor.keepBytes

    function shrinkable(parts: list<var>): list<var> {
        const out = [];
        for (const part of parts) {
            if (part.shrinkable)
                out.push(part);
        }
        return out;
    }

    function field(parts: list<var>, number: int, key: string, fallback: var): var {
        const part = Pt.partitionByNumber(parts, number);
        return part !== null ? part[key] : fallback;
    }

    function bound(bounds: var, number: int, key: string, fallback: var): var {
        const entry = bounds[String(number)];
        return entry !== undefined && entry[key] !== undefined ? entry[key] : fallback;
    }

    function keepAt(x: real, width: real): real {
        return Math.max(root.minKeep, Math.min(root.maxKeep, x / Math.max(1, width) * root.targetSize));
    }

    function nudge(bytes: real): void {
        root.editor.previewShrink(Math.max(root.minKeep, Math.min(root.maxKeep, root.keep + bytes)));
        root.editor.commitShrink();
    }

    spacing: Style.marginM

    NText {
        Layout.fillWidth: true
        text: root.candidates.length === 0 && !root.editor.loadingTable
            ? qsTr("No partition on this disk can be shrunk. Only unmounted ext4 and NTFS partitions can make room.")
            : qsTr("Choose the partition to make room on.")
        color: Colors.mOnSurfaceVariant
        wrapMode: Text.Wrap
    }

    ListView {
        id: list

        Layout.fillWidth: true
        implicitHeight: list.contentHeight
        interactive: false
        spacing: Style.marginXS
        model: root.candidates
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Partitions to shrink")

        delegate: Card {
            id: row

            required property int number
            required property string device
            required property real sizeBytes
            required property real usedBytes
            required property string fstype
            required property string label

            width: list.width
            implicitHeight: rowLayout.implicitHeight + 2 * Style.marginM
            selectable: true
            selected: root.target === row.number
            Accessible.name: qsTr("%1, %2").arg(row.device).arg(Pt.partitionName(row.label, row.fstype))
            onClicked: root.editor.setAlongside(row.number, 0)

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
                    text: row.usedBytes > 0
                        ? qsTr("%1 of %2 used").arg(Fmt.formatSize(row.usedBytes)).arg(Fmt.formatSize(row.sizeBytes))
                        : Fmt.formatSize(row.sizeBytes)
                    color: Colors.mOnSurfaceVariant
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.busy
        spacing: Style.marginS

        NBusyIndicator {
            running: root.busy
            size: Style.baseWidgetSize * 0.6
        }

        NText {
            Layout.fillWidth: true
            text: qsTr("Measuring how far %1 can shrink…").arg(root.targetDevice)
            color: Colors.mOnSurfaceVariant
            wrapMode: Text.Wrap
        }
    }

    InlineError {
        text: root.boundsError
    }

    ColumnLayout {
        Layout.fillWidth: true
        visible: root.measured && root.keep > 0
        spacing: Style.marginS

        NText {
            Layout.fillWidth: true
            text: qsTr("Drag the divider to share %1 between %2 and CachyOS.").arg(Fmt.formatSize(root.targetSize)).arg(root.targetName)
            font.weight: Style.fontWeightSemiBold
            wrapMode: Text.Wrap
        }

        Item {
            id: split

            readonly property real keepFrac: root.keep / Math.max(1, root.targetSize)

            Layout.fillWidth: true
            implicitHeight: 52
            activeFocusOnTab: true
            Accessible.role: Accessible.Slider
            Accessible.name: qsTr("Space kept on %1").arg(root.targetDevice)
            Accessible.description: qsTr("Keep %1, CachyOS gets %2").arg(Fmt.formatSize(root.keep)).arg(Fmt.formatSize(root.targetSize - root.keep))
            Keys.onLeftPressed: root.nudge(-root.gib)
            Keys.onRightPressed: root.nudge(root.gib)
            Keys.onDownPressed: root.nudge(-10 * root.gib)
            Keys.onUpPressed: root.nudge(10 * root.gib)

            Rectangle {
                id: keepPart

                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: split.width * split.keepFrac
                radius: Style.radiusXS
                color: Pt.fsColor(root.targetFs) !== "" ? Pt.fsColor(root.targetFs) : Colors.mSecondary

                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - Style.marginM
                    visible: keepPart.width > 90
                    spacing: 0

                    NText {
                        Layout.fillWidth: true
                        text: root.targetName
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        pointSize: Style.fontSizeS
                        font.weight: Style.fontWeightSemiBold
                        color: Colors.mOnSurface
                    }

                    NText {
                        Layout.fillWidth: true
                        text: Fmt.formatSize(root.keep)
                        horizontalAlignment: Text.AlignHCenter
                        pointSize: Style.fontSizeS
                        color: Colors.mOnSurface
                    }
                }
            }

            Rectangle {
                id: cachyPart

                anchors.left: keepPart.right
                anchors.leftMargin: Style.marginXS
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                radius: Style.radiusXS
                color: Colors.mPrimary

                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - Style.marginM
                    visible: cachyPart.width > 90
                    spacing: 0

                    NText {
                        Layout.fillWidth: true
                        text: qsTr("CachyOS")
                        horizontalAlignment: Text.AlignHCenter
                        pointSize: Style.fontSizeS
                        font.weight: Style.fontWeightSemiBold
                        color: Colors.mOnPrimary
                    }

                    NText {
                        Layout.fillWidth: true
                        text: Fmt.formatSize(root.targetSize - root.keep)
                        horizontalAlignment: Text.AlignHCenter
                        pointSize: Style.fontSizeS
                        color: Colors.mOnPrimary
                    }
                }
            }

            Rectangle {
                id: handle

                x: Math.round(keepPart.width + Style.marginXS / 2 - handle.width / 2)
                anchors.verticalCenter: parent.verticalCenter
                width: 14
                height: parent.height + Style.marginS
                radius: width / 2
                color: dragArea.pressed || split.activeFocus ? Colors.mPrimary : Colors.mOnSurface
                border.color: Colors.mSurface
                border.width: Style.borderM

                Column {
                    anchors.centerIn: parent
                    spacing: 3

                    Repeater {
                        model: 3

                        Rectangle {
                            width: 4
                            height: 4
                            radius: 2
                            color: Colors.mSurface
                        }
                    }
                }
            }

            // the whole bar is the hit area: press anywhere to move the divider there
            MouseArea {
                id: dragArea

                anchors.fill: parent
                anchors.topMargin: -Style.marginS
                anchors.bottomMargin: -Style.marginS
                cursorShape: Qt.SizeHorCursor
                preventStealing: true
                onPressed: function (mouse: MouseEvent) {
                    split.forceActiveFocus();
                    root.editor.previewShrink(root.keepAt(mouse.x, split.width));
                }
                onPositionChanged: function (mouse: MouseEvent) {
                    if (dragArea.pressed)
                        root.editor.previewShrink(root.keepAt(mouse.x, split.width));
                }
                onReleased: root.editor.commitShrink()
                onCanceled: root.editor.commitShrink()
            }
        }

        NText {
            Layout.fillWidth: true
            text: qsTr("%1 keeps at least %2 for its files; CachyOS needs at least %3.")
                .arg(root.targetDevice).arg(Fmt.formatSize(root.minKeep)).arg(Fmt.formatSize(root.minInstallBytes))
            pointSize: Style.fontSizeS
            color: Colors.mOnSurfaceVariant
            wrapMode: Text.Wrap
        }
    }
}
