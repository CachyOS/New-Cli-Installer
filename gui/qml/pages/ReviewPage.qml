pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller
import "../components/Partitions.js" as Pt

// What run_from_config will do, as InstallerBackend.summary sections, plus
// validate_headless_config's verdict. The footer's Install follows configValid.
WizardPage {
    id: root

    readonly property PartitionEditor editor: InstallerBackend.partitioning

    title: qsTr("Review")
    subtitle: qsTr("Check your choices. Nothing is changed on your computer until you press Install.")

    Notice {
        Layout.fillWidth: true
        kind: Pt.impactKind(root.editor.mode)
        title: root.editor.mode === PartitionEditor.Alongside ? qsTr("A partition will be shrunk") : qsTr("Data will be erased")
        text: Pt.impactText(root.editor)
        visible: text !== ""
    }

    RowLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        visible: InstallerBackend.validating
        spacing: Style.marginS

        NBusyIndicator {
            running: InstallerBackend.validating
            size: Style.baseWidgetSize * 0.6
        }

        NText {
            Layout.fillWidth: true
            text: qsTr("Checking the configuration…")
            color: Colors.mOnSurfaceVariant
            wrapMode: Text.Wrap
        }
    }

    Notice {
        Layout.fillWidth: true
        visible: !InstallerBackend.validating && InstallerBackend.configErrors.length > 0
        kind: "danger"
        title: qsTr("Fix these before installing")
        text: InstallerBackend.configErrors.join("\n")
    }

    GridLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        columns: width >= 720 ? 2 : 1
        columnSpacing: Style.marginM
        rowSpacing: Style.marginM

        Repeater {
            model: InstallerBackend.summary

            Card {
                id: section

                required property string title
                required property int page
                required property list<string> lines

                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                implicitHeight: body.implicitHeight + 2 * Style.marginL
                Accessible.name: section.title

                ColumnLayout {
                    id: body

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: Style.marginL
                    spacing: Style.marginXS

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: Style.marginS

                        NText {
                            Layout.fillWidth: true
                            text: section.title
                            font.weight: Style.fontWeightSemiBold
                            wrapMode: Text.Wrap
                            Accessible.role: Accessible.Heading
                            Accessible.name: section.title
                        }

                        NButton {
                            text: qsTr("Change")
                            flat: true
                            fontSize: Style.fontSizeS
                            Accessible.name: qsTr("Change %1").arg(section.title)
                            onClicked: InstallerBackend.goToStep(section.page)
                        }
                    }

                    Repeater {
                        model: section.lines

                        NText {
                            required property string modelData

                            Layout.fillWidth: true
                            text: modelData
                            color: Colors.mOnSurfaceVariant
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }
        }
    }

    Item {
        Layout.fillHeight: true
    }
}
