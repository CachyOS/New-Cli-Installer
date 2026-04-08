import QtQuick
import QtQuick.Controls.Basic
import noctalia.Commons

// Vertical-only ScrollView: content is laid out at availableWidth so nothing can
// overflow sideways; only the height scrolls.
ScrollView {
  id: root

  property color handleColor: Qt.alpha(Colors.mHover, 0.8)
  property color handleHoverColor: handleColor
  property color handlePressedColor: handleColor
  property color trackColor: "transparent"
  property real handleWidth: Math.round(6 * Style.uiScaleRatio)
  property real handleRadius: Style.iRadiusM
  property int verticalPolicy: ScrollBar.AsNeeded
  property bool reserveScrollbarSpace: true
  // Mouse-wheel speed multiplier (1.0 = Qt default).
  property real wheelScrollMultiplier: 2.0

  readonly property Flickable flickable: root.contentItem as Flickable
  readonly property bool verticalScrollable: root.contentHeight > root.availableHeight || root.verticalPolicy === ScrollBar.AlwaysOn

  // Reserved whether or not the bar shows: a width that depends on the content
  // height is a binding loop with wrapping text.
  rightPadding: root.padding + (root.reserveScrollbarSpace ? root.handleWidth + Style.marginXS : 0)
  contentWidth: root.availableWidth
  clip: true

  Component.onCompleted: {
    if (root.flickable) {
      root.flickable.boundsBehavior = Flickable.StopAtBounds;
      root.flickable.flickableDirection = Flickable.VerticalFlick;
    }
  }

  WheelHandler {
    enabled: root.wheelScrollMultiplier !== 1.0 && root.flickable !== null && root.verticalScrollable
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    onWheel: function (event: WheelEvent) {
      const f = root.flickable;
      const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 2;
      f.contentY = Math.max(0, Math.min(f.contentY - delta * root.wheelScrollMultiplier, f.contentHeight - f.height));
      event.accepted = true;
    }
  }

  ScrollBar.horizontal: ScrollBar {
    policy: ScrollBar.AlwaysOff
  }

  ScrollBar.vertical: ScrollBar {
    id: vbar
    parent: root
    x: root.width - width
    y: root.topPadding
    height: root.availableHeight
    policy: root.verticalPolicy
    interactive: root.verticalScrollable
    visible: root.verticalScrollable

    contentItem: Rectangle {
      implicitWidth: root.handleWidth
      implicitHeight: 100
      radius: root.handleRadius
      color: vbar.pressed ? root.handlePressedColor : vbar.hovered ? root.handleHoverColor : root.handleColor
    }

    background: Rectangle {
      implicitWidth: root.handleWidth
      implicitHeight: 100
      color: root.trackColor
      opacity: 0.3
      radius: root.handleRadius / 2
    }
  }
}
