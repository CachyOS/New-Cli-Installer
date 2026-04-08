import QtQuick
import noctalia.Commons

Rectangle {
  id: root

  // Mandatory properties for gauges
  required property int orientation // Qt.Vertical || Qt.Horizontal
  required property real ratio // 0..1

  radius: orientation === Qt.Vertical ? width / 2 : height / 2
  color: Colors.mOutline
  property color fillColor: Colors.mPrimary

  // Fill that grows from bottom if vertical and left if horizontal.
  // Snap to zero if the computed pixel length is sub-pixel (< 1px).
  Rectangle {
    readonly property real clampedRatio: Math.min(1, Math.max(0, root.ratio))
    readonly property real rawFill: (root.orientation === Qt.Vertical ? root.height : root.width) * clampedRatio
    width: root.orientation === Qt.Vertical ? root.width : (rawFill < 1 ? 0 : rawFill)
    height: root.orientation === Qt.Vertical ? (rawFill < 1 ? 0 : rawFill) : root.height
    radius: root.radius
    color: root.fillColor
    anchors.bottom: root.orientation === Qt.Vertical ? parent.bottom : undefined
    anchors.left: parent.left
  }
}
