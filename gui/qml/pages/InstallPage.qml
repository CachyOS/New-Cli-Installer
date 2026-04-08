pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Progress of run_from_config. Success moves on to Finished; a failed or
// cancelled run stays here with the log open and a way back to Review
// (leaving Install resets the backend to Idle).
WizardPage {
    id: root

    readonly property int phase: InstallerBackend.installState
    readonly property bool running: root.phase === InstallerBackend.Running
    readonly property bool cancelling: root.phase === InstallerBackend.Cancelling
    readonly property bool stopped: root.phase === InstallerBackend.Failed || root.phase === InstallerBackend.Cancelled
    readonly property int percent: Math.round(InstallerBackend.installProgress * 100)
    property bool detailsOpen: false
    property bool confirmingCancel: false
    readonly property bool showLog: root.detailsOpen || root.stopped

    onRunningChanged: {
        if (!root.running)
            root.confirmingCancel = false;
    }

    title: root.phase === InstallerBackend.Failed ? qsTr("Installation failed")
        : root.phase === InstallerBackend.Cancelled ? qsTr("Installation cancelled") : qsTr("Installing CachyOS")
    subtitle: root.stopped ? "" : qsTr("This takes a while. You can keep using the live session meanwhile.")

    // slideshow area; gives way to the log when details are open
    Image {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 80
        Layout.maximumHeight: 320
        visible: !root.showLog
        source: "qrc:/qt/qml/CachyInstaller/assets/branding/welcome.png"
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        Accessible.ignored: true
    }

    Notice {
        Layout.fillWidth: true
        visible: root.stopped
        kind: "danger"
        title: root.phase === InstallerBackend.Cancelled ? qsTr("The installation was stopped") : qsTr("Something went wrong")
        text: InstallerBackend.errorMessage
    }

    ColumnLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        visible: !root.stopped
        spacing: Style.marginS

        RowLayout {
            Layout.fillWidth: true
            spacing: Style.marginM

            NText {
                Layout.fillWidth: true
                text: InstallerBackend.installStatus
                pointSize: Style.fontSizeXL
                font.weight: Style.fontWeightSemiBold
                wrapMode: Text.Wrap
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }

            NText {
                Layout.alignment: Qt.AlignBottom
                text: qsTr("%1%").arg(root.percent)
                pointSize: Style.fontSizeXL
                font.weight: Style.fontWeightBold
                color: Colors.mPrimary
            }
        }

        NLinearGauge {
            Layout.fillWidth: true
            Layout.preferredHeight: 8
            orientation: Qt.Horizontal
            ratio: InstallerBackend.installProgress
            Accessible.role: Accessible.ProgressBar
            Accessible.name: qsTr("Installation progress")
            Accessible.description: qsTr("%1%").arg(root.percent)
        }

        NText {
            Layout.fillWidth: true
            text: InstallerBackend.lastLogLine
            pointSize: Style.fontSizeS
            family: "monospace"
            color: Colors.mOnSurfaceVariant
            elide: Text.ElideRight
            maximumLineCount: 1
            textFormat: Text.PlainText
        }
    }

    InstallLog {
        id: log

        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 160
        visible: root.showLog
    }

    RowLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        spacing: Style.marginM

        NButton {
            visible: !root.stopped
            text: root.detailsOpen ? qsTr("Hide details") : qsTr("Show details")
            icon: "terminal-2"
            flat: true
            onClicked: root.detailsOpen = !root.detailsOpen
        }

        NButton {
            id: copyButton

            visible: root.showLog && log.count > 0
            text: copiedTimer.running ? qsTr("Copied") : qsTr("Copy log")
            icon: copiedTimer.running ? "check" : "copy"
            flat: true
            Accessible.name: qsTr("Copy log")
            onClicked: {
                log.copyAll();
                copiedTimer.restart();
            }

            Timer {
                id: copiedTimer
                interval: 2000
            }
        }

        Item {
            Layout.fillWidth: true
        }

        NText {
            visible: root.confirmingCancel
            text: qsTr("Stopping leaves the disk partly installed and not bootable.")
            pointSize: Style.fontSizeS
            color: Colors.mError
            wrapMode: Text.Wrap
            Layout.fillWidth: true
            Layout.maximumWidth: 320
        }

        NButton {
            visible: root.running && root.confirmingCancel
            text: qsTr("Keep installing")
            outlined: true
            onClicked: root.confirmingCancel = false
        }

        NButton {
            visible: root.running || root.cancelling
            enabled: root.running
            text: root.cancelling ? qsTr("Cancelling…") : root.confirmingCancel ? qsTr("Stop installation") : qsTr("Cancel")
            icon: "player-stop"
            outlined: !root.confirmingCancel
            backgroundColor: Colors.mError
            textColor: Colors.mOnError
            hoverColor: Colors.mError
            textHoverColor: Colors.mOnError
            Accessible.name: qsTr("Cancel installation")
            onClicked: {
                if (root.confirmingCancel)
                    InstallerBackend.cancelInstallation();
                else
                    root.confirmingCancel = true;
            }
        }

        NButton {
            visible: root.stopped
            text: qsTr("Back to review")
            icon: "chevron-left"
            onClicked: InstallerBackend.goToStep(InstallerBackend.Review)
        }
    }
}
