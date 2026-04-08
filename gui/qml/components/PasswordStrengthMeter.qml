pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import noctalia.Commons
import noctalia.Widgets

// Four-segment strength bar for `password`: length plus character-class
// diversity. A hint only; it never blocks Continue.
ColumnLayout {
    id: root

    property string password

    // 0..4; anything under 6 characters stays at 0.
    readonly property int score: root.rate(root.password)
    readonly property color tone: root.score <= 1 ? Colors.mError : root.score === 2 ? Colors.mWarning : Colors.mPrimary
    readonly property string verdict: root.score === 0 ? qsTr("Too weak") : root.score === 1 ? qsTr("Weak")
        : root.score === 2 ? qsTr("Fair") : root.score === 3 ? qsTr("Good") : qsTr("Strong")

    function rate(p: string): int {
        if (p.length < 6)
            return 0;
        let classes = 0;
        for (const re of [/[a-z]/, /[A-Z]/, /[0-9]/, /[^A-Za-z0-9]/]) {
            if (re.test(p))
                ++classes;
        }
        const s = (p.length >= 8 ? 1 : 0) + (p.length >= 12 ? 1 : 0) + (classes >= 3 ? 1 : 0) + (classes >= 4 ? 1 : 0);
        return Math.min(s, 4);
    }

    spacing: Style.marginXS
    // reserved while empty so the fields below do not jump
    opacity: root.password !== "" ? 1 : 0
    Accessible.role: Accessible.Indicator
    Accessible.name: qsTr("Password strength: %1").arg(root.verdict)

    RowLayout {
        Layout.fillWidth: true
        spacing: Style.marginXS

        Repeater {
            model: 4

            Rectangle {
                required property int index

                Layout.fillWidth: true
                Layout.preferredHeight: 4
                radius: 2
                color: root.score > index ? root.tone : Qt.alpha(Colors.mOnSurfaceVariant, 0.2)

                Behavior on color {
                    ColorAnimation {
                        duration: Style.animationFast
                    }
                }
            }
        }
    }

    NText {
        Layout.fillWidth: true
        text: qsTr("Password strength: %1").arg(root.verdict)
        pointSize: Style.fontSizeXS
        color: root.tone
    }
}
