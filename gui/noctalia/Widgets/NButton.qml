import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons

Item {
  id: root

  property string text: ""
  property string icon: ""
  property string tooltipText: ""
  property color backgroundColor: Colors.mPrimary
  property color textColor: Colors.mOnPrimary
  property color hoverColor: Colors.mHover
  property color textHoverColor: Colors.mOnHover
  property real fontSize: Style.fontSizeM
  property int fontWeight: Style.fontWeightSemiBold
  property real iconSize: Style.fontSizeL
  property bool outlined: false
  // Text-only: no fill or border until hovered; for secondary actions such as Back.
  property bool flat: false
  // Icon after the text, for forward actions.
  property bool iconTrailing: false
  property int horizontalAlignment: Qt.AlignHCenter
  property real buttonRadius: Style.iRadiusS

  signal clicked
  signal rightClicked
  signal middleClicked
  signal entered
  signal exited

  readonly property bool hovered: mouseArea.containsMouse && root.enabled
  readonly property bool pressed: mouseArea.pressed
  readonly property bool transparent: root.outlined || root.flat
  readonly property color contentColor: {
    if (!root.enabled)
      return Colors.mOnSurfaceVariant;
    if (root.flat)
      return root.hovered ? Colors.mOnSurface : Colors.mOnSurfaceVariant;
    if (root.hovered)
      return root.textHoverColor;
    if (root.outlined)
      return root.backgroundColor;
    return root.textColor;
  }

  // Include the margin so the border renders cleanly at fractional scales.
  implicitWidth: bg.implicitWidth + 2 * Style.borderS
  implicitHeight: bg.implicitHeight + 2 * Style.borderS

  opacity: enabled ? 1.0 : 0.6
  activeFocusOnTab: true

  Accessible.role: Accessible.Button
  Accessible.name: root.text !== "" ? root.text : root.tooltipText
  Accessible.onPressAction: root.clicked()
  Keys.onReturnPressed: root.clicked()
  Keys.onEnterPressed: root.clicked()
  Keys.onSpacePressed: root.clicked()

  ToolTip.visible: root.hovered && root.tooltipText !== ""
  ToolTip.text: root.tooltipText
  ToolTip.delay: Style.tooltipDelay

  Rectangle {
    id: bg
    anchors.fill: parent
    anchors.margins: Style.borderS

    implicitWidth: contentRow.implicitWidth + (root.fontSize * 2)
    implicitHeight: contentRow.implicitHeight + (root.fontSize)

    radius: root.buttonRadius
    color: {
      if (!root.enabled)
        return root.transparent ? "transparent" : Qt.lighter(Colors.mSurfaceVariant, 1.2);
      if (root.flat)
        return root.pressed ? Qt.alpha(Colors.mOnSurface, 0.14) : root.hovered ? Qt.alpha(Colors.mOnSurface, 0.08) : "transparent";
      if (root.pressed)
        return Qt.darker(root.hoverColor, 1.15);
      if (root.hovered)
        return root.hoverColor;
      return root.outlined ? "transparent" : root.backgroundColor;
    }

    border.width: root.activeFocus ? Style.borderM : root.outlined ? Style.borderS : 0
    border.color: {
      if (root.activeFocus)
        return Colors.mOnSurface;
      if (!root.enabled)
        return Colors.mOutline;
      if (root.hovered)
        return root.hoverColor;
      return root.outlined ? root.backgroundColor : "transparent";
    }

    Behavior on color {
      enabled: !Colors.isTransitioning
      ColorAnimation {
        duration: Style.animationFast
        easing.type: Easing.OutCubic
      }
    }

    Behavior on border.color {
      enabled: !Colors.isTransitioning
      ColorAnimation {
        duration: Style.animationFast
        easing.type: Easing.OutCubic
      }
    }

    RowLayout {
      id: contentRow
      anchors.verticalCenter: parent.verticalCenter
      anchors.left: root.horizontalAlignment === Qt.AlignLeft ? parent.left : undefined
      anchors.horizontalCenter: root.horizontalAlignment === Qt.AlignHCenter ? parent.horizontalCenter : undefined
      anchors.leftMargin: root.horizontalAlignment === Qt.AlignLeft ? Style.marginL : 0
      width: Math.min(implicitWidth, bg.width - root.fontSize * 2)
      layoutDirection: root.iconTrailing ? Qt.RightToLeft : Qt.LeftToRight
      spacing: Style.marginXS

      NIcon {
        Layout.alignment: Qt.AlignVCenter
        visible: root.icon !== ""
        icon: root.icon
        pointSize: root.iconSize
        color: root.contentColor

        Behavior on color {
          enabled: !Colors.isTransitioning
          ColorAnimation {
            duration: Style.animationFast
            easing.type: Easing.OutCubic
          }
        }
      }

      NText {
        Layout.alignment: Qt.AlignVCenter
        Layout.fillWidth: true
        visible: root.text !== ""
        text: root.text
        pointSize: root.fontSize
        font.weight: root.fontWeight
        color: root.contentColor
        wrapMode: Text.NoWrap
        elide: Text.ElideRight

        Behavior on color {
          enabled: !Colors.isTransitioning
          ColorAnimation {
            duration: Style.animationFast
            easing.type: Easing.OutCubic
          }
        }
      }
    }

    // Fires on release inside the button, so a press can still be dragged away to cancel.
    MouseArea {
      id: mouseArea
      anchors.fill: parent
      enabled: root.enabled
      hoverEnabled: true
      acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
      cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

      onEntered: root.entered()
      onExited: root.exited()
      onClicked: function (mouse: MouseEvent) {
        if (mouse.button === Qt.LeftButton)
          root.clicked();
        else if (mouse.button === Qt.RightButton)
          root.rightClicked();
        else if (mouse.button === Qt.MiddleButton)
          root.middleClicked();
      }
    }
  }
}
