import QtQuick
import QtQuick.Controls.Basic
import noctalia.Commons

Item {
  id: root

  property real baseSize: Style.baseWidgetSize
  property bool applyUiScale: true

  property string icon
  property string tooltipText: ""
  property bool allowClickWhenDisabled: false
  property bool handleWheel: false
  property bool hovering: false

  property color colorBg: Colors.mSurfaceVariant
  property color colorFg: Colors.mPrimary
  property color colorBgHover: Colors.mHover
  property color colorFgHover: Colors.mOnHover
  property color colorBorder: Colors.mOutline
  property color colorBorderHover: Colors.mOutline
  property real customRadius: -1 // -1 means use default (iRadiusL), otherwise use this value

  // Expose border properties for backwards compatibility (aliases to visualButton)
  property alias border: visualButton.border
  property alias radius: visualButton.radius
  property alias color: visualButton.color

  signal entered
  signal exited
  signal clicked
  signal rightClicked
  signal middleClicked
  signal wheel(int angleDelta)

  // Calculate button size based on settings
  readonly property real buttonSize: applyUiScale ? Style.toOdd(baseSize * Style.uiScaleRatio) : Style.toOdd(baseSize)

  // Size: use implicit width/height which layout can override
  implicitWidth: buttonSize
  implicitHeight: buttonSize

  opacity: enabled ? 1.0 : 0.6
  activeFocusOnTab: true

  Accessible.role: Accessible.Button
  Accessible.name: root.tooltipText !== "" ? root.tooltipText : root.icon
  Accessible.onPressAction: root.clicked()
  Keys.onReturnPressed: root.clicked()
  Keys.onEnterPressed: root.clicked()
  Keys.onSpacePressed: root.clicked()

  ToolTip.visible: root.hovering && root.tooltipText !== ""
  ToolTip.text: root.tooltipText
  ToolTip.delay: Style.tooltipDelay

  // Visual button - stays at buttonSize, centered in parent
  Rectangle {
    id: visualButton
    width: root.buttonSize
    height: root.buttonSize
    anchors.centerIn: parent

    color: root.enabled && root.hovering ? root.colorBgHover : root.colorBg
    radius: Math.min((root.customRadius >= 0 ? root.customRadius : Style.iRadiusL), width / 2)
    border.color: root.enabled && root.hovering ? root.colorBorderHover : root.colorBorder
    border.width: Style.borderS

    Behavior on color {
      enabled: !Colors.isTransitioning
      ColorAnimation {
        duration: Style.animationFast
        easing.type: Easing.InOutQuad
      }
    }

    NIcon {
      icon: root.icon
      pointSize: Style.toOdd(visualButton.width * 0.48)
      applyUiScale: root.applyUiScale
      color: root.enabled && root.hovering ? root.colorFgHover : root.colorFg
      // Pixel-perfect centering
      x: Style.pixelAlignCenter(visualButton.width, width)
      y: Style.pixelAlignCenter(visualButton.height, contentHeight)

      Behavior on color {
        enabled: !Colors.isTransitioning
        ColorAnimation {
          duration: Style.animationFast
          easing.type: Easing.InOutQuad
        }
      }
    }
  }

  // MouseArea fills root (extends beyond visual button for bar click area)
  MouseArea {
    // Always enabled to allow hover/tooltip even when the button is disabled
    enabled: true
    anchors.fill: parent
    cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
    acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
    hoverEnabled: true
    onEntered: {
      root.hovering = root.enabled ? true : false;
      root.entered();
    }
    onExited: {
      root.hovering = false;
      root.exited();
    }
    onClicked: function (mouse: MouseEvent) {
                 if (!root.enabled && !root.allowClickWhenDisabled) {
                   return;
                 }
                 if (mouse.button === Qt.LeftButton) {
                   root.clicked();
                 } else if (mouse.button === Qt.RightButton) {
                   root.rightClicked();
                 } else if (mouse.button === Qt.MiddleButton) {
                   root.middleClicked();
                 }
               }
    onWheel: function (wheel: WheelEvent) {
               if (root.handleWheel) {
                 root.wheel(wheel.angleDelta.y);
               }
               wheel.accepted = false;
             }
  }
}
