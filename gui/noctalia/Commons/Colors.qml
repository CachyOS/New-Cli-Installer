pragma Singleton

import QtQuick

QtObject {
  id: root

  // Not "Color": QtQuick 6.12 ships a Color singleton that shadows it.
  // CachyOS "classic" dark palette (packageinstaller Look.qml).
  readonly property color mPrimary: "#22d3b7"
  readonly property color mOnPrimary: "#04211c"
  readonly property color mSecondary: "#5ab0f2"
  readonly property color mOnSecondary: "#04211c"
  readonly property color mTertiary: "#4be0c9"
  readonly property color mOnTertiary: "#04211c"

  readonly property color mError: "#ff7a7a"
  readonly property color mOnError: "#04211c"
  readonly property color mErrorContainer: "#3a1c1e"
  readonly property color mWarning: "#f4c05a"
  readonly property color mWarningContainer: "#372c14"
  readonly property color mPrimaryContainer: "#12332f"
  readonly property color mSurfaceHover: "#1e272b"

  readonly property color mSurface: "#0e1315"
  readonly property color mOnSurface: "#e9eff1"
  readonly property color mSurfaceVariant: "#171e21"
  readonly property color mOnSurfaceVariant: "#8c9da4"

  readonly property color mOutline: "#263136"
  readonly property color mShadow: "#000000"

  // Widgets fill with mHover and draw mOnHover on top, so it is the accent
  // hover shade rather than a near-surface tint.
  readonly property color mHover: "#4be0c9"
  readonly property color mOnHover: "#04211c"

  // Translucency is not used in the installer.
  readonly property bool isTransitioning: false
}
