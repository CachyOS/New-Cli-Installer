import QtQuick
import noctalia.Commons

// Rounded group container on the variant surface.
Item {
  id: root

  property color color: Colors.mSurfaceVariant
  property alias radius: bg.radius
  property alias border: bg.border

  Rectangle {
    id: bg
    anchors.fill: parent
    radius: Style.radiusM
    border.color: Colors.mOutline
    border.width: Style.borderS
    color: root.color
  }
}
