import QtQuick
import noctalia.Widgets

// Masked NTextInput without a clear button; the value is the inherited `text`.
NTextInput {
    showClearButton: false
    inputItem.echoMode: TextInput.Password
    inputMethodHints: Qt.ImhHiddenText | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
}
