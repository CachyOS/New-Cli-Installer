pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Calamares netinstall: bundle cards for the common picks, then every group as a
// tri-state tree. Checks are written to netinstall_groups and excluded_packages.
WizardPage {
    id: root

    readonly property PackageModel packages: InstallerBackend.packages
    readonly property BundleModel bundles: root.packages.bundles
    readonly property bool ready: !root.packages.loading && root.packages.error === ""
    readonly property int rowHeight: Math.round(Style.baseWidgetSize)

    // Forward, so the rows an expansion inserts are visited too.
    function expandDefaults(): void {
        for (let row = 0; row < tree.rows; ++row) {
            if (!tree.isExpanded(row) && root.packages.startsExpanded(tree.index(row, 0)))
                tree.expand(row);
        }
    }

    function followSearch(): void {
        if (root.packages.search !== "") {
            tree.expandRecursively();
        } else {
            tree.collapseRecursively();
            root.expandDefaults();
        }
    }

    // the tree's descriptions use the room
    maximumContentWidth: 1120
    title: qsTr("Software")
    subtitle: qsTr("Add optional software now, or just continue: the checked defaults suit most systems.")

    Component.onCompleted: Qt.callLater(root.followSearch)

    Connections {
        target: root.packages
        function onSearchChanged(): void {
            Qt.callLater(root.followSearch);
        }
    }

    Connections {
        target: root.packages.filtered
        function onModelReset(): void {
            Qt.callLater(root.expandDefaults);
        }
    }

    Item {
        Layout.fillWidth: true
        Layout.fillHeight: true
        visible: root.packages.loading

        EmptyState {
            anchors.centerIn: parent
            width: Math.min(parent.width, 520)
            busy: true
            title: qsTr("Loading the software list")
        }
    }

    Notice {
        Layout.fillWidth: true
        visible: root.packages.error !== ""
        kind: "danger"
        title: qsTr("The software list is unavailable")
        text: root.packages.error
        actionText: qsTr("Retry")
        onActionTriggered: root.packages.retry()
    }

    // As many ~240px columns as fit, balanced over the rows they need: 4 cards in
    // three columns would leave one alone.
    GridLayout {
        id: cards

        readonly property int cardWidth: 240
        readonly property int fitting: Math.max(1, Math.floor((cards.width + cards.columnSpacing) / (cards.cardWidth + cards.columnSpacing)))

        Layout.fillWidth: true
        visible: root.ready && root.bundles.count > 0
        columns: Math.max(1, Math.ceil(root.bundles.count / Math.ceil(root.bundles.count / cards.fitting)))
        columnSpacing: Style.marginM
        rowSpacing: Style.marginM

        Repeater {
            model: root.bundles

            delegate: Card {
                id: card

                required property string name
                required property string description
                required property string icon
                required property int checkState

                Layout.fillWidth: true
                Layout.preferredWidth: cards.cardWidth
                implicitHeight: cardRow.implicitHeight + 2 * Style.marginM
                selectable: true
                selected: card.checkState !== Qt.Unchecked
                Accessible.role: Accessible.CheckBox
                Accessible.name: card.name
                Accessible.description: card.description
                onClicked: root.packages.toggleBundle(card.name)

                RowLayout {
                    id: cardRow
                    anchors.fill: parent
                    anchors.margins: Style.marginM
                    spacing: Style.marginM

                    NIcon {
                        icon: card.icon !== "" ? card.icon : "package"
                        pointSize: Style.fontSizeXXL
                        color: card.selected ? Colors.mPrimary : Colors.mOnSurfaceVariant
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: Style.marginXXS

                        NText {
                            Layout.fillWidth: true
                            text: card.name
                            font.weight: Style.fontWeightSemiBold
                            elide: Text.ElideRight
                        }

                        NText {
                            Layout.fillWidth: true
                            visible: card.description !== ""
                            text: card.description
                            pointSize: Style.fontSizeS
                            color: Colors.mOnSurfaceVariant
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                    }

                    NIcon {
                        visible: card.selected
                        icon: card.checkState === Qt.PartiallyChecked ? "minus" : "check"
                        pointSize: Style.fontSizeL
                        color: Colors.mPrimary
                    }
                }
            }
        }
    }

    NTextInput {
        id: searchField
        Layout.fillWidth: true
        visible: root.ready
        inputIconName: "search"
        placeholderText: qsTr("Search groups, packages and descriptions")
        text: root.packages.search
        Accessible.name: qsTr("Search software")
        onTextChanged: root.packages.search = searchField.text
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumHeight: root.rowHeight * 5
        visible: root.ready
        radius: Style.radiusXS
        color: Colors.mSurfaceVariant
        border.width: Style.borderS
        border.color: Colors.mOutline

        TreeView {
            id: tree
            anchors.fill: parent
            anchors.margins: Style.borderS
            clip: true
            reuseItems: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.packages.filtered
            columnWidthProvider: function (column: int): real {
                return tree.width;
            }
            onWidthChanged: tree.forceLayout()

            ScrollBar.vertical: ScrollBar {}

            delegate: Item {
                id: node

                required property TreeView treeView
                required property bool expanded
                required property bool hasChildren
                required property int depth
                required property int row
                required property int column
                required property string name
                required property string description
                required property int checkState
                required property bool immutable
                required property bool noncheckable
                required property bool isGroup

                function toggleCheck(): void {
                    if (!node.immutable && !node.noncheckable)
                        root.packages.toggle(node.treeView.index(node.row, node.column));
                }

                implicitWidth: tree.width
                implicitHeight: root.rowHeight
                ToolTip.visible: rowHover.hovered && detail.truncated
                ToolTip.text: node.description
                ToolTip.delay: 600

                Rectangle {
                    anchors.fill: parent
                    color: rowHover.hovered ? Colors.mSurfaceHover : "transparent"
                }

                HoverHandler {
                    id: rowHover
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Style.marginS + node.depth * Style.marginXL
                    anchors.rightMargin: Style.marginL
                    spacing: Style.marginS

                    // Kept on leaves too, so checkboxes line up per depth.
                    Item {
                        Layout.preferredWidth: Style.fontSizeL * 1.6
                        Layout.fillHeight: true
                        Accessible.role: Accessible.Button
                        Accessible.name: (node.expanded ? qsTr("Collapse %1") : qsTr("Expand %1")).arg(node.name)
                        Accessible.ignored: !node.hasChildren

                        NIcon {
                            anchors.centerIn: parent
                            visible: node.hasChildren
                            icon: node.expanded ? "chevron-down" : "chevron-right"
                            pointSize: Style.fontSizeM
                            color: Colors.mOnSurfaceVariant
                        }

                        TapHandler {
                            enabled: node.hasChildren
                            onTapped: node.treeView.toggleExpanded(node.row)
                        }
                    }

                    // Holds the box's place on label-only groups.
                    Item {
                        implicitWidth: box.implicitWidth
                        implicitHeight: box.implicitHeight

                        NCheckbox {
                            id: box
                            anchors.fill: parent
                            visible: !node.noncheckable
                            enabled: !node.immutable
                            checked: node.checkState === Qt.Checked
                            partial: node.checkState === Qt.PartiallyChecked
                            Accessible.name: node.name
                            Accessible.description: node.checkState === Qt.PartiallyChecked ? qsTr("Partly selected") : ""
                            onToggled: node.toggleCheck()
                        }
                    }

                    // Groups expand, packages check.
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        RowLayout {
                            id: label
                            anchors.fill: parent
                            spacing: Style.marginM

                            NText {
                                Layout.maximumWidth: label.width * 0.5
                                text: node.name
                                pointSize: node.isGroup ? Style.fontSizeM : Style.fontSizeS
                                font.weight: node.isGroup ? Style.fontWeightSemiBold : Style.fontWeightRegular
                                color: node.immutable ? Colors.mOnSurfaceVariant : Colors.mOnSurface
                                elide: Text.ElideRight
                            }

                            NText {
                                id: detail
                                Layout.fillWidth: true
                                text: node.description
                                pointSize: Style.fontSizeS
                                color: Colors.mOnSurfaceVariant
                                elide: Text.ElideRight
                                maximumLineCount: 1
                                wrapMode: Text.NoWrap
                            }
                        }

                        TapHandler {
                            onTapped: {
                                if (node.hasChildren)
                                    node.treeView.toggleExpanded(node.row);
                                else
                                    node.toggleCheck();
                            }
                        }
                    }
                }
            }
        }

        NText {
            anchors.centerIn: parent
            width: parent.width - 2 * Style.marginXL
            visible: tree.rows === 0
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: root.packages.search !== "" ? qsTr("Nothing matches “%1”.").arg(root.packages.search) : qsTr("No optional software is offered.")
            color: Colors.mOnSurfaceVariant
        }
    }
}
