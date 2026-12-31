{
  lib,
  stdenv,
  cmake,
  ninja,
  qt6,
  hwdata,
  slurp,
}:

stdenv.mkDerivation {
  pname = "mittari";
  # The version in CMakeLists.txt is the only one to change for a release
  version = builtins.head (
    builtins.match ".*project\\([^)]*VERSION ([0-9.]+).*" (builtins.readFile ./CMakeLists.txt)
  );

  src = lib.fileset.toSource {
    root = ./.;
    fileset = lib.fileset.unions [
      ./CMakeLists.txt
      ./mittari.desktop
      ./data
      ./qml
      ./src
    ];
  };

  nativeBuildInputs = [
    cmake
    ninja
    qt6.wrapQtAppsHook
  ];

  buildInputs = [
    qt6.qtbase
    qt6.qtdeclarative
    qt6.qtsvg
    qt6.qtwayland
  ];

  cmakeFlags = [
    (lib.cmakeFeature "MITTARI_PCI_IDS" "${hwdata}/share/hwdata/pci.ids")
  ];

  # For picking a window by clicking it in Hyprland. The rest of what Mittari starts (systemctl,
  # pkexec…) has to be the system's own.
  qtWrapperArgs = [
    "--suffix"
    "PATH"
    ":"
    (lib.makeBinPath [ slurp ])
  ];

  meta = {
    description = "System monitor for Linux in Tokyo Night colours";
    homepage = "https://github.com/Su0pp/mittari";
    license = lib.licenses.gpl3Plus;
    mainProgram = "mittari";
    platforms = lib.platforms.linux;
  };
}
