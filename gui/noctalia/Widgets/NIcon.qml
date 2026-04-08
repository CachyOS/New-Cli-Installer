import QtQuick
import noctalia.Commons

Text {
  id: root

  property string icon: Icons.defaultIcon
  property real pointSize: Style.fontSizeL
  property bool applyUiScale: true

  visible: root.icon !== ""
  text: {
    if (root.icon === "")
      return "";
    const glyph = Icons.get(root.icon);
    if (glyph !== "")
      return glyph;
    console.warn("Icon", root.icon, "doesn't exist in the icons font");
    return Icons.get(Icons.defaultIcon);
  }
  textFormat: Text.PlainText
  font.family: Icons.fontFamily
  font.pointSize: Math.max(1, root.applyUiScale ? root.pointSize * Style.uiScaleRatio : root.pointSize)
  color: Colors.mOnSurface
  verticalAlignment: Text.AlignVCenter
  horizontalAlignment: Text.AlignHCenter
}
