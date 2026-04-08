pragma Singleton

import QtQuick

QtObject {
  id: root

  readonly property string fontFamily: fontLoader.name
  // Unknown names (e.g. from fetched net-profiles) render as a neutral glyph.
  readonly property string defaultIcon: "package"
  readonly property var icons: IconsTabler.icons
  readonly property var aliases: IconsTabler.aliases

  property FontLoader fontLoader: FontLoader {
    source: Qt.resolvedUrl("Assets/Fonts/tabler/noctalia-tabler-icons.ttf")
  }

  function get(iconName: string): string {
    const name = root.aliases[iconName] ?? iconName;
    return root.icons[name] ?? "";
  }
}
