pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

RowLayout {
  id: root

  property real minimumWidth: 200
  property real popupHeight: 180

  property string label: ""
  property string description: ""
  // See NComboRoles for the accepted shapes.
  property var model
  property string currentKey: ""
  property string placeholder: ""
  property real baseSize: 1.0
  // Share of the row a long label may take before it wraps.
  property real labelRatio: 0.45

  readonly property real preferredHeight: Math.round(Style.baseWidgetSize * 1.1 * root.baseSize)

  signal selected(string key)

  spacing: Style.marginL

  // The C++ model looks the key up in O(1); the others go through ComboBox's own scan.
  function syncIndex(): void {
    combo.currentIndex = roles.keyed ? root.model.indexOfKey(root.currentKey) : combo.indexOfValue(root.currentKey);
  }

  function select(index: int): void {
    if (index < 0 || index >= combo.count)
      return;
    combo.currentIndex = index;
    root.selected(String(combo.valueAt(index)));
  }

  onCurrentKeyChanged: root.syncIndex()
  onModelChanged: Qt.callLater(root.syncIndex)

  NComboRoles {
    id: roles
    model: root.model
  }

  // Preferred width 0: a long label wraps within its stretch share instead
  // of widening the row; a short one stops at its own width.
  NLabel {
    Layout.fillWidth: true
    Layout.preferredWidth: 0
    Layout.maximumWidth: implicitWidth
    Layout.horizontalStretchFactor: Math.round(root.labelRatio * 100)
    label: root.label
    description: root.description
  }

  ComboBox {
    id: combo

    opacity: enabled ? 1.0 : 0.6
    Layout.margins: Style.borderS
    Layout.fillWidth: true
    Layout.horizontalStretchFactor: 100 - Math.round(root.labelRatio * 100)
    Layout.minimumWidth: Math.round(root.minimumWidth * Style.uiScaleRatio)
    Layout.preferredHeight: Math.round(root.preferredHeight * Style.uiScaleRatio)
    implicitWidth: Layout.minimumWidth
    model: root.model
    textRole: roles.textRole
    valueRole: roles.valueRole
    Accessible.name: root.label !== "" ? root.label : root.placeholder

    // Coalesced: a model filled row by row would otherwise rescan per row.
    onCountChanged: Qt.callLater(root.syncIndex)
    onActivated: function (index: int) {
      root.select(index);
    }

    Keys.onUpPressed: function (event: KeyEvent) {
      event.accepted = combo.popup.visible;
      if (event.accepted && listView.currentIndex > 0) {
        listView.currentIndex--;
        listView.positionViewAtIndex(listView.currentIndex, ListView.Contain);
      }
    }

    Keys.onDownPressed: function (event: KeyEvent) {
      event.accepted = combo.popup.visible;
      if (event.accepted && listView.currentIndex < combo.count - 1) {
        listView.currentIndex++;
        listView.positionViewAtIndex(listView.currentIndex, ListView.Contain);
      }
    }

    Keys.onReturnPressed: function (event: KeyEvent) {
      event.accepted = combo.popup.visible;
      if (event.accepted) {
        root.select(listView.currentIndex);
        combo.popup.close();
      }
    }

    Keys.onEnterPressed: function (event: KeyEvent) {
      combo.Keys.returnPressed(event);
    }

    background: Rectangle {
      implicitWidth: Math.round(Style.baseWidgetSize * 3.75 * Style.uiScaleRatio)
      implicitHeight: Math.round(root.preferredHeight * Style.uiScaleRatio)
      color: Colors.mSurface
      border.color: combo.activeFocus ? Colors.mSecondary : Colors.mOutline
      border.width: Style.borderS
      radius: Style.iRadiusM

      Behavior on border.color {
        ColorAnimation {
          duration: Style.animationFast
        }
      }
    }

    contentItem: NText {
      leftPadding: Style.marginL
      rightPadding: combo.indicator.width + Style.marginL
      pointSize: Style.fontSizeM
      wrapMode: Text.NoWrap
      elide: Text.ElideRight
      color: combo.currentIndex >= 0 ? Colors.mOnSurface : Colors.mOnSurfaceVariant
      text: combo.currentIndex >= 0 ? combo.displayText : root.placeholder
    }

    indicator: NIcon {
      x: combo.width - width - Style.marginM
      y: combo.topPadding + (combo.availableHeight - height) / 2
      icon: "caret-down"
      pointSize: Style.fontSizeL
    }

    popup: Popup {
      y: combo.height + Style.marginS
      implicitWidth: combo.width
      implicitHeight: Math.min(Math.round(root.popupHeight * Style.uiScaleRatio), listView.contentHeight + Style.margin2M)
      padding: Style.marginM

      onOpened: {
        listView.currentIndex = combo.currentIndex;
        listView.positionViewAtIndex(combo.currentIndex, ListView.Beginning);
      }

      contentItem: NListView {
        id: listView
        model: combo.popup.visible ? combo.delegateModel : null
        highlightMoveDuration: 0
      }

      background: Rectangle {
        color: Colors.mSurfaceVariant
        border.color: Colors.mOutline
        border.width: Style.borderS
        radius: Style.iRadiusM
      }
    }

    delegate: ItemDelegate {
      id: row

      required property int index
      required property var model
      readonly property bool isHighlighted: listView.currentIndex === row.index

      width: listView.availableWidth
      leftPadding: Style.marginM
      rightPadding: Style.marginM
      topPadding: Style.marginS
      bottomPadding: Style.marginS
      hoverEnabled: true
      highlighted: row.isHighlighted
      Accessible.name: delegateText.text

      onHoveredChanged: {
        if (row.hovered)
          listView.currentIndex = row.index;
      }
      onClicked: {
        root.select(row.index);
        combo.popup.close();
      }

      contentItem: NText {
        id: delegateText
        pointSize: Style.fontSizeM
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
        color: row.isHighlighted ? Colors.mOnHover : Colors.mOnSurface
        text: String(row.model[roles.textRole] ?? "")
      }

      background: Rectangle {
        radius: Style.iRadiusS
        color: row.isHighlighted ? Colors.mHover : "transparent"
      }
    }
  }
}
