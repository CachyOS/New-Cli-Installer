import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Inline message on a tinted surface; hidden while it has nothing to say.
Rectangle {
  id: root

  // "info", "warning" or "danger"
  property string kind: "info"
  property string title
  property string text
  property string actionText

  signal actionTriggered

  readonly property color tone: root.kind === "danger" ? Colors.mError : root.kind === "warning" ? Colors.mWarning : Colors.mPrimary

  visible: root.title !== "" || root.text !== ""
  implicitWidth: row.implicitWidth + 2 * Style.marginL
  implicitHeight: row.implicitHeight + 2 * Style.marginL
  radius: Style.radiusXS
  color: root.kind === "danger" ? Colors.mErrorContainer : root.kind === "warning" ? Colors.mWarningContainer : Colors.mPrimaryContainer
  border.width: Style.borderS
  border.color: Qt.alpha(root.tone, 0.35)

  Accessible.role: Accessible.AlertMessage
  Accessible.name: root.title !== "" ? root.title : root.text
  Accessible.description: root.text

  RowLayout {
    id: row
    anchors.fill: parent
    anchors.margins: Style.marginL
    spacing: Style.marginM

    NIcon {
      Layout.alignment: Qt.AlignTop
      icon: root.kind === "danger" ? "alert-octagon" : root.kind === "warning" ? "alert-triangle" : "info-circle"
      pointSize: Style.fontSizeXL
      color: root.tone
    }

    ColumnLayout {
      Layout.fillWidth: true
      Layout.alignment: Qt.AlignVCenter
      spacing: Style.marginXXS

      NText {
        Layout.fillWidth: true
        visible: root.title !== ""
        text: root.title
        font.weight: Style.fontWeightSemiBold
        color: root.kind === "info" ? Colors.mOnSurface : root.tone
      }

      NText {
        Layout.fillWidth: true
        visible: root.text !== ""
        text: root.text
        color: Colors.mOnSurface
      }
    }

    NButton {
      Layout.alignment: Qt.AlignVCenter
      visible: root.actionText !== ""
      text: root.actionText
      outlined: true
      backgroundColor: root.tone
      hoverColor: root.tone
      onClicked: root.actionTriggered()
    }
  }
}
