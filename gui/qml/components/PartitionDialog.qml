import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Modal form for the Manual editor: title, the caller's fields as children,
// an error line and Cancel / confirm. `confirmed` does not close the dialog,
// so the caller validates, sets errorText or calls close().
Popup {
    id: dlg

    property string title
    property string confirmText: qsTr("OK")
    property bool destructive: false
    // cleared on every open
    property alias errorText: errorLabel.text
    default property alias content: body.data

    signal confirmed

    anchors.centerIn: Overlay.overlay
    width: Math.min(460, (Overlay.overlay?.width ?? 460) - Style.margin2XL)
    // a tall form scrolls inside the dialog instead of running off the window
    height: Math.min(implicitHeight, (Overlay.overlay?.height ?? implicitHeight) - Style.margin2XL)
    modal: true
    focus: true
    padding: Style.marginXL
    closePolicy: Popup.CloseOnEscape

    onOpened: errorLabel.text = ""

    background: Rectangle {
        color: Colors.mSurfaceVariant
        radius: Style.radiusS
        border.color: Colors.mOutline
        border.width: Style.borderS
    }

    contentItem: ColumnLayout {
        spacing: Style.marginL
        Accessible.role: Accessible.Dialog
        Accessible.name: dlg.title
        Keys.onReturnPressed: dlg.confirmed()
        Keys.onEnterPressed: dlg.confirmed()

        NText {
            Layout.fillWidth: true
            visible: dlg.title !== ""
            text: dlg.title
            pointSize: Style.fontSizeXL
            font.weight: Style.fontWeightBold
            wrapMode: Text.Wrap
        }

        NScrollView {
            id: scroller
            Layout.fillWidth: true
            Layout.fillHeight: true
            implicitHeight: body.implicitHeight
            contentHeight: body.implicitHeight

            ColumnLayout {
                id: body
                width: scroller.availableWidth
                spacing: Style.marginM
            }
        }

        InlineError {
            id: errorLabel
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: Style.marginM

            NButton {
                text: qsTr("Cancel")
                outlined: true
                Accessible.name: qsTr("Cancel %1").arg(dlg.title)
                onClicked: dlg.close()
            }

            NButton {
                text: dlg.confirmText
                backgroundColor: dlg.destructive ? Colors.mError : Colors.mPrimary
                textColor: dlg.destructive ? Colors.mOnError : Colors.mOnPrimary
                onClicked: dlg.confirmed()
            }
        }
    }
}
