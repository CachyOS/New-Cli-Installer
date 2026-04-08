import QtQuick
import noctalia.Commons

// Rounded surface container; selectable cards draw the accent border and fill.
// Children go inside; give the card an implicit size or a layout size.
Rectangle {
  id: root

  property bool selectable: false
  property bool selected: false
  property bool interactive: root.selectable
  readonly property bool hovered: hover.hovered && root.interactive && root.enabled

  signal clicked

  radius: Style.radiusXS
  color: root.selected ? Colors.mPrimaryContainer : root.hovered ? Colors.mSurfaceHover : Colors.mSurfaceVariant
  border.width: root.selected || root.activeFocus ? Style.borderM : Style.borderS
  border.color: root.selected || root.activeFocus ? Colors.mPrimary : root.hovered ? Qt.alpha(Colors.mPrimary, 0.5) : Colors.mOutline
  opacity: enabled ? 1.0 : 0.6

  activeFocusOnTab: root.interactive
  Accessible.role: root.selectable ? Accessible.RadioButton : root.interactive ? Accessible.Button : Accessible.Grouping
  Accessible.checkable: root.selectable
  Accessible.checked: root.selected
  Accessible.onPressAction: root.clicked()
  Keys.onReturnPressed: root.clicked()
  Keys.onEnterPressed: root.clicked()
  Keys.onSpacePressed: root.clicked()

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

  HoverHandler {
    id: hover
    enabled: root.interactive
    cursorShape: Qt.PointingHandCursor
  }

  TapHandler {
    enabled: root.interactive && root.enabled
    onTapped: root.clicked()
  }
}
