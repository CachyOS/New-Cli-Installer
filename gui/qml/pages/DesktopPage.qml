pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Calamares packagechooser for the desktop: a grid of static thumbnails and a
// detail pane that animates only the selected desktop. desktopList decides
// what is offered; the functions below only add the presentation.
WizardPage {
    id: root

    readonly property string assets: "qrc:/qt/qml/CachyInstaller/assets/desktops/"
    readonly property real pageWidth: Math.min(root.availableWidth, root.maximumContentWidth)
    readonly property bool sideBySide: root.pageWidth >= 760

    function desktopName(key: string): string {
        switch (key) {
        case "kde":
            return qsTr("KDE Plasma");
        case "gnome":
            return qsTr("GNOME");
        case "xfce":
            return qsTr("Xfce");
        case "budgie":
            return qsTr("Budgie");
        case "cinnamon":
            return qsTr("Cinnamon");
        case "cosmic":
            return qsTr("COSMIC");
        case "i3wm":
            return qsTr("i3");
        case "hyprland":
            return qsTr("Hyprland");
        case "niri":
            return qsTr("Niri");
        case "lxde":
            return qsTr("LXDE");
        case "lxqt":
            return qsTr("LXQt");
        case "mate":
            return qsTr("MATE");
        case "qtile":
            return qsTr("Qtile");
        case "sway":
            return qsTr("Sway");
        case "mangowm":
            return qsTr("MangoWM");
        case "wayfire":
            return qsTr("Wayfire");
        case "bspwm":
            return qsTr("bspwm");
        case "openbox":
            return qsTr("Openbox");
        }
        return key;
    }

    function desktopDescription(key: string): string {
        switch (key) {
        case "kde":
            return qsTr("A full-featured, highly customisable desktop with a familiar layout and a complete set of applications.");
        case "gnome":
            return qsTr("A clean, focused desktop built around an activities overview and simple, consistent applications.");
        case "xfce":
            return qsTr("A lightweight, traditional desktop that is fast and low on resources while staying easy to use.");
        case "budgie":
            return qsTr("A modern desktop with a simple, elegant design and a sidebar for notifications and widgets.");
        case "cinnamon":
            return qsTr("A traditional desktop with a panel and start menu, familiar to anyone coming from Windows.");
        case "cosmic":
            return qsTr("A new Rust-based desktop with optional auto-tiling, a responsive design and a modular architecture.");
        case "i3wm":
            return qsTr("A keyboard-driven tiling window manager for X11 with tiling, stacking and tabbed layouts.");
        case "hyprland":
            return qsTr("A dynamic tiling Wayland compositor with smooth animations and extensive customisation.");
        case "niri":
            return qsTr("A scrollable-tiling Wayland compositor: windows are arranged in columns on an endless strip.");
        case "lxde":
            return qsTr("A very light and fast desktop for older hardware, keeping resource usage low.");
        case "lxqt":
            return qsTr("A lightweight Qt desktop with a classic layout that stays out of your way.");
        case "mate":
            return qsTr("The continuation of GNOME 2: an intuitive, traditional desktop.");
        case "qtile":
            return qsTr("A tiling window manager for X11, configured in Python.");
        case "sway":
            return qsTr("A tiling Wayland compositor and drop-in replacement for i3 that reads your existing i3 configuration.");
        case "mangowm":
            return qsTr("A Wayland compositor with Dank Material Shell and CachyOS-provided dotfiles.");
        case "wayfire":
            return qsTr("A lightweight, extendable Wayland compositor with 3D effects.");
        case "bspwm":
            return qsTr("A tiling window manager that arranges windows as the leaves of a binary tree, controlled through messages.");
        case "openbox":
            return qsTr("A highly configurable floating window manager with extensive standards support.");
        }
        return "";
    }

    function desktopImage(key: string): string {
        switch (key) {
        case "i3wm":
            return root.assets + "i3.webp";
        case "bspwm":
            return root.assets + "no-selection.png";
        case "kde":
        case "gnome":
        case "xfce":
        case "budgie":
        case "cinnamon":
        case "cosmic":
        case "hyprland":
        case "niri":
        case "lxde":
        case "lxqt":
        case "mate":
        case "qtile":
        case "sway":
        case "mangowm":
        case "wayfire":
        case "openbox":
            return root.assets + key + ".webp";
        }
        return root.assets + "no-selection.png";
    }

    function profileDescription(key: string): string {
        const profiles = InstallerBackend.serverProfiles;
        for (let i = 0; i < profiles.length; ++i) {
            if (profiles[i].key === key)
                return profiles[i].description;
        }
        return "";
    }

    title: qsTr("Desktop")
    subtitle: qsTr("Choose how CachyOS looks and feels. You can add other desktops later.")

    GridLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: root.sideBySide ? 300 : 560
        visible: !InstallerBackend.serverMode
        columns: root.sideBySide ? 2 : 1
        columnSpacing: Style.marginL
        rowSpacing: Style.marginL

        GridView {
            id: grid

            readonly property int columns: Math.max(2, Math.floor((root.sideBySide ? root.pageWidth * 0.42 : root.pageWidth) / 168))

            // Room for the scroll bar beside the last column.
            Layout.preferredWidth: grid.columns * grid.cellWidth + Style.marginS
            Layout.fillHeight: true
            Layout.minimumHeight: 160
            cellWidth: 168
            cellHeight: 132
            clip: true
            reuseItems: true
            cacheBuffer: grid.cellHeight * 2
            boundsBehavior: Flickable.StopAtBounds
            model: InstallerBackend.desktopList
            currentIndex: InstallerBackend.desktopList.indexOf(InstallerBackend.desktop)
            highlightFollowsCurrentItem: false
            activeFocusOnTab: true
            keyNavigationEnabled: false
            Accessible.role: Accessible.List
            Accessible.name: qsTr("Desktops")

            // Arrow keys pick, as a radio group does; currentIndex stays bound to the backend.
            function pick(delta: int): void {
                const next = Math.max(0, Math.min(grid.count - 1, grid.currentIndex + delta));
                InstallerBackend.desktop = InstallerBackend.desktopList[next];
            }

            Keys.onLeftPressed: grid.pick(-1)
            Keys.onRightPressed: grid.pick(1)
            Keys.onUpPressed: grid.pick(-grid.columns)
            Keys.onDownPressed: grid.pick(grid.columns)
            Component.onCompleted: grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)

            ScrollBar.vertical: ScrollBar {
                id: gridBar
                policy: ScrollBar.AsNeeded

                contentItem: Rectangle {
                    implicitWidth: Math.round(6 * Style.uiScaleRatio)
                    radius: width / 2
                    color: Qt.alpha(Colors.mHover, 0.8)
                    opacity: gridBar.size < 1 ? 1 : 0
                }
            }

            delegate: Item {
                id: cell

                required property int index
                required property string modelData

                width: grid.cellWidth
                height: grid.cellHeight

                Card {
                    anchors.fill: parent
                    anchors.margins: Style.marginXS
                    selectable: true
                    selected: cell.modelData === InstallerBackend.desktop
                    Accessible.name: root.desktopName(cell.modelData)
                    onClicked: InstallerBackend.desktop = cell.modelData

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: Style.marginS
                        spacing: Style.marginXS

                        // First frame only: thumbnails never animate.
                        Image {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            source: root.desktopImage(cell.modelData)
                            sourceSize: Qt.size(320, 180)
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            cache: true
                            clip: true
                        }

                        NText {
                            Layout.fillWidth: true
                            text: root.desktopName(cell.modelData)
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.NoWrap
                            elide: Text.ElideRight
                            font.weight: Style.fontWeightSemiBold
                        }
                    }
                }
            }
        }

        Card {
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: detail.implicitHeight + 2 * Style.marginL

            ColumnLayout {
                id: detail
                anchors.fill: parent
                anchors.margins: Style.marginL
                spacing: Style.marginM

                NText {
                    id: nameText
                    Layout.fillWidth: true
                    text: root.desktopName(InstallerBackend.desktop)
                    pointSize: Style.fontSizeXXL
                    font.weight: Style.fontWeightBold
                }

                // The one animation on the page: only the selected desktop decodes.
                AnimatedImage {
                    id: preview

                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.round(preview.width * 9 / 16)
                    // Shrinks before the description is pushed out of the card.
                    Layout.maximumHeight: Math.max(0, detail.height - nameText.implicitHeight - descriptionText.implicitHeight - 3 * detail.spacing)
                    source: root.desktopImage(InstallerBackend.desktop)
                    sourceSize.width: Math.round(preview.width)
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                    playing: preview.visible
                    Accessible.role: Accessible.Graphic
                    Accessible.name: qsTr("%1 screenshot").arg(root.desktopName(InstallerBackend.desktop))
                }

                NText {
                    id: descriptionText
                    Layout.fillWidth: true
                    text: root.desktopDescription(InstallerBackend.desktop)
                    color: Colors.mOnSurfaceVariant
                }

                Item {
                    Layout.fillHeight: true
                }
            }
        }
    }

    EmptyState {
        Layout.fillHeight: true
        visible: InstallerBackend.serverMode
        icon: "server"
        title: qsTr("No desktop")
        text: qsTr("The server starts in text mode. You can install a desktop later.")
    }

    Card {
        Layout.fillWidth: true
        visible: InstallerBackend.advanced
        implicitHeight: advancedColumn.implicitHeight + 2 * Style.marginL

        ColumnLayout {
            id: advancedColumn
            anchors.fill: parent
            anchors.margins: Style.marginL
            spacing: Style.marginM

            GridLayout {
                Layout.fillWidth: true
                columns: root.sideBySide ? 2 : 1
                columnSpacing: Style.marginXL
                rowSpacing: Style.marginM
                uniformCellWidths: true

                NComboBox {
                    Layout.fillWidth: true
                    label: qsTr("Kernel")
                    minimumWidth: 220
                    labelRatio: 0.3
                    model: InstallerBackend.kernelList
                    currentKey: InstallerBackend.kernel
                    onSelected: function (key: string) {
                        InstallerBackend.kernel = key;
                    }
                }

                NToggle {
                    Layout.fillWidth: true
                    label: qsTr("Server install")
                    description: InstallerBackend.serverProfiles.length > 0 ? qsTr("No desktop; a server profile instead") : qsTr("No server profiles available")
                    enabled: InstallerBackend.serverProfiles.length > 0
                    checked: InstallerBackend.serverMode
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: qsTr("Server install")
                    Accessible.checkable: true
                    Accessible.checked: InstallerBackend.serverMode
                    onToggled: function (checked: bool) {
                        InstallerBackend.serverMode = checked;
                    }
                }
            }

            NComboBox {
                Layout.fillWidth: true
                visible: InstallerBackend.serverMode
                label: qsTr("Server profile")
                description: root.profileDescription(InstallerBackend.serverProfile)
                minimumWidth: 260
                model: InstallerBackend.serverProfiles
                currentKey: InstallerBackend.serverProfile
                onSelected: function (key: string) {
                    InstallerBackend.serverProfile = key;
                }
            }

            NLabel {
                Layout.fillWidth: true
                visible: InstallerBackend.serverMode
                label: qsTr("Administrator SSH public key")
                description: qsTr("Added to the user's authorized_keys, so the server can be reached without a password.")
            }

            TextArea {
                id: sshKey
                Layout.fillWidth: true
                Layout.preferredHeight: Math.round(Style.baseWidgetSize * 2.4)
                visible: InstallerBackend.serverMode
                text: InstallerBackend.sshKey
                placeholderText: "ssh-ed25519 AAAA… user@host"
                placeholderTextColor: Qt.alpha(Colors.mOnSurfaceVariant, 0.6)
                wrapMode: TextEdit.WrapAnywhere
                color: Colors.mOnSurface
                selectionColor: Colors.mPrimary
                selectedTextColor: Colors.mOnPrimary
                font.family: Style.fontFamily
                font.pointSize: Style.fontSizeS
                padding: Style.marginM
                Accessible.name: qsTr("Administrator SSH public key")
                onTextChanged: InstallerBackend.sshKey = sshKey.text

                background: Rectangle {
                    radius: Style.iRadiusS
                    color: Colors.mSurface
                    border.width: Style.borderS
                    border.color: sshKey.activeFocus ? Colors.mSecondary : Colors.mOutline
                }
            }
        }
    }
}
