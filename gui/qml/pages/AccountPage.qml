pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Calamares users module. The login follows the full name until it is edited
// (InstallerBackend.setFullName); WizardState.usersValid gates Continue.
WizardPage {
    id: root

    readonly property bool wide: root.availableWidth >= 640
    // empty fields stay quiet; Continue is still off until they are valid
    readonly property string loginError: InstallerBackend.username !== "" ? InstallerBackend.usernameError : ""
    readonly property string hostnameError: InstallerBackend.hostname !== "" ? InstallerBackend.hostnameError : ""
    readonly property string passwordError: InstallerBackend.userPassword !== "" && InstallerBackend.userPasswordError !== "" ? InstallerBackend.userPasswordError
        : WizardState.userPasswordConfirm !== "" && InstallerBackend.userPassword !== WizardState.userPasswordConfirm ? qsTr("The passwords do not match.") : ""
    readonly property string rootPasswordError: WizardState.rootPasswordReused ? ""
        : InstallerBackend.rootPassword !== "" && InstallerBackend.rootPasswordError !== "" ? InstallerBackend.rootPasswordError
        : WizardState.rootPasswordConfirm !== "" && InstallerBackend.rootPassword !== WizardState.rootPasswordConfirm ? qsTr("The administrator passwords do not match.") : ""

    component SectionTitle: NText {
        Layout.fillWidth: true
        Layout.topMargin: Style.marginS
        pointSize: Style.fontSizeL
        font.weight: Style.fontWeightSemiBold
        wrapMode: Text.Wrap
        Accessible.role: Accessible.Heading
        Accessible.name: text
    }

    title: qsTr("Account")
    subtitle: qsTr("Create the account you will use on this computer.")

    GridLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        columns: root.wide ? 2 : 1
        columnSpacing: Style.marginL
        rowSpacing: Style.marginM

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: Style.marginXS

            NTextInput {
                Layout.fillWidth: true
                label: qsTr("Your name")
                placeholderText: qsTr("Full name")
                text: InstallerBackend.fullName
                Accessible.name: qsTr("Your name")
                onTextChanged: InstallerBackend.fullName = text
            }

            InlineError {
                text: InstallerBackend.fullNameError
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            spacing: Style.marginXS

            NTextInput {
                Layout.fillWidth: true
                label: qsTr("Login name")
                placeholderText: qsTr("login")
                text: InstallerBackend.username
                Accessible.name: qsTr("Login name")
                onTextChanged: InstallerBackend.username = text
            }

            InlineError {
                text: root.loginError
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.columnSpan: root.wide ? 2 : 1
            spacing: Style.marginXS

            NTextInput {
                Layout.fillWidth: true
                label: qsTr("Computer name")
                description: qsTr("How this computer appears to others on the network.")
                placeholderText: qsTr("cachyos")
                text: InstallerBackend.hostname
                Accessible.name: qsTr("Computer name")
                onTextChanged: InstallerBackend.hostname = text
            }

            InlineError {
                text: root.hostnameError
            }
        }
    }

    SectionTitle {
        text: qsTr("Password")
    }

    GridLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        columns: root.wide ? 2 : 1
        columnSpacing: Style.marginL
        rowSpacing: Style.marginS

        PasswordField {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            placeholderText: qsTr("Password")
            text: InstallerBackend.userPassword
            Accessible.name: qsTr("Password")
            onTextChanged: InstallerBackend.userPassword = text
        }

        PasswordField {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            placeholderText: qsTr("Repeat password")
            text: WizardState.userPasswordConfirm
            Accessible.name: qsTr("Repeat password")
            onTextChanged: WizardState.userPasswordConfirm = text
        }

        PasswordStrengthMeter {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            password: InstallerBackend.userPassword
        }

        InlineError {
            Layout.preferredWidth: 1
            Layout.alignment: Qt.AlignTop
            text: root.passwordError
        }
    }

    NCheckbox {
        label: qsTr("Log in automatically")
        description: qsTr("Start the desktop without asking for the password.")
        checked: InstallerBackend.autologin
        onToggled: function (checked: bool) {
            InstallerBackend.autologin = checked;
        }
    }

    ColumnLayout {
        Layout.fillHeight: false
        Layout.fillWidth: true
        visible: InstallerBackend.advanced
        spacing: Style.marginM

        SectionTitle {
            text: qsTr("Administrator")
        }

        NCheckbox {
            label: qsTr("Use the same password for the administrator account")
            checked: WizardState.reuseUserPassword
            onToggled: function (checked: bool) {
                WizardState.reuseUserPassword = checked;
            }
        }

        GridLayout {
            Layout.fillWidth: true
            visible: !WizardState.rootPasswordReused
            columns: root.wide ? 2 : 1
            columnSpacing: Style.marginL
            rowSpacing: Style.marginS

            PasswordField {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                placeholderText: qsTr("Administrator password")
                text: InstallerBackend.rootPassword
                Accessible.name: qsTr("Administrator password")
                onTextChanged: InstallerBackend.rootPassword = text
            }

            PasswordField {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                placeholderText: qsTr("Repeat administrator password")
                text: WizardState.rootPasswordConfirm
                Accessible.name: qsTr("Repeat administrator password")
                onTextChanged: WizardState.rootPasswordConfirm = text
            }

            NText {
                Layout.fillWidth: true
                Layout.columnSpan: root.wide ? 2 : 1
                visible: InstallerBackend.rootPassword === ""
                text: qsTr("Choose a password for the administrator (root) account.")
                pointSize: Style.fontSizeS
                color: Colors.mOnSurfaceVariant
                wrapMode: Text.Wrap
            }

            InlineError {
                Layout.columnSpan: root.wide ? 2 : 1
                text: root.rootPasswordError
            }
        }

        NComboBox {
            Layout.fillWidth: true
            label: qsTr("Login shell")
            model: InstallerBackend.shellList
            currentKey: InstallerBackend.shell
            labelRatio: 0.3
            onSelected: function (key: string) {
                InstallerBackend.shell = key;
            }
        }
    }

    Item {
        Layout.fillHeight: true
    }
}
