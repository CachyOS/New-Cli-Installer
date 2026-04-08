.pragma library

.import "Format.js" as Fmt

// PartitionEditor.Mode values, in declaration order.
const Erase = 0;
const Alongside = 1;
const Replace = 2;
const Manual = 3;

// Root filesystems a mode can lay out: only Erase sets up a zfs pool.
function rootFilesystems(filesystems, mode) {
    return mode === Erase ? filesystems : filesystems.filter(fs => fs !== "zfs");
}

// Filesystems the Manual dialogs can format; vfat is for the ESP.
function fsComboModel(filesystems) {
    return rootFilesystems(filesystems, Manual).concat(["vfat"]);
}

// GiB text field to bytes, 0 when blank or invalid.
function parseGiB(text) {
    const v = parseFloat(text);
    return isNaN(v) ? 0 : Math.round(v * 1024 * 1024 * 1024);
}

// Bytes to a one-decimal GiB string for prefilling a size field.
function bytesToGiB(bytes) {
    return (bytes / (1024 * 1024 * 1024)).toFixed(1);
}

// Stable colour per filesystem family; "" for unknown types so callers fall back to a theme colour.
function fsColor(fstype) {
    switch (fstype) {
    case "ext2": case "ext3": case "ext4":   return "#4F86C6";
    case "btrfs":                            return "#C6724F";
    case "xfs":                              return "#7E57C2";
    case "f2fs":                             return "#4FA3A8";
    case "zfs":                              return "#8D6E63";
    case "ntfs":                             return "#4FAF6A";
    case "vfat": case "fat16": case "fat32": return "#C6A24F";
    case "swap": case "linux-swap":          return "#9E9E9E";
    default:                                 return "";
    }
}

// What a bar segment or list row calls a partition: its label, else its filesystem.
function partitionName(label, fstype) {
    return label !== "" ? label : fstype !== "" ? fstype : qsTr("Unknown");
}

// PartitionEditor.disks row text ("/dev/sda — model (size)") for `device`.
function diskName(disks, device) {
    const row = disks.find(disk => disk.key === device);
    return row ? row.name : device;
}

// PartitionEditor.partitions row for `number`, or null.
function partitionByNumber(partitions, number) {
    return partitions.find(part => part.number === number) ?? null;
}

// The line saying what the plan destroys or changes; "" while nothing is picked.
function impactText(editor) {
    const disk = diskName(editor.disks, editor.device);
    const target = partitionByNumber(editor.partitions, editor.target);
    switch (editor.mode) {
    case Erase:
        return editor.device !== "" ? qsTr("All data on %1 will be erased.").arg(disk) : "";
    case Alongside:
        return target ? qsTr("%1 will be shrunk to %2. Its files are kept, but back up anything important first.")
            .arg(target.device).arg(Fmt.formatSize(editor.keepBytes)) : "";
    case Replace:
        return target ? qsTr("All data on %1 will be erased. Other partitions on %2 are left alone.").arg(target.device).arg(disk) : "";
    case Manual:
        if (editor.newTableType !== "")
            return qsTr("A new partition table replaces every partition on %1.").arg(disk);
        return editor.summary.length > 0 ? qsTr("Changes to %1:\n%2").arg(disk).arg(editor.summary.join("\n")) : "";
    }
    return "";
}

// Shrinking keeps the data, so it warns rather than alarms.
function impactKind(mode) {
    return mode === Alongside ? "warning" : "danger";
}
