.pragma library

// Human-readable binary size: 16777216 -> "16.0 MiB", 5368709120 -> "5.0 GiB".
function formatSize(bytes) {
    const units = ["B", "KiB", "MiB", "GiB", "TiB"];
    let value = bytes;
    let unit = 0;
    while (value >= 1024 && unit < units.length - 1) {
        value /= 1024;
        ++unit;
    }
    return (unit === 0 ? value : value.toFixed(1)) + " " + units[unit];
}

// Refills a ListModel with { key, name } rows (NSearchableComboBox needs a
// ListModel, not an array).
function fillComboModel(listModel, list) {
    listModel.clear();
    for (let i = 0; i < list.length; ++i)
        listModel.append({ key: list[i], name: list[i] });
}
