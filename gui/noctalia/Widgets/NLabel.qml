import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

ColumnLayout {
  id: root

  property string label: ""
  property string description: ""
  property string icon: ""
  property color labelColor: Colors.mOnSurface
  property color descriptionColor: Colors.mOnSurfaceVariant
  property color iconColor: Colors.mOnSurface
  property real labelSize: Style.fontSizeL

  opacity: enabled ? 1.0 : 0.6
  spacing: Style.marginXXS
  visible: root.label !== "" || root.description !== ""

  Layout.fillWidth: true

  RowLayout {
    spacing: Style.marginXS
    Layout.fillWidth: true
    visible: root.label !== ""

    NIcon {
      visible: root.icon !== ""
      icon: root.icon
      pointSize: Style.fontSizeXXL
      color: root.iconColor
      Layout.rightMargin: Style.marginS
    }

    NText {
      Layout.fillWidth: true
      text: root.label
      pointSize: root.labelSize
      font.weight: Style.fontWeightSemiBold
      color: root.labelColor
    }
  }

  NText {
    visible: root.description !== ""
    Layout.fillWidth: true
    text: root.description
    pointSize: Style.fontSizeS
    color: root.descriptionColor
  }
}
