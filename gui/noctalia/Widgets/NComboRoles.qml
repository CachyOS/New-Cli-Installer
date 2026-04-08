import QtQuick

// Role names for the combo models we accept: a C++ keyed model (roles
// key/label, indexOfKey()), a ListModel or array of { key, name } or
// { key, label }, or a plain string list whose strings are key and label.
QtObject {
  id: root

  property var model

  readonly property bool keyed: typeof root.model?.indexOfKey === "function"
  // Sampled from the first row; `count` is read so a ListModel filled later re-samples.
  readonly property string shape: {
    const m = root.model;
    if (root.keyed || !m || m.count === 0)
      return "keyed";
    const first = typeof m.get === "function" ? m.get(0) : m[0];
    if (typeof first === "string")
      return "strings";
    return first?.label !== undefined ? "keyed" : "named";
  }
  readonly property bool strings: root.shape === "strings"
  readonly property string textRole: root.strings ? "modelData" : root.shape === "keyed" ? "label" : "name"
  readonly property string valueRole: root.strings ? "modelData" : "key"
}
