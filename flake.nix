{
  description = "Mittari, a system monitor for Linux";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";

  outputs =
    { self, nixpkgs }:
    let
      forAllSystems =
        f:
        nixpkgs.lib.genAttrs [ "x86_64-linux" "aarch64-linux" ] (
          system: f nixpkgs.legacyPackages.${system}
        );
    in
    {
      # nix build, nix run
      packages = forAllSystems (pkgs: rec {
        mittari = pkgs.callPackage ./package.nix { };
        default = mittari;
      });

      # nix develop: everything to build it with cmake by hand
      devShells = forAllSystems (pkgs: {
        default = pkgs.mkShell {
          inputsFrom = [ self.packages.${pkgs.stdenv.hostPlatform.system}.mittari ];
        };
      });

      # Adds pkgs.mittari
      overlays.default = final: _prev: {
        mittari = final.callPackage ./package.nix { };
      };
    };
}
