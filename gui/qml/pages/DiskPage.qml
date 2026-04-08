pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller
import "partition"
import "../components/Partitions.js" as Pt

// Where CachyOS goes. Every mode writes InstallerConfig through
// PartitionEditor; Continue stays off until its plan validates.
WizardPage {
    id: root

    readonly property PartitionEditor editor: InstallerBackend.partitioning
    readonly property int mode: root.editor.mode
    readonly property bool manual: root.mode === PartitionEditor.Manual
    readonly property bool hasDisk: root.editor.device !== "" && root.editor.diskSize > 0
    readonly property string diskName: Pt.diskName(root.editor.disks, root.editor.device)
    readonly property string impact: Pt.impactText(root.editor)

    // The passphrase reaches the editor only once both fields agree, so a
    // mismatch leaves it empty and keeps Continue off.
    property string passphraseEntry
    property string passphraseRepeat
    readonly property string passphraseHint: !root.editor.encrypt || root.manual ? ""
        : root.passphraseEntry === "" ? qsTr("Enter the passphrase you will type at every boot.")
        : root.passphraseRepeat === "" ? qsTr("Repeat the passphrase to confirm it.")
        : root.passphraseEntry !== root.passphraseRepeat ? qsTr("The passphrases do not match.") : ""

    function syncPassphrase(): void {
        root.editor.passphrase = root.passphraseEntry === root.passphraseRepeat ? root.passphraseEntry : "";
    }

    function eraseLayout(size: real, fstype: string): list<var> {
        return [{ number: -1, device: "", startBytes: 0, sizeBytes: size, usedBytes: 0, fstype: fstype, label: "", created: true }];
    }

    Component.onCompleted: {
        root.passphraseEntry = root.editor.passphrase;
        root.passphraseRepeat = root.editor.passphrase;
    }

    title: qsTr("Disk")
    subtitle: qsTr("Choose where to install CachyOS and how to use the disk.")

    RowLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        spacing: Style.marginM

        NComboBox {
            Layout.fillWidth: true
            label: qsTr("Install on")
            placeholder: root.editor.loadingDisks ? qsTr("Looking for disks…") : qsTr("No disk found")
            model: root.editor.disks
            currentKey: root.editor.device
            minimumWidth: 280
            labelRatio: 0.2
            onSelected: function (key: string) {
                root.editor.device = key;
            }
        }

        NBusyIndicator {
            visible: root.editor.loadingDisks || root.editor.loadingTable
            running: visible
            size: Style.baseWidgetSize * 0.7
        }

        NIconButton {
            icon: "refresh"
            tooltipText: qsTr("Look for disks again")
            enabled: !root.editor.loadingDisks
            Accessible.name: qsTr("Rescan disks")
            onClicked: root.editor.refreshDisks()
        }
    }

    ModeSelector {
        Layout.fillHeight: false
        Layout.fillWidth: true
        mode: root.mode
        advanced: InstallerBackend.advanced
        onActivated: function (mode: int) {
            root.editor.mode = mode;
        }
    }

    Loader {
        Layout.fillWidth: true
        active: root.mode === PartitionEditor.Alongside
        visible: active

        sourceComponent: AlongsideEditor {
            editor: root.editor
        }
    }

    Loader {
        Layout.fillWidth: true
        active: root.mode === PartitionEditor.Replace
        visible: active

        sourceComponent: ReplacePicker {
            editor: root.editor
        }
    }

    Loader {
        Layout.fillWidth: true
        active: root.manual
        visible: active

        sourceComponent: ManualEditor {
            editor: root.editor
        }
    }

    // Manual draws its own bar of the plan.
    Card {
        Layout.fillWidth: true
        visible: root.hasDisk && !root.manual
        implicitHeight: bars.implicitHeight + 2 * Style.marginL

        ColumnLayout {
            id: bars

            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Style.marginL
            spacing: Style.marginL

            PartitionBar {
                Layout.fillWidth: true
                caption: qsTr("Now")
                partitions: root.editor.partitions
                totalBytes: root.editor.diskSize
                selectedNumber: root.mode === PartitionEditor.Erase ? -1 : root.editor.target
                clickable: root.mode === PartitionEditor.Replace
                onPartitionClicked: function (number: int) {
                    root.editor.setReplace(number);
                }
            }

            // until a partition is picked there is no "after" to show
            PartitionBar {
                Layout.fillWidth: true
                visible: root.mode === PartitionEditor.Erase || root.editor.target >= 0
                caption: qsTr("After installation")
                partitions: root.mode === PartitionEditor.Erase ? root.eraseLayout(root.editor.diskSize, root.editor.filesystem) : root.editor.layout
                totalBytes: root.editor.diskSize
            }
        }
    }

    Notice {
        Layout.fillWidth: true
        kind: Pt.impactKind(root.mode)
        text: root.impact
    }

    GridLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        columns: width >= 700 ? 2 : 1
        columnSpacing: Style.marginXL
        rowSpacing: Style.marginM

        NComboBox {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            visible: !root.manual
            label: qsTr("Filesystem")
            model: Pt.rootFilesystems(InstallerBackend.filesystemList, root.mode)
            currentKey: root.editor.filesystem
            minimumWidth: 160
            onSelected: function (key: string) {
                root.editor.filesystem = key;
            }
        }

        NComboBox {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            label: qsTr("Boot loader")
            model: InstallerBackend.bootloaderOptions
            currentKey: InstallerBackend.bootloader
            minimumWidth: 160
            onSelected: function (key: string) {
                InstallerBackend.bootloader = key;
            }
        }
    }

    ColumnLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        visible: !root.manual
        spacing: Style.marginM

        NCheckbox {
            Layout.fillWidth: true
            label: qsTr("Encrypt the system")
            description: root.editor.filesystem === "zfs"
                ? qsTr("ZFS native encryption. The passphrase is asked at every boot.")
                : qsTr("LUKS2 on the root partition. The passphrase is asked at every boot.")
            checked: root.editor.encrypt
            onToggled: function (checked: bool) {
                root.editor.encrypt = checked;
            }
        }

        GridLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Style.marginXL
            visible: root.editor.encrypt
            columns: width >= 600 ? 2 : 1
            columnSpacing: Style.marginM
            rowSpacing: Style.marginM

            PasswordField {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                label: qsTr("Passphrase")
                text: root.passphraseEntry
                onTextChanged: {
                    root.passphraseEntry = text;
                    root.syncPassphrase();
                }
            }

            PasswordField {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                label: qsTr("Repeat passphrase")
                text: root.passphraseRepeat
                onTextChanged: {
                    root.passphraseRepeat = text;
                    root.syncPassphrase();
                }
            }
        }

        NText {
            Layout.fillWidth: true
            Layout.leftMargin: Style.marginXL
            visible: root.passphraseHint !== ""
            text: root.passphraseHint
            pointSize: Style.fontSizeS
            color: root.passphraseEntry !== "" && root.passphraseRepeat !== "" ? Colors.mError : Colors.mOnSurfaceVariant
            wrapMode: Text.Wrap
        }
    }

    Notice {
        Layout.fillWidth: true
        visible: root.editor.errors.length > 0
        kind: "danger"
        title: qsTr("This plan cannot be installed yet")
        text: root.editor.errors.join("\n")
    }

    Item {
        Layout.fillHeight: true
    }
}
