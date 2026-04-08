import QtQuick
import QtQuick.Controls.Basic
import noctalia.Commons

Item {
  id: root

  property color handleColor: Qt.alpha(Colors.mHover, 0.8)
  property color handleHoverColor: handleColor
  property color handlePressedColor: handleColor
  property color trackColor: "transparent"
  property real handleWidth: Math.round(6 * Style.uiScaleRatio)
  property real handleRadius: Style.iRadiusM
  property int verticalPolicy: ScrollBar.AsNeeded
  property int horizontalPolicy: ScrollBar.AlwaysOff
  readonly property bool verticalScrollBarActive: {
    if (listView.ScrollBar.vertical.policy === ScrollBar.AlwaysOff)
      return false;
    return listView.contentHeight > listView.height;
  }
  readonly property bool contentOverflows: listView.contentHeight > listView.height

  property bool showGradientMasks: true
  property color gradientColor: Colors.mSurfaceVariant
  property int gradientHeight: 16
  property bool reserveScrollbarSpace: true

  // Keep scrollbars visible whenever overflow exists (without forcing visibility when not scrollable)
  property bool showScrollbarWhenScrollable: true

  // Available width for content (excludes scrollbar space when reserveScrollbarSpace is true)
  readonly property real availableWidth: width - (reserveScrollbarSpace ? handleWidth + Style.marginXS : 0)

  // Forward ListView properties
  property alias model: listView.model
  property alias delegate: listView.delegate
  property alias spacing: listView.spacing
  property alias orientation: listView.orientation
  property alias currentIndex: listView.currentIndex
  property alias count: listView.count
  property alias contentHeight: listView.contentHeight
  property alias contentWidth: listView.contentWidth
  property alias contentY: listView.contentY
  property alias contentX: listView.contentX
  property alias currentItem: listView.currentItem
  property alias highlightItem: listView.highlightItem
  property alias headerItem: listView.headerItem
  property alias footerItem: listView.footerItem
  property alias section: listView.section
  property alias highlightFollowsCurrentItem: listView.highlightFollowsCurrentItem
  property alias highlightMoveDuration: listView.highlightMoveDuration
  property alias highlightMoveVelocity: listView.highlightMoveVelocity
  property alias preferredHighlightBegin: listView.preferredHighlightBegin
  property alias preferredHighlightEnd: listView.preferredHighlightEnd
  property alias highlightRangeMode: listView.highlightRangeMode
  property alias snapMode: listView.snapMode
  property alias keyNavigationWraps: listView.keyNavigationWraps
  property alias cacheBuffer: listView.cacheBuffer
  property alias displayMarginBeginning: listView.displayMarginBeginning
  property alias displayMarginEnd: listView.displayMarginEnd
  property alias layoutDirection: listView.layoutDirection
  property alias effectiveLayoutDirection: listView.effectiveLayoutDirection
  property alias verticalLayoutDirection: listView.verticalLayoutDirection
  property alias boundsBehavior: listView.boundsBehavior
  property alias flickableDirection: listView.flickableDirection
  property alias interactive: listView.interactive
  property alias moving: listView.moving
  property alias flicking: listView.flicking
  property alias dragging: listView.dragging
  property alias horizontalVelocity: listView.horizontalVelocity
  property alias verticalVelocity: listView.verticalVelocity

  // Scroll speed multiplier for mouse wheel (1.0 = default, higher = faster)
  property real wheelScrollMultiplier: 2.0
  property int smoothWheelAnimationDuration: Style.animationNormal
  property real _wheelTargetY: 0

  function clampScrollY(value: real): real {
    return Math.max(0, Math.min(value, listView.contentHeight - listView.height));
  }

  function applyWheelScroll(delta: real): void {
    if (!root.contentOverflows)
      return;
    listView.contentY = root.clampScrollY(listView.contentY - delta * root.wheelScrollMultiplier);
    root._wheelTargetY = listView.contentY;
  }

  function animateToContentY(targetY: real): void {
    listView.contentY = root.clampScrollY(targetY);
    root._wheelTargetY = listView.contentY;
  }

  // Forward ListView methods
  function positionViewAtIndex(index: int, mode: int): void {
    listView.positionViewAtIndex(index, mode);
    root._wheelTargetY = listView.contentY;
  }

  function positionViewAtBeginning(): void {
    listView.positionViewAtBeginning();
  }

  function positionViewAtEnd(): void {
    listView.positionViewAtEnd();
  }

  function forceLayout(): void {
    listView.forceLayout();
  }

  function cancelFlick(): void {
    listView.cancelFlick();
  }

  function flick(xVelocity: real, yVelocity: real): void {
    listView.flick(xVelocity, yVelocity);
  }

  function incrementCurrentIndex(): void {
    listView.incrementCurrentIndex();
  }

  function decrementCurrentIndex(): void {
    listView.decrementCurrentIndex();
  }

  function indexAt(x: real, y: real): int {
    return listView.indexAt(x, y);
  }

  function itemAt(x: real, y: real): Item {
    return listView.itemAt(x, y);
  }

  function itemAtIndex(index: int): Item {
    return listView.itemAtIndex(index);
  }

  // Set reasonable implicit sizes for Layout usage
  implicitWidth: 200
  implicitHeight: 200

  Component.onCompleted: root._wheelTargetY = listView.contentY

  Rectangle {
    width: root.availableWidth
    height: root.gradientHeight
    z: 1
    visible: root.showGradientMasks && root.contentOverflows
    opacity: listView.contentY <= 1 ? 0 : 1
    gradient: Gradient {
      GradientStop { position: 0.0; color: root.gradientColor }
      GradientStop { position: 1.0; color: "transparent" }
    }
  }

  Rectangle {
    anchors.bottom: parent.bottom
    width: root.availableWidth
    height: root.gradientHeight
    z: 1
    visible: root.showGradientMasks && root.contentOverflows
    opacity: listView.contentY + listView.height >= listView.contentHeight - 1 ? 0 : 1
    gradient: Gradient {
      GradientStop { position: 0.0; color: "transparent" }
      GradientStop { position: 1.0; color: root.gradientColor }
    }
  }

  ListView {
    id: listView
    anchors.fill: parent
    anchors.rightMargin: root.reserveScrollbarSpace ? root.handleWidth + Style.marginXS : 0

    clip: true
    boundsBehavior: Flickable.StopAtBounds

    NumberAnimation {
      id: wheelScrollAnimation
      target: listView
      property: "contentY"
      duration: root.smoothWheelAnimationDuration
      easing.type: Easing.OutCubic
    }

    onDraggingChanged: {
      if (dragging) {
        wheelScrollAnimation.stop();
        root._wheelTargetY = contentY;
      }
    }

    onFlickingChanged: {
      if (flicking) {
        wheelScrollAnimation.stop();
        root._wheelTargetY = contentY;
      }
    }

    onContentHeightChanged: root._wheelTargetY = root.clampScrollY(root._wheelTargetY)
    onHeightChanged: root._wheelTargetY = root.clampScrollY(root._wheelTargetY)

    WheelHandler {
      enabled: !root.contentOverflows
      acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
      onWheel: function (event: WheelEvent) {
                 event.accepted = true;
               }
    }

    WheelHandler {
      enabled: root.wheelScrollMultiplier !== 1.0 && root.contentOverflows
      acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
      onWheel: function (event: WheelEvent) {
                 const delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y : event.angleDelta.y / 2;
                 root.applyWheelScroll(delta);
                 event.accepted = true;
               }
    }

    ScrollBar.vertical: ScrollBar {
      id: vbar
      parent: root
      x: root.width - width
      y: 0
      height: root.height
      policy: root.verticalPolicy
      visible: policy === ScrollBar.AlwaysOn || root.verticalScrollBarActive

      contentItem: Rectangle {
        implicitWidth: root.handleWidth
        implicitHeight: 100
        radius: root.handleRadius
        color: vbar.pressed ? root.handlePressedColor : vbar.hovered ? root.handleHoverColor : root.handleColor
        opacity: vbar.policy === ScrollBar.AlwaysOn || (root.verticalScrollBarActive && (root.showScrollbarWhenScrollable || vbar.active)) ? 1.0 : 0.0

        Behavior on opacity {
          NumberAnimation {
            duration: Style.animationFast
          }
        }

        Behavior on color {
          ColorAnimation {
            duration: Style.animationFast
          }
        }
      }

      background: Rectangle {
        implicitWidth: root.handleWidth
        implicitHeight: 100
        color: root.trackColor
        opacity: vbar.policy === ScrollBar.AlwaysOn || (root.verticalScrollBarActive && (root.showScrollbarWhenScrollable || vbar.active)) ? 0.3 : 0.0
        radius: root.handleRadius / 2

        Behavior on opacity {
          NumberAnimation {
            duration: Style.animationFast
          }
        }
      }
    }
  }
}
