pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Calamares finished module. The backend only comes here on success; a
// failed or cancelled run is still handled in case that ever changes.
WizardPage {
    id: root

    readonly property bool succeeded: InstallerBackend.installState === InstallerBackend.Succeeded
    property bool rebootFailed: false
    property bool rebooting: false

    Connections {
        target: InstallerBackend

        function onRebootFailed(): void {
            root.rebooting = false;
            root.rebootFailed = true;
        }
    }

    title: root.succeeded ? "" : InstallerBackend.installState === InstallerBackend.Cancelled
        ? qsTr("Installation cancelled") : qsTr("Installation failed")

    Item {
        Layout.fillHeight: true
        visible: root.succeeded
    }

    ColumnLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        Layout.maximumWidth: 560
        Layout.alignment: Qt.AlignHCenter
        visible: root.succeeded
        spacing: Style.marginL

        NIcon {
            Layout.alignment: Qt.AlignHCenter
            icon: "circle-check"
            pointSize: Style.fontSizeXXXL * 2
            color: Colors.mPrimary
        }

        NText {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("CachyOS is installed")
            pointSize: Style.fontSizeXXXL
            font.weight: Style.fontWeightBold
            wrapMode: Text.Wrap
            Accessible.role: Accessible.Heading
            Accessible.name: text
        }

        NText {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("Restart to start using your new system. Remove the installation medium when the computer turns off.")
            pointSize: Style.fontSizeL
            color: Colors.mOnSurfaceVariant
            wrapMode: Text.Wrap
        }

        Notice {
            Layout.fillWidth: true
            visible: root.rebootFailed
            kind: "warning"
            text: qsTr("The computer could not be restarted automatically. Restart it from the system menu.")
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: Style.marginM
            spacing: Style.marginM

            NButton {
                text: qsTr("Stay in live session")
                outlined: true
                onClicked: Qt.quit()
            }

            NButton {
                text: root.rebooting ? qsTr("Restarting…") : qsTr("Restart now")
                icon: "rotate-clockwise"
                enabled: !root.rebooting
                onClicked: {
                    root.rebootFailed = false;
                    root.rebooting = true;
                    InstallerBackend.reboot();
                }
            }
        }
    }

    Item {
        Layout.fillHeight: true
        visible: root.succeeded
    }

    Notice {
        Layout.fillWidth: true
        visible: !root.succeeded
        kind: "danger"
        text: InstallerBackend.errorMessage
    }

    InstallLog {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 160
        visible: !root.succeeded
    }

    NButton {
        Layout.alignment: Qt.AlignRight
        visible: !root.succeeded
        text: qsTr("Back to review")
        icon: "chevron-left"
        onClicked: InstallerBackend.goToStep(InstallerBackend.Review)
    }
}
