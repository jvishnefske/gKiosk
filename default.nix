{ lib, stdenv, cmake, ninja, pkg-config, wrapGAppsHook3
, gtk3, webkitgtk_4_1, boost, glib-networking
}:

stdenv.mkDerivation {
  pname = "gkiosk";
  version = "1.0.0";

  src = lib.cleanSource ./.;

  # wrapGAppsHook3 wraps the binary so that it finds GIO modules without
  # help from the session environment. Without glib-networking among them
  # WebKit has no TLS backend and every https:// page fails to load.
  nativeBuildInputs = [ cmake ninja pkg-config wrapGAppsHook3 ];
  buildInputs = [ gtk3 webkitgtk_4_1 boost glib-networking ];

  cmakeFlags = [ "-GNinja" ];

  # Only the kiosk and its unit test are built. taskHelper is a scratch
  # program that is not installed and only compiles against the Boost 1.78
  # headers of the boost-headers submodule, which a flake build does not
  # fetch.
  ninjaFlags = [ "gKiosk" "kiosk_logic_test" ];

  doCheck = true;
  checkPhase = ''
    runHook preCheck
    ctest --output-on-failure
    runHook postCheck
  '';

  installPhase = ''
    runHook preInstall
    install -D -m 0755 gKiosk $out/bin/gkiosk
    runHook postInstall
  '';

  meta = with lib; {
    description = "Lightweight fullscreen kiosk web browser";
    platforms = platforms.linux;
  };
}
