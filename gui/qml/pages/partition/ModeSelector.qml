pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// One card per partitioning mode; Replace and Manual only in advanced mode.
// Arrow keys move the choice, as in a radio group.
GridLayout {
    id: root

    // a PartitionEditor.Mode
    property int mode
    property bool advanced

    signal activated(int mode)

    readonly property int modeCount: root.advanced ? 4 : 2

    function step(delta: int): void {
        root.activated((root.mode + delta + root.modeCount) % root.modeCount);
    }

    component ModeCard: Card {
        id: card

        required property int modeKey
        required property string icon
        required property string title
        required property string description

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.preferredWidth: 1
        implicitHeight: content.implicitHeight + 2 * Style.marginL
        selectable: true
        selected: root.mode === card.modeKey
        Accessible.name: card.title
        Accessible.description: card.description
        onClicked: root.activated(card.modeKey)
        Keys.onLeftPressed: root.step(-1)
        Keys.onUpPressed: root.step(-1)
        Keys.onRightPressed: root.step(1)
        Keys.onDownPressed: root.step(1)

        ColumnLayout {
            id: content

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Style.marginL
            spacing: Style.marginXS

            RowLayout {
                Layout.fillWidth: true
                spacing: Style.marginS

                NIcon {
                    Layout.alignment: Qt.AlignTop
                    icon: card.icon
                    pointSize: Style.fontSizeXL
                    color: card.selected ? Colors.mPrimary : Colors.mOnSurfaceVariant
                }

                NText {
                    Layout.fillWidth: true
                    text: card.title
                    font.weight: Style.fontWeightSemiBold
                    wrapMode: Text.Wrap
                }
            }

            NText {
                Layout.fillWidth: true
                text: card.description
                pointSize: Style.fontSizeS
                color: Colors.mOnSurfaceVariant
                wrapMode: Text.Wrap
            }
        }
    }

    columns: root.width >= 640 ? root.modeCount : 2
    columnSpacing: Style.marginM
    rowSpacing: Style.marginM

    ModeCard {
        modeKey: PartitionEditor.Erase
        icon: "eraser"
        title: qsTr("Erase disk")
        description: qsTr("Use the whole disk. Everything on it is deleted.")
    }

    ModeCard {
        modeKey: PartitionEditor.Alongside
        icon: "layout-columns"
        title: qsTr("Install alongside")
        description: qsTr("Shrink an existing partition and install next to it.")
    }

    ModeCard {
        visible: root.advanced
        modeKey: PartitionEditor.Replace
        icon: "replace"
        title: qsTr("Replace a partition")
        description: qsTr("Format one partition for CachyOS; keep the others.")
    }

    ModeCard {
        visible: root.advanced
        modeKey: PartitionEditor.Manual
        icon: "adjustments-horizontal"
        title: qsTr("Manual partitioning")
        description: qsTr("Create, resize and mount partitions yourself.")
    }
}
