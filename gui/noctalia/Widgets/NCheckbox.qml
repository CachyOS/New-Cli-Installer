import QtQuick
import QtQuick.Layouts
import noctalia.Commons

RowLayout {
  id: root

  property string label: ""
  property string description: ""
  property bool checked: false
  // tri-state parents: drawn filled with a dash; toggling it checks everything
  property bool partial: false
  property bool hovering: false
  property color activeColor: Colors.mPrimary
  property color activeOnColor: Colors.mOnPrimary
  property int baseSize: root.defaultSize
  property real labelSize: Style.fontSizeL

  readonly property int defaultSize: Style.baseWidgetSize * 0.7

  signal toggled(bool checked)
  signal entered
  signal exited

  Layout.fillWidth: true
  activeFocusOnTab: true
  Accessible.role: Accessible.CheckBox
  Accessible.name: root.label
  Accessible.checkable: true
  Accessible.checked: root.checked
  Accessible.checkStateMixed: root.partial
  Accessible.onToggleAction: root.toggled(!root.checked)
  Accessible.onPressAction: root.toggled(!root.checked)
  Keys.onSpacePressed: root.toggled(!root.checked)

  // Box first, as in Calamares; top-aligned so it stays on the label line
  // when the label or description wraps.
  Rectangle {
    id: box

    opacity: enabled ? 1.0 : 0.6
    Layout.margins: Style.borderS
    Layout.alignment: Qt.AlignTop
    implicitWidth: Style.toOdd(root.baseSize)
    implicitHeight: Style.toOdd(root.baseSize)
    radius: Style.iRadiusXS * (root.baseSize / root.defaultSize)
    color: root.checked || root.partial ? root.activeColor : Colors.mSurface
    border.color: root.activeFocus ? Colors.mPrimary : Colors.mOutline
    border.width: root.activeFocus ? Style.borderM : Style.borderS

    Behavior on color {
      ColorAnimation {
        duration: Style.animationFast
      }
    }

    Behavior on border.color {
      ColorAnimation {
        duration: Style.animationFast
      }
    }

    NIcon {
      visible: root.checked || root.partial
      x: Style.pixelAlignCenter(parent.width, width)
      y: Style.pixelAlignCenter(parent.height, height)
      icon: root.partial ? "minus" : "check"
      color: root.activeOnColor
      pointSize: Style.toOdd(root.baseSize * 0.5)
    }
  }

  NLabel {
    Layout.fillWidth: true
    label: root.label
    labelSize: root.labelSize
    description: root.description
  }

  HoverHandler {
    id: hover
    cursorShape: Qt.PointingHandCursor
    onHoveredChanged: {
      root.hovering = hover.hovered;
      if (hover.hovered)
        root.entered();
      else
        root.exited();
    }
  }

  TapHandler {
    enabled: root.enabled
    onTapped: root.toggled(!root.checked)
  }
}
