pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller
import "../../components/Format.js" as Fmt
import "../../components/Partitions.js" as Pt

// Calamares-style manual editor. The bar shows the disk as the plan leaves it;
// every action goes to PartitionEditor, which turns it into partition_edits.
ColumnLayout {
    id: root

    required property PartitionEditor editor

    property int selectedNumber: -1
    property int selectedFree: 0
    readonly property bool hasSelection: Pt.partitionByNumber(root.editor.partitions, root.selectedNumber) !== null
    readonly property bool hasRegion: root.selectedFree >= 0 && root.selectedFree < root.editor.freeRegions.length
    readonly property bool wiped: root.editor.newTableType !== ""
    readonly property string device: root.editor.device

    function clearSelection(): void {
        root.selectedNumber = -1;
        root.selectedFree = 0;
    }

    function boundsText(number: int): string {
        const entry = root.editor.shrinkBounds[String(number)];
        if (entry === undefined || entry.busy === true)
            return qsTr("Measuring the smallest possible size…");
        if (entry.error !== undefined)
            return entry.error;
        return qsTr("Between %1 and %2.").arg(Fmt.formatSize(entry.min)).arg(Fmt.formatSize(entry.max));
    }

    onDeviceChanged: root.clearSelection()

    spacing: Style.marginM

    NText {
        Layout.fillWidth: true
        text: InstallerBackend.isUefi
            ? qsTr("Select a partition or free space, then pick an action. One partition must be mounted at / and one must be the EFI system partition.")
            : qsTr("Select a partition or free space, then pick an action. One partition must be mounted at /.")
        color: Colors.mOnSurfaceVariant
        wrapMode: Text.Wrap
    }

    PartitionBar {
        Layout.fillWidth: true
        caption: qsTr("After installation")
        partitions: root.editor.layout
        freeRegions: root.editor.freeRegions
        totalBytes: root.editor.diskSize
        selectedNumber: root.selectedNumber
        selectedFree: root.selectedFree
        clickable: true
        onPartitionClicked: function (number: int) {
            root.selectedNumber = number;
        }
        onFreeClicked: function (index: int) {
            root.selectedFree = index;
        }
    }

    Flow {
        Layout.fillWidth: true
        spacing: Style.marginS

        NButton {
            text: qsTr("Create")
            icon: "plus"
            enabled: root.hasRegion
            Accessible.name: qsTr("Create partition")
            onClicked: {
                const region = root.editor.freeRegions[root.selectedFree];
                createDialog.openFor(region.startBytes, region.sizeBytes);
            }
        }

        NButton {
            text: qsTr("Edit")
            icon: "pencil"
            outlined: true
            enabled: root.hasSelection && !root.wiped
            Accessible.name: qsTr("Edit partition")
            onClicked: editDialog.openFor(root.selectedNumber)
        }

        NButton {
            text: qsTr("Delete")
            icon: "trash"
            outlined: true
            enabled: root.hasSelection && !root.wiped
            Accessible.name: qsTr("Delete partition")
            onClicked: root.editor.deletePartition(root.selectedNumber)
        }

        NButton {
            text: qsTr("New partition table")
            icon: "table"
            outlined: true
            onClicked: tableDialog.open()
        }

        NButton {
            text: qsTr("Revert")
            icon: "arrow-back-up"
            flat: true
            Accessible.name: qsTr("Revert all changes")
            onClicked: {
                root.clearSelection();
                root.editor.revert();
            }
        }
    }

    NText {
        Layout.fillWidth: true
        visible: root.wiped
        text: qsTr("A new %1 partition table will be written to %2, erasing every partition on it. Use Create to add partitions, or Revert to cancel.")
            .arg(root.editor.newTableType.toUpperCase()).arg(root.device)
        font.weight: Style.fontWeightSemiBold
        color: Colors.mError
        wrapMode: Text.Wrap
    }

    // Shares of the row width per column, shared by header and rows so the cells line up.
    component Cell: NText {
        required property real share

        Layout.preferredWidth: share
        Layout.fillWidth: true
        Layout.horizontalStretchFactor: Math.round(share * 100)
        pointSize: Style.fontSizeS
        elide: Text.ElideRight
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: Style.marginM
        Layout.rightMargin: Style.marginM
        visible: partList.count > 0 && !root.wiped
        spacing: Style.marginS

        Cell {
            share: 0.3
            text: qsTr("Partition")
            font.weight: Style.fontWeightSemiBold
            color: Colors.mOnSurfaceVariant
        }
        Cell {
            share: 0.18
            text: qsTr("Filesystem")
            font.weight: Style.fontWeightSemiBold
            color: Colors.mOnSurfaceVariant
        }
        Cell {
            share: 0.17
            text: qsTr("Label")
            font.weight: Style.fontWeightSemiBold
            color: Colors.mOnSurfaceVariant
        }
        Cell {
            share: 0.35
            text: qsTr("Pending")
            font.weight: Style.fontWeightSemiBold
            color: Colors.mOnSurfaceVariant
        }
    }

    ListView {
        id: partList

        Layout.fillWidth: true
        implicitHeight: partList.contentHeight
        visible: !root.wiped
        interactive: false
        spacing: Style.marginXXS
        model: root.editor.partitions
        Accessible.role: Accessible.List
        Accessible.name: qsTr("Partitions")

        delegate: Rectangle {
            id: row

            required property int number
            required property string device
            required property real sizeBytes
            required property string fstype
            required property string label
            required property bool mounted
            required property string pending
            readonly property bool picked: row.number === root.selectedNumber

            width: partList.width
            implicitHeight: cells.implicitHeight + Style.margin2S
            radius: Style.radiusXS
            color: row.picked ? Colors.mPrimaryContainer : rowHover.hovered ? Colors.mSurfaceHover : "transparent"
            border.width: row.picked ? Style.borderS : 0
            border.color: Colors.mPrimary
            activeFocusOnTab: true
            Accessible.role: Accessible.ListItem
            Accessible.name: qsTr("%1, %2").arg(row.device).arg(Pt.partitionName(row.label, row.fstype))
            Accessible.selected: row.picked
            Accessible.onPressAction: root.selectedNumber = row.number
            Keys.onSpacePressed: root.selectedNumber = row.number
            Keys.onReturnPressed: root.selectedNumber = row.number

            HoverHandler {
                id: rowHover
                cursorShape: Qt.PointingHandCursor
            }

            TapHandler {
                onTapped: root.selectedNumber = row.number
                onDoubleTapped: editDialog.openFor(row.number)
            }

            RowLayout {
                id: cells

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Style.marginM
                anchors.rightMargin: Style.marginM
                spacing: Style.marginS

                ColumnLayout {
                    Layout.preferredWidth: 0.3
                    Layout.fillWidth: true
                    Layout.horizontalStretchFactor: 30
                    spacing: 0

                    NText {
                        Layout.fillWidth: true
                        text: row.device
                        pointSize: Style.fontSizeS
                        font.weight: Style.fontWeightSemiBold
                        elide: Text.ElideMiddle
                    }
                    NText {
                        Layout.fillWidth: true
                        text: row.mounted ? qsTr("%1 · in use").arg(Fmt.formatSize(row.sizeBytes)) : Fmt.formatSize(row.sizeBytes)
                        pointSize: Style.fontSizeXS
                        color: Colors.mOnSurfaceVariant
                        elide: Text.ElideRight
                    }
                }
                Cell {
                    share: 0.18
                    text: row.fstype !== "" ? row.fstype : "—"
                }
                Cell {
                    share: 0.17
                    text: row.label !== "" ? row.label : "—"
                    color: Colors.mOnSurfaceVariant
                }
                Cell {
                    share: 0.35
                    text: row.pending !== "" ? row.pending : qsTr("keep")
                    color: row.pending === "delete" ? Colors.mError : row.pending !== "" ? Colors.mPrimary : Colors.mOnSurfaceVariant
                }
            }
        }
    }

    NText {
        Layout.fillWidth: true
        visible: createdList.count > 0
        text: qsTr("New partitions")
        font.weight: Style.fontWeightSemiBold
    }

    ListView {
        id: createdList

        Layout.fillWidth: true
        implicitHeight: createdList.contentHeight
        visible: createdList.count > 0
        interactive: false
        spacing: Style.marginXS
        model: root.editor.created
        Accessible.role: Accessible.List
        Accessible.name: qsTr("New partitions")

        delegate: Card {
            id: created

            required property int index
            required property string device
            required property real sizeBytes
            required property string fstype
            required property string mountpoint
            required property string flags
            required property bool luks

            width: createdList.width
            implicitHeight: createdRow.implicitHeight + Style.margin2S

            RowLayout {
                id: createdRow

                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: Style.marginM
                anchors.rightMargin: Style.marginS
                spacing: Style.marginS

                NText {
                    Layout.fillWidth: true
                    text: qsTr("%1 · %2 · %3").arg(created.device !== "" ? created.device : qsTr("new")).arg(Fmt.formatSize(created.sizeBytes)).arg(created.fstype)
                    pointSize: Style.fontSizeS
                    font.weight: Style.fontWeightSemiBold
                    elide: Text.ElideRight
                }

                NText {
                    text: [created.mountpoint, created.flags, created.luks ? qsTr("LUKS") : ""].filter(Boolean).join(" · ")
                    pointSize: Style.fontSizeS
                    color: Colors.mPrimary
                }

                NIconButton {
                    icon: "trash"
                    tooltipText: qsTr("Remove")
                    baseSize: Style.baseWidgetSize * 0.8
                    Accessible.name: qsTr("Remove new partition %1").arg(created.index + 1)
                    onClicked: root.editor.removeCreated(created.index)
                }
            }
        }
    }

    PartitionDialog {
        id: createDialog

        property real targetStart: 0
        property real targetSize: 0

        function openFor(start: real, size: real): void {
            createDialog.targetStart = start;
            createDialog.targetSize = size;
            cSize.text = Pt.bytesToGiB(size);
            cFs.currentKey = "btrfs";
            cMount.text = "/";
            cLabel.text = "";
            cBoot.checked = false;
            cEsp.checked = false;
            cLuks.checked = false;
            cLuksPass.text = "";
            createDialog.open();
        }

        title: qsTr("Create partition")
        confirmText: qsTr("Add")

        onConfirmed: {
            const bytes = Math.min(Pt.parseGiB(cSize.text), createDialog.targetSize);
            if (bytes <= 0) {
                createDialog.errorText = qsTr("Enter a size larger than zero.");
                return;
            }
            if (cLuks.checked && cLuksPass.text === "") {
                createDialog.errorText = qsTr("Enter a passphrase for the encrypted partition.");
                return;
            }
            root.editor.createPartition(createDialog.targetStart, bytes, cFs.currentKey, cMount.text, cLuks.checked ? "" : cLabel.text,
                cBoot.checked, cEsp.checked, cLuks.checked ? cLuksPass.text : "");
            createDialog.close();
        }

        NTextInput {
            id: cSize
            Layout.fillWidth: true
            label: qsTr("Size (GiB)")
            description: qsTr("Up to %1 available.").arg(Fmt.formatSize(createDialog.targetSize))
        }
        NComboBox {
            id: cFs
            Layout.fillWidth: true
            label: qsTr("Filesystem")
            model: Pt.fsComboModel(InstallerBackend.filesystemList)
            onSelected: function (key: string) {
                cFs.currentKey = key;
            }
        }
        NTextInput {
            id: cMount
            Layout.fillWidth: true
            label: qsTr("Mount point")
            placeholderText: qsTr("/, /home, /boot… (blank for none)")
        }
        NTextInput {
            id: cLabel
            Layout.fillWidth: true
            visible: !cLuks.checked
            label: qsTr("Label (optional)")
        }
        NCheckbox {
            id: cBoot
            label: qsTr("Boot flag")
            onToggled: function (checked: bool) {
                cBoot.checked = checked;
            }
        }
        NCheckbox {
            id: cEsp
            label: qsTr("EFI system partition")
            onToggled: function (checked: bool) {
                cEsp.checked = checked;
            }
        }
        NCheckbox {
            id: cLuks
            label: qsTr("Encrypt (LUKS)")
            onToggled: function (checked: bool) {
                cLuks.checked = checked;
            }
        }
        PasswordField {
            id: cLuksPass
            Layout.fillWidth: true
            visible: cLuks.checked
            label: qsTr("LUKS passphrase")
        }
    }

    PartitionDialog {
        id: editDialog

        property int partNumber: -1
        property string partDevice
        property real partSize: 0
        property bool partShrinkable: false

        function openFor(number: int): void {
            const part = Pt.partitionByNumber(root.editor.partitions, number);
            if (part === null)
                return;
            editDialog.partNumber = part.number;
            editDialog.partDevice = part.device;
            editDialog.partSize = part.sizeBytes;
            editDialog.partShrinkable = part.shrinkable;
            eFormat.checked = part.format;
            eFs.currentKey = part.newFstype !== "" ? part.newFstype : "btrfs";
            eMount.text = part.mountpoint;
            eOpts.text = part.mountOpts;
            eLabel.text = part.newLabel;
            eBoot.checked = part.boot;
            eEsp.checked = part.esp;
            eResize.text = Pt.bytesToGiB(part.resizeBytes > 0 ? part.resizeBytes : part.sizeBytes);
            if (part.shrinkable)
                root.editor.requestShrinkBounds(part.number);
            editDialog.open();
        }

        title: qsTr("Edit %1").arg(editDialog.partDevice)
        confirmText: qsTr("Apply")

        onConfirmed: {
            const resize = editDialog.partShrinkable ? Pt.parseGiB(eResize.text) : 0;
            root.editor.editPartition(editDialog.partNumber, eFormat.checked, eFs.currentKey, eMount.text, eOpts.text, eLabel.text,
                eBoot.checked, eEsp.checked, resize < editDialog.partSize ? resize : 0);
            editDialog.close();
        }

        NCheckbox {
            id: eFormat
            label: qsTr("Format")
            description: qsTr("Erases everything on this partition.")
            onToggled: function (checked: bool) {
                eFormat.checked = checked;
            }
        }
        NComboBox {
            id: eFs
            Layout.fillWidth: true
            label: qsTr("Filesystem")
            enabled: eFormat.checked
            model: Pt.fsComboModel(InstallerBackend.filesystemList)
            onSelected: function (key: string) {
                eFs.currentKey = key;
            }
        }
        NTextInput {
            id: eMount
            Layout.fillWidth: true
            label: qsTr("Mount point")
            placeholderText: qsTr("/, /home, /boot… (blank for none)")
        }
        NTextInput {
            id: eOpts
            Layout.fillWidth: true
            label: qsTr("Mount options")
            placeholderText: qsTr("defaults")
        }
        NTextInput {
            id: eLabel
            Layout.fillWidth: true
            label: qsTr("Label")
            placeholderText: qsTr("unchanged")
        }
        NTextInput {
            id: eResize
            Layout.fillWidth: true
            visible: editDialog.partShrinkable
            label: qsTr("Shrink to (GiB)")
            description: root.boundsText(editDialog.partNumber)
        }
        NCheckbox {
            id: eBoot
            label: qsTr("Boot flag")
            onToggled: function (checked: bool) {
                eBoot.checked = checked;
            }
        }
        NCheckbox {
            id: eEsp
            label: qsTr("EFI system partition")
            onToggled: function (checked: bool) {
                eEsp.checked = checked;
            }
        }
    }

    PartitionDialog {
        id: tableDialog

        title: qsTr("New partition table")
        confirmText: qsTr("Erase and create")
        destructive: true

        onConfirmed: {
            root.clearSelection();
            root.editor.newTable(tType.currentKey);
            tableDialog.close();
        }

        NText {
            Layout.fillWidth: true
            text: qsTr("This erases every partition on %1. GPT is right for UEFI; MBR only for old BIOS systems.").arg(root.device)
            color: Colors.mError
            wrapMode: Text.Wrap
        }
        NComboBox {
            id: tType
            Layout.fillWidth: true
            label: qsTr("Table type")
            model: [{ key: "gpt", name: qsTr("GPT") }, { key: "msdos", name: qsTr("MBR (msdos)") }]
            currentKey: InstallerBackend.isUefi ? "gpt" : "msdos"
            onSelected: function (key: string) {
                tType.currentKey = key;
            }
        }
    }
}
