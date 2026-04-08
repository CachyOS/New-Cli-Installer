import QtQuick
import QtQuick.Shapes
import noctalia.Commons

// Static arc spun by a render-thread animator: no repaints, no FBO.
Item {
  id: root

  property bool running: true
  property color color: Colors.mPrimary
  property int size: Style.baseWidgetSize
  property int strokeWidth: Style.borderL
  property int duration: Style.animationSlow * 2

  implicitWidth: root.size
  implicitHeight: root.size

  Shape {
    id: arc

    readonly property real radius: Math.max(0, Math.min(arc.width, arc.height) / 2 - root.strokeWidth / 2)

    anchors.fill: parent
    preferredRendererType: Shape.CurveRenderer

    ShapePath {
      strokeColor: root.color
      strokeWidth: Math.max(1, root.strokeWidth)
      fillColor: "transparent"
      capStyle: ShapePath.RoundCap

      PathAngleArc {
        centerX: arc.width / 2
        centerY: arc.height / 2
        radiusX: arc.radius
        radiusY: arc.radius
        startAngle: -90
        sweepAngle: 270
      }
    }

    RotationAnimator on rotation {
      running: root.running && root.visible
      from: 0
      to: 360
      duration: root.duration
      loops: Animation.Infinite
    }
  }
}
