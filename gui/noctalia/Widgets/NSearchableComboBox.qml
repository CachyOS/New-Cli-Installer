pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQml.Models
import noctalia.Commons
import noctalia.Widgets

RowLayout {
  id: root

  property real minimumWidth: 280
  property real popupHeight: 180

  property bool selectOnNavigation: true
  property string label: ""
  property string description: ""
  // See NComboRoles for the accepted shapes.
  property var model
  property string currentKey: ""
  property string placeholder: ""
  property string searchPlaceholder: qsTr("Search...")
  // Share of the row a long label may take before it wraps.
  property real labelRatio: 0.45

  readonly property real preferredHeight: Math.round(Style.baseWidgetSize * 1.1)

  signal selected(string key)

  spacing: Style.marginL
  Layout.fillWidth: true

  function syncIndex(): void {
    combo.currentIndex = roles.keyed ? root.model.indexOfKey(root.currentKey) : combo.indexOfValue(root.currentKey);
  }

  // Filtering moves rows between DelegateModel groups; the source model is never copied.
  function refilter(query: string): void {
    const needle = query.trim().toLowerCase();
    const all = filtered.items;
    for (let i = 0; i < all.count; ++i) {
      const entry = all.get(i);
      entry.inMatches = needle === "" || String(entry.model[roles.textRole] ?? "").toLowerCase().includes(needle);
    }
    listView.currentIndex = 0;
  }

  function selectHighlighted(): void {
    const index = listView.currentIndex;
    if (index < 0 || index >= matches.count)
      return;
    root.selected(String(matches.get(index).model[roles.valueRole]));
  }

  onCurrentKeyChanged: root.syncIndex()
  onModelChanged: Qt.callLater(root.syncIndex)

  NComboRoles {
    id: roles
    model: root.model
  }

  DelegateModel {
    id: filtered

    model: root.model
    filterOnGroup: "matches"
    groups: [
      DelegateModelGroup {
        id: matches
        name: "matches"
        includeByDefault: true
      }
    ]

    delegate: ItemDelegate {
      id: row

      required property var model

      width: listView.availableWidth
      leftPadding: Style.marginM
      rightPadding: Style.marginM
      topPadding: Style.marginS
      bottomPadding: Style.marginS
      hoverEnabled: true
      highlighted: ListView.isCurrentItem
      Accessible.name: rowText.text

      // Rows are indexed in the filtered view, not the source model.
      onHoveredChanged: {
        if (row.hovered)
          listView.currentIndex = listView.indexAt(row.x, row.y + 1);
      }
      onClicked: {
        root.selected(String(row.model[roles.valueRole]));
        combo.popup.close();
      }

      contentItem: NText {
        id: rowText
        text: String(row.model[roles.textRole] ?? "")
        pointSize: Style.fontSizeM
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
        color: row.highlighted ? Colors.mOnHover : Colors.mOnSurface
      }

      background: Rectangle {
        color: row.highlighted ? Colors.mHover : "transparent"
        radius: Style.iRadiusS
      }
    }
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

  Item {
    Layout.fillWidth: true
    Layout.horizontalStretchFactor: 100 - Math.round(root.labelRatio * 100)
  }

  ComboBox {
    id: combo

    opacity: enabled ? 1.0 : 0.6
    Layout.margins: Style.borderS
    Layout.minimumWidth: Math.round(root.minimumWidth * Style.uiScaleRatio)
    Layout.preferredHeight: Math.round(root.preferredHeight * Style.uiScaleRatio)
    implicitWidth: Layout.minimumWidth
    model: root.model
    textRole: roles.textRole
    valueRole: roles.valueRole
    Accessible.name: root.label !== "" ? root.label : root.placeholder

    // Coalesced: a model filled row by row would otherwise rescan per row.
    onCountChanged: Qt.callLater(root.syncIndex)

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
      width: combo.width
      height: Math.round((root.popupHeight + 60) * Style.uiScaleRatio)
      padding: Style.marginM

      onOpened: {
        listView.currentIndex = Math.max(0, combo.currentIndex);
        searchInput.inputItem.forceActiveFocus();
      }
      onClosed: searchInput.text = ""

      contentItem: ColumnLayout {
        spacing: Style.marginS

        NTextInput {
          id: searchInput
          inputIconName: "search"
          Layout.fillWidth: true
          placeholderText: root.searchPlaceholder
          fontSize: Style.fontSizeS
          onTextChanged: root.refilter(searchInput.text)

          Keys.onPressed: function (event: KeyEvent) {
            switch (event.key) {
            case Qt.Key_Return:
            case Qt.Key_Enter:
              root.selectHighlighted();
              combo.popup.close();
              break;
            case Qt.Key_Escape:
              combo.popup.close();
              break;
            case Qt.Key_Up:
              if (listView.currentIndex > 0) {
                listView.currentIndex--;
                if (root.selectOnNavigation)
                  root.selectHighlighted();
              }
              break;
            case Qt.Key_Down:
              if (listView.currentIndex < listView.count - 1) {
                listView.currentIndex++;
                if (root.selectOnNavigation)
                  root.selectHighlighted();
              }
              break;
            default:
              return;
            }
            event.accepted = true;
          }
        }

        NListView {
          id: listView
          Layout.fillWidth: true
          Layout.fillHeight: true
          model: combo.popup.visible ? filtered : null
          horizontalPolicy: ScrollBar.AlwaysOff
          verticalPolicy: ScrollBar.AsNeeded

          onCurrentIndexChanged: {
            if (listView.currentIndex >= 0)
              listView.positionViewAtIndex(listView.currentIndex, ListView.Contain);
          }
        }
      }

      background: Rectangle {
        color: Colors.mSurfaceVariant
        border.color: Colors.mOutline
        border.width: Style.borderS
        radius: Style.iRadiusM
      }
    }
  }
}
