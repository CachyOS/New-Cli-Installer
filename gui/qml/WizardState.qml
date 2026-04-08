pragma Singleton

import QtQuick
import CachyInstaller

// UI-only state: confirmation fields that never reach the config. Everything
// that is installed lives in InstallerBackend's InstallerConfig.
QtObject {
    id: root

    // The steps shown in the footer, indexed by InstallerBackend.Page (Welcome..Review).
    readonly property list<string> stepTitles: ["Welcome", "Region", "Disk", "Desktop", "Software", "Account", "Review"]

    property string userPasswordConfirm
    // Calamares "Use the same password for the administrator account": leaves root_pass unset.
    property bool reuseUserPassword: true
    // The simple flow never asks for a separate root password.
    readonly property bool rootPasswordReused: !InstallerBackend.advanced || root.reuseUserPassword
    property string rootPasswordConfirm

    // the backend errors are the installer-lib validators the summary applies
    readonly property bool usersValid: InstallerBackend.fullNameError === "" && InstallerBackend.usernameError === ""
        && InstallerBackend.hostnameError === "" && InstallerBackend.userPasswordError === ""
        && InstallerBackend.userPassword === root.userPasswordConfirm
        && (root.rootPasswordReused || (InstallerBackend.rootPassword !== "" && InstallerBackend.rootPasswordError === ""
            && InstallerBackend.rootPassword === root.rootPasswordConfirm))

    onRootPasswordReusedChanged: {
        if (root.rootPasswordReused) {
            InstallerBackend.rootPassword = "";
            root.rootPasswordConfirm = "";
        }
    }
}
