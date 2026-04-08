pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets
import CachyInstaller

// Navigation footer: Back, step progress, primary action. Only the current
// step carries a label, so nothing truncates at the minimum width.
Rectangle {
    id: root

    property int currentStep: 0
    property bool backVisible: true
    property bool nextEnabled: true
    // The last step's action starts the install, so it reads differently and is danger-toned.
    property bool finalStep: false

    signal back
    signal next
    signal stepRequested(int step)

    implicitHeight: 56
    color: Colors.mSurfaceVariant

    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: Style.borderS
        color: Colors.mOutline
    }

    NButton {
        id: backButton
        anchors.left: parent.left
        anchors.leftMargin: Style.marginXL
        anchors.verticalCenter: parent.verticalCenter
        visible: root.backVisible
        flat: true
        text: qsTr("Back")
        icon: "chevron-left"
        onClicked: root.back()
    }

    RowLayout {
        id: steps
        anchors.centerIn: parent
        spacing: Style.marginXS
        Accessible.role: Accessible.ProgressBar
        Accessible.name: qsTr("Step %1 of %2").arg(root.currentStep + 1).arg(WizardState.stepTitles.length)

        Repeater {
            model: WizardState.stepTitles

            Rectangle {
                id: step

                required property int index
                required property string modelData
                readonly property bool done: step.index < root.currentStep
                readonly property bool current: step.index === root.currentStep

                Layout.alignment: Qt.AlignVCenter
                Layout.preferredWidth: step.current ? label.implicitWidth + 2 * Style.marginM : step.done ? 22 : 10
                Layout.preferredHeight: step.current ? 26 : step.done ? 6 : 10
                radius: height / 2
                color: step.current ? Colors.mPrimary : step.done ? (tap.hovered ? Colors.mPrimary : Qt.alpha(Colors.mPrimary, 0.45)) : "transparent"
                border.width: step.current || step.done ? 0 : Style.borderS
                border.color: Colors.mOnSurfaceVariant
                Accessible.role: step.done ? Accessible.Button : Accessible.StaticText
                Accessible.name: step.modelData
                Accessible.onPressAction: {
                    if (step.done)
                        root.stepRequested(step.index);
                }

                Behavior on Layout.preferredWidth {
                    NumberAnimation {
                        duration: Style.animationFast
                        easing.type: Easing.OutCubic
                    }
                }

                NText {
                    id: label
                    anchors.centerIn: parent
                    visible: step.current
                    text: step.modelData
                    pointSize: Style.fontSizeS
                    font.weight: Style.fontWeightBold
                    color: Colors.mOnPrimary
                    wrapMode: Text.NoWrap
                    elide: Text.ElideRight
                }

                // Larger than the 6 px bar so it is easy to hit.
                Item {
                    anchors.centerIn: parent
                    width: parent.width + Style.marginXS
                    height: 24
                    enabled: step.done

                    HoverHandler {
                        id: tap
                        cursorShape: Qt.PointingHandCursor
                    }

                    TapHandler {
                        onTapped: root.stepRequested(step.index)
                    }
                }
            }
        }
    }

    NButton {
        anchors.right: parent.right
        anchors.rightMargin: Style.marginXL
        anchors.verticalCenter: parent.verticalCenter
        enabled: root.nextEnabled
        text: root.finalStep ? qsTr("Install") : qsTr("Continue")
        icon: root.finalStep ? "download" : "chevron-right"
        iconTrailing: !root.finalStep
        backgroundColor: root.finalStep ? Colors.mError : Colors.mPrimary
        textColor: root.finalStep ? Colors.mOnError : Colors.mOnPrimary
        hoverColor: root.finalStep ? Qt.lighter(Colors.mError, 1.15) : Colors.mHover
        textHoverColor: root.finalStep ? Colors.mOnError : Colors.mOnHover
        onClicked: root.next()
    }
}
