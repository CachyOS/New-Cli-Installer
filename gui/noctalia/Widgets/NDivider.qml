import QtQuick
import noctalia.Commons

Rectangle {
  id: root

  property bool vertical: false

  width: root.vertical ? Style.borderS : parent.width
  height: root.vertical ? parent.height : Style.borderS
  gradient: Gradient {
    orientation: root.vertical ? Gradient.Vertical : Gradient.Horizontal
    GradientStop {
      position: 0.0
      color: "transparent"
    }
    GradientStop {
      position: 0.1
      color: Colors.mOutline
    }
    GradientStop {
      position: 0.9
      color: Colors.mOutline
    }
    GradientStop {
      position: 1.0
      color: "transparent"
    }
  }
}
