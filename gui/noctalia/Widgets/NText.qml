import QtQuick
import noctalia.Commons

// Wraps by default; single-line call sites opt into NoWrap + ElideRight.
Text {
  id: root

  property bool richTextEnabled: false
  property bool markdownTextEnabled: false
  property string family: Style.fontFamily
  property real pointSize: Style.fontSizeM
  property bool applyUiScale: true
  readonly property real fontScale: root.applyUiScale ? Style.uiScaleRatio : 1.0

  opacity: enabled ? 1.0 : 0.6
  font.family: root.family
  font.weight: Style.fontWeightMedium
  font.pointSize: Math.max(1, root.pointSize * root.fontScale)
  color: Colors.mOnSurface
  elide: Text.ElideNone
  wrapMode: Text.WordWrap
  verticalAlignment: Text.AlignVCenter
  // Text from the system and the network is shown as is, never as markup.
  textFormat: root.richTextEnabled ? Text.RichText : root.markdownTextEnabled ? Text.MarkdownText : Text.PlainText
}
