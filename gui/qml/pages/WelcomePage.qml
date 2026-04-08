pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Calamares welcome module: banner, language, requirement checks, the
// advanced-options switch and support links.
WizardPage {
    id: root

    // Failed checks of one kind; mandatory failures block Continue in the backend.
    function failures(mandatory: bool): int {
        const checks = InstallerBackend.requirements;
        let failed = 0;
        for (let i = 0; i < checks.length; ++i) {
            const check = checks[i];
            if (!check.satisfied && check.mandatory === mandatory)
                ++failed;
        }
        return failed;
    }

    readonly property int mandatoryFailures: root.failures(true)
    readonly property int optionalFailures: root.failures(false)

    title: qsTr("Welcome to CachyOS")
    subtitle: qsTr("A few questions, then CachyOS is set up on this computer.")

    Image {
        Layout.fillWidth: true
        Layout.fillHeight: true
        // Gives way first when the window is short.
        Layout.minimumHeight: 0
        Layout.preferredHeight: 0
        Layout.maximumHeight: 200
        // Takes the spare height before the spacer below does.
        Layout.verticalStretchFactor: 100
        source: "qrc:/qt/qml/CachyInstaller/assets/branding/welcome.png"
        fillMode: Image.PreserveAspectFit
        asynchronous: true
        Accessible.ignored: true
    }

    NSearchableComboBox {
        Layout.fillWidth: true
        label: qsTr("Language")
        minimumWidth: 320
        model: InstallerBackend.locales
        currentKey: InstallerBackend.locale
        placeholder: qsTr("Select a language")
        searchPlaceholder: qsTr("Search languages")
        onSelected: function (key: string) {
            InstallerBackend.locale = key;
        }
    }

    Card {
        Layout.fillWidth: true
        implicitHeight: checks.implicitHeight + 2 * Style.marginL

        ColumnLayout {
            id: checks
            anchors.fill: parent
            anchors.margins: Style.marginL
            spacing: Style.marginM

            EmptyState {
                visible: InstallerBackend.checkingRequirements
                busy: true
                title: qsTr("Checking this computer")
            }

            GridLayout {
                Layout.fillWidth: true
                visible: !InstallerBackend.checkingRequirements
                columns: checks.width > 640 ? 2 : 1
                columnSpacing: Style.marginXL
                rowSpacing: Style.marginS

                Repeater {
                    model: InstallerBackend.requirements

                    RowLayout {
                        id: check

                        required property var modelData
                        readonly property bool satisfied: check.modelData.satisfied
                        readonly property bool mandatory: check.modelData.mandatory
                        readonly property string message: check.satisfied ? check.modelData.messageOk : check.modelData.messageFailed

                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignTop
                        spacing: Style.marginS
                        Accessible.role: Accessible.StaticText
                        Accessible.name: check.message

                        NIcon {
                            Layout.alignment: Qt.AlignTop
                            icon: check.satisfied ? "circle-check" : check.mandatory ? "circle-x" : "alert-circle"
                            color: check.satisfied ? Colors.mPrimary : check.mandatory ? Colors.mError : Colors.mWarning
                        }

                        NText {
                            Layout.fillWidth: true
                            text: check.message
                            color: check.satisfied ? Colors.mOnSurface : check.mandatory ? Colors.mError : Colors.mWarning
                        }
                    }
                }
            }

            Notice {
                Layout.fillWidth: true
                visible: !InstallerBackend.checkingRequirements && root.mandatoryFailures > 0
                kind: "danger"
                title: qsTr("This computer does not meet the minimum requirements")
                text: qsTr("Installation cannot continue until the failed checks pass.")
                actionText: qsTr("Retry")
                onActionTriggered: InstallerBackend.refreshRequirements()
            }

            Notice {
                Layout.fillWidth: true
                visible: !InstallerBackend.checkingRequirements && root.mandatoryFailures === 0 && root.optionalFailures > 0
                kind: "warning"
                title: qsTr("Some recommended requirements are not met")
                text: qsTr("You can continue, but some features may be unavailable.")
                actionText: qsTr("Retry")
                onActionTriggered: InstallerBackend.refreshRequirements()
            }
        }
    }

    // Keeps the options row at the bottom on tall windows.
    Item {
        Layout.fillHeight: true
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: Style.marginL

        NToggle {
            Layout.fillWidth: true
            label: qsTr("Advanced options")
            description: qsTr("Show kernel, partition editing, server and administrator options")
            checked: InstallerBackend.advanced
            Accessible.role: Accessible.CheckBox
            Accessible.name: qsTr("Advanced options")
            Accessible.checkable: true
            Accessible.checked: InstallerBackend.advanced
            onToggled: function (checked: bool) {
                InstallerBackend.advanced = checked;
            }
        }

        NButton {
            flat: true
            text: qsTr("Support")
            icon: "lifebuoy"
            Accessible.name: qsTr("Support forum")
            onClicked: Qt.openUrlExternally("https://discuss.cachyos.org")
        }

        NButton {
            flat: true
            text: qsTr("Known issues")
            icon: "bug"
            Accessible.name: qsTr("Known issues")
            onClicked: Qt.openUrlExternally("https://wiki.cachyos.org")
        }
    }
}
