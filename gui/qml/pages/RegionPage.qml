pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Calamares locale + keyboard modules: time zone, language and formats, then
// keyboard model, layout and variant with a test field.
WizardPage {
    id: root

    component SectionHeader: RowLayout {
        id: header

        property string icon
        property string text

        Layout.fillWidth: true
        spacing: Style.marginS

        NIcon {
            icon: header.icon
            pointSize: Style.fontSizeXL
            color: Colors.mPrimary
        }

        NText {
            Layout.fillWidth: true
            text: header.text
            pointSize: Style.fontSizeXL
            font.weight: Style.fontWeightBold
            Accessible.role: Accessible.Heading
            Accessible.name: header.text
        }
    }

    // One-of-many list over a KeyedListModel; rows are recycled, so a long
    // layout list costs only the visible rows.
    component PickList: Rectangle {
        id: pick

        property KeyedListModel model
        property string currentKey
        property string accessibleName

        signal picked(string key)

        // A neighbour of the current row is always instantiated.
        function step(delta: int): void {
            const next = list.itemAtIndex(list.currentIndex + delta) as PickRow;
            if (next)
                pick.picked(next.key);
        }

        function reveal(): void {
            if (list.currentIndex >= 0)
                list.positionViewAtIndex(list.currentIndex, ListView.Center);
        }

        radius: Style.radiusXS
        color: Colors.mSurfaceVariant
        border.width: list.activeFocus ? Style.borderM : Style.borderS
        border.color: list.activeFocus ? Colors.mPrimary : Colors.mOutline

        ListView {
            id: list

            readonly property int rowHeight: Math.round(Style.baseWidgetSize * 0.95)

            anchors.fill: parent
            anchors.margins: Style.marginXS
            clip: true
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: true
            keyNavigationEnabled: false
            highlightMoveDuration: 0
            model: pick.model
            currentIndex: pick.model ? pick.model.indexOfKey(pick.currentKey) : -1
            Accessible.role: Accessible.List
            Accessible.name: pick.accessibleName

            onCountChanged: Qt.callLater(pick.reveal)
            Component.onCompleted: Qt.callLater(pick.reveal)
            // Arrow keys move the selection, as in Calamares.
            Keys.onUpPressed: pick.step(-1)
            Keys.onDownPressed: pick.step(1)

            highlight: Rectangle {
                radius: Style.radiusXXS
                color: Colors.mPrimary
            }

            ScrollBar.vertical: ScrollBar {
                id: bar
                policy: ScrollBar.AsNeeded

                contentItem: Rectangle {
                    implicitWidth: Math.round(6 * Style.uiScaleRatio)
                    radius: width / 2
                    color: Qt.alpha(Colors.mHover, 0.8)
                    opacity: bar.size < 1 ? 1 : 0
                }
            }

            delegate: PickRow {
                width: list.width - (bar.size < 1 ? bar.width : 0)
                height: list.rowHeight
                onTapped: function (key: string) {
                    list.forceActiveFocus();
                    pick.picked(key);
                }
            }
        }
    }

    component PickRow: Item {
        id: row

        required property int index
        required property string key
        required property string label

        readonly property bool current: ListView.isCurrentItem

        signal tapped(string key)

        Accessible.role: Accessible.ListItem
        Accessible.name: row.label
        Accessible.selected: row.current

        Rectangle {
            anchors.fill: parent
            radius: Style.radiusXXS
            visible: hover.hovered && !row.current
            color: Colors.mSurfaceHover
        }

        NText {
            anchors.fill: parent
            anchors.leftMargin: Style.marginM
            anchors.rightMargin: Style.marginM
            text: row.label
            wrapMode: Text.NoWrap
            elide: Text.ElideRight
            font.weight: row.current ? Style.fontWeightSemiBold : Style.fontWeightMedium
            color: row.current ? Colors.mOnPrimary : Colors.mOnSurface
        }

        HoverHandler {
            id: hover
            cursorShape: Qt.PointingHandCursor
        }

        TapHandler {
            onTapped: row.tapped(row.key)
        }
    }

    readonly property bool twoColumns: root.availableWidth > 760
    // The searchable combo keeps its own width; this fills a grid cell beside a short label.
    readonly property real fieldWidth: Math.max(220, (Math.min(root.availableWidth, root.maximumContentWidth) - Style.marginXL) / (root.twoColumns ? 2 : 1) - 120)

    readonly property string region: InstallerBackend.timezone.split("/")[0]
    readonly property string zone: InstallerBackend.timezone.slice(root.region.length + 1)
    // Zones are known once the lists have loaded.
    readonly property list<string> zones: InstallerBackend.loadingLists ? [] : InstallerBackend.zonesForRegion(root.region)

    function selectRegion(region: string): void {
        if (region === root.region)
            return;
        const zones = InstallerBackend.zonesForRegion(region);
        if (zones.length > 0)
            InstallerBackend.timezone = region + "/" + zones[0];
    }

    title: qsTr("Region and keyboard")
    subtitle: qsTr("Time zone, language and keyboard layout of the installed system.")

    EmptyState {
        Layout.fillHeight: true
        visible: InstallerBackend.loadingLists
        busy: true
        title: qsTr("Loading languages and keyboard layouts")
    }

    SectionHeader {
        visible: !InstallerBackend.loadingLists
        icon: "world"
        text: qsTr("Location")
    }

    GridLayout {
        Layout.fillWidth: true
        visible: !InstallerBackend.loadingLists
        columns: root.twoColumns ? 2 : 1
        columnSpacing: Style.marginXL
        rowSpacing: Style.marginM
        uniformCellWidths: true

        NSearchableComboBox {
            Layout.fillWidth: true
            label: qsTr("Region")
            minimumWidth: root.fieldWidth
            model: InstallerBackend.timezoneRegions
            currentKey: root.region
            searchPlaceholder: qsTr("Search regions")
            onSelected: function (key: string) {
                root.selectRegion(key);
            }
        }

        NSearchableComboBox {
            Layout.fillWidth: true
            label: qsTr("Zone")
            minimumWidth: root.fieldWidth
            model: root.zones
            currentKey: root.zone
            searchPlaceholder: qsTr("Search zones")
            onSelected: function (key: string) {
                InstallerBackend.timezone = root.region + "/" + key;
            }
        }

        NSearchableComboBox {
            Layout.fillWidth: true
            label: qsTr("Language")
            minimumWidth: root.fieldWidth
            model: InstallerBackend.locales
            currentKey: InstallerBackend.locale
            searchPlaceholder: qsTr("Search languages")
            onSelected: function (key: string) {
                InstallerBackend.locale = key;
            }
        }

        NSearchableComboBox {
            Layout.fillWidth: true
            label: qsTr("Formats")
            minimumWidth: root.fieldWidth
            model: InstallerBackend.locales
            currentKey: InstallerBackend.formatsLocale !== "" ? InstallerBackend.formatsLocale : InstallerBackend.locale
            searchPlaceholder: qsTr("Search formats")
            // The same as the language is stored as "follow the language".
            onSelected: function (key: string) {
                InstallerBackend.formatsLocale = key === InstallerBackend.locale ? "" : key;
            }
        }
    }

    SectionHeader {
        visible: !InstallerBackend.loadingLists
        icon: "keyboard"
        text: qsTr("Keyboard")
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: 112
        visible: !InstallerBackend.loadingLists
        spacing: Style.marginL

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 3
            spacing: Style.marginXS

            NText {
                text: qsTr("Layout")
                color: Colors.mOnSurfaceVariant
            }

            PickList {
                id: layouts
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: InstallerBackend.keymaps
                currentKey: InstallerBackend.keymap
                accessibleName: qsTr("Keyboard layout")
                onPicked: function (key: string) {
                    InstallerBackend.keymap = key;
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 2
            spacing: Style.marginXS

            NText {
                text: qsTr("Variant")
                color: Colors.mOnSurfaceVariant
            }

            PickList {
                Layout.fillWidth: true
                Layout.fillHeight: true
                model: InstallerBackend.keyboardVariants
                currentKey: InstallerBackend.keyboardVariant
                accessibleName: qsTr("Keyboard variant")
                onPicked: function (key: string) {
                    InstallerBackend.keyboardVariant = key;
                }
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        visible: !InstallerBackend.loadingLists
        columns: root.twoColumns ? 2 : 1
        columnSpacing: Style.marginXL
        rowSpacing: Style.marginM
        uniformCellWidths: true

        NComboBox {
            Layout.fillWidth: true
            label: qsTr("Model")
            minimumWidth: 200
            labelRatio: 0.2
            model: InstallerBackend.keyboardModels
            currentKey: InstallerBackend.keyboardModel
            onSelected: function (key: string) {
                InstallerBackend.keyboardModel = key;
            }
        }

        NTextInput {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            inputIconName: "keyboard"
            placeholderText: qsTr("Type here to test your keyboard")
            Accessible.name: qsTr("Keyboard test")
        }
    }
}
