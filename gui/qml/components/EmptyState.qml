import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Centred placeholder for a list or page with nothing to show yet: a spinner
// while busy, otherwise an icon; then title, text and an optional action.
ColumnLayout {
  id: root

  property bool busy
  property string icon
  property string title
  property string text
  property string actionText

  signal actionTriggered

  spacing: Style.marginM
  Layout.fillWidth: true
  Layout.maximumWidth: 520
  Layout.alignment: Qt.AlignHCenter

  NBusyIndicator {
    Layout.alignment: Qt.AlignHCenter
    visible: root.busy
    running: root.busy
  }

  NIcon {
    Layout.alignment: Qt.AlignHCenter
    visible: !root.busy && root.icon !== ""
    icon: root.icon
    pointSize: Style.fontSizeXXXL * 1.5
    color: Colors.mOnSurfaceVariant
  }

  NText {
    Layout.fillWidth: true
    visible: root.title !== ""
    text: root.title
    pointSize: Style.fontSizeXL
    font.weight: Style.fontWeightBold
    horizontalAlignment: Text.AlignHCenter
  }

  NText {
    Layout.fillWidth: true
    visible: root.text !== ""
    text: root.text
    color: Colors.mOnSurfaceVariant
    horizontalAlignment: Text.AlignHCenter
  }

  NButton {
    Layout.alignment: Qt.AlignHCenter
    Layout.topMargin: Style.marginS
    visible: root.actionText !== ""
    text: root.actionText
    onClicked: root.actionTriggered()
  }
}
