import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

RadioButton {
  id: root

  property real pointSize: Style.fontSizeM

  Layout.fillWidth: true
  spacing: Style.marginS
  padding: Style.marginXXS
  implicitWidth: root.implicitContentWidth + root.leftPadding + root.rightPadding
  implicitHeight: Math.max(root.implicitContentHeight, root.implicitIndicatorHeight) + root.topPadding + root.bottomPadding
  Accessible.name: root.text

  FontMetrics {
    id: metrics
    font: label.font
  }

  // Centred on the first line, so it stays beside the label when it wraps.
  indicator: Rectangle {
    id: outerCircle

    x: root.leftPadding
    y: root.topPadding + Math.max(0, (metrics.height - height) / 2)
    implicitWidth: Style.baseWidgetSize * 0.625 * root.pointSize / Style.fontSizeM
    implicitHeight: implicitWidth
    radius: width / 2
    color: "transparent"
    border.color: root.checked || root.visualFocus ? Colors.mPrimary : Colors.mOnSurface
    border.width: Style.borderM

    Rectangle {
      anchors.fill: parent
      anchors.margins: parent.width * 0.3
      radius: width / 2
      color: Qt.alpha(Colors.mPrimary, root.checked ? 1 : 0)

      Behavior on color {
        ColorAnimation {
          duration: Style.animationFast
        }
      }
    }

    Behavior on border.color {
      ColorAnimation {
        duration: Style.animationFast
      }
    }
  }

  contentItem: NText {
    id: label
    leftPadding: outerCircle.width + root.spacing
    text: root.text
    pointSize: root.pointSize
    verticalAlignment: Text.AlignTop
  }
}
