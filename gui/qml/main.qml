pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

ApplicationWindow {
    id: window

    // Pages exist only while shown; their state lives in the backend.
    component PageSlot: Loader {
        id: slot
        active: StackLayout.isCurrentItem
        onLoaded: fade.restart()

        OpacityAnimator {
            id: fade
            target: slot
            from: 0
            to: 1
            duration: 140
            easing.type: Easing.OutCubic
        }
    }

    readonly property bool onWizardStep: InstallerBackend.currentPage < InstallerBackend.Install
    readonly property bool canGoBack: window.onWizardStep && InstallerBackend.currentPage !== InstallerBackend.Welcome
        && InstallerBackend.canGoBack && !InstallerBackend.isInstalling

    function goBack(): void {
        InstallerBackend.goToStep(InstallerBackend.currentPage - 1);
    }

    function goNext(): void {
        if (InstallerBackend.currentPage === InstallerBackend.Review)
            InstallerBackend.startInstallation();
        else
            InstallerBackend.currentPage = InstallerBackend.currentPage + 1;
    }

    visible: true
    width: 1100
    height: 680
    minimumWidth: 1024
    minimumHeight: 600
    title: "CachyOS Installer"
    color: Colors.mSurface

    // Closing the window must not cut a running install short.
    onClosing: function (close: CloseEvent) {
        if (InstallerBackend.isInstalling) {
            close.accepted = false;
            quitDialog.open();
        }
    }

    Shortcut {
        sequences: [StandardKey.Back]
        enabled: window.canGoBack
        onActivated: window.goBack()
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        // Esc bubbles up here unless a field or popup takes it.
        focus: true
        Keys.onEscapePressed: window.close()

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: InstallerBackend.currentPage

            PageSlot {
                sourceComponent: WelcomePage {}
            }
            PageSlot {
                sourceComponent: RegionPage {}
            }
            PageSlot {
                sourceComponent: DiskPage {}
            }
            PageSlot {
                sourceComponent: DesktopPage {}
            }
            PageSlot {
                sourceComponent: SoftwarePage {}
            }
            PageSlot {
                sourceComponent: AccountPage {}
            }
            PageSlot {
                sourceComponent: ReviewPage {}
            }
            PageSlot {
                sourceComponent: InstallPage {}
            }
            PageSlot {
                sourceComponent: FinishedPage {}
            }
        }

        WizardFooter {
            Layout.fillWidth: true
            visible: window.onWizardStep
            currentStep: InstallerBackend.currentPage
            backVisible: window.canGoBack
            nextEnabled: InstallerBackend.canGoNext
                && (InstallerBackend.currentPage !== InstallerBackend.Account || WizardState.usersValid)
            finalStep: InstallerBackend.currentPage === InstallerBackend.Review
            onBack: window.goBack()
            onNext: window.goNext()
            onStepRequested: function (step: int) {
                InstallerBackend.goToStep(step);
            }
        }
    }

    Dialog {
        id: quitDialog

        readonly property bool installing: InstallerBackend.isInstalling
        property bool quitRequested: false

        // Quit once the worker has stopped, so its cleanup (unmounts) runs.
        onInstallingChanged: {
            if (quitDialog.installing)
                return;
            if (quitDialog.quitRequested)
                Qt.quit();
            else
                quitDialog.close();
        }
        onOpened: keepButton.forceActiveFocus()

        anchors.centerIn: Overlay.overlay
        width: Math.min(460, window.width - 2 * Style.marginXL)
        modal: true
        padding: Style.marginXL
        title: qsTr("Installation in progress")
        closePolicy: quitDialog.quitRequested ? Popup.NoAutoClose : Popup.CloseOnEscape

        background: Rectangle {
            color: Colors.mSurfaceVariant
            radius: Style.radiusS
            border.width: Style.borderS
            border.color: Colors.mOutline
        }

        contentItem: ColumnLayout {
            spacing: Style.marginL

            NText {
                Layout.fillWidth: true
                text: quitDialog.title
                pointSize: Style.fontSizeXL
                font.weight: Style.fontWeightBold
            }

            NText {
                Layout.fillWidth: true
                text: quitDialog.quitRequested
                    ? qsTr("Stopping the installation. The installer closes once it has cleaned up.")
                    : qsTr("Stopping now leaves the target disk partly installed and not bootable.")
                color: Colors.mOnSurfaceVariant
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: Style.marginM

                NBusyIndicator {
                    visible: quitDialog.quitRequested
                    running: visible
                    size: Style.baseWidgetSize * 0.8
                }

                NButton {
                    visible: !quitDialog.quitRequested
                    text: qsTr("Stop and quit")
                    outlined: true
                    backgroundColor: Colors.mError
                    hoverColor: Colors.mError
                    textHoverColor: Colors.mOnError
                    onClicked: {
                        quitDialog.quitRequested = true;
                        InstallerBackend.cancelInstallation();
                    }
                }

                NButton {
                    id: keepButton
                    visible: !quitDialog.quitRequested
                    text: qsTr("Keep running")
                    onClicked: quitDialog.close()
                }
            }
        }
    }
}
