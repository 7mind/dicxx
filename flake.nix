{
  description = "dicxx: distage for C++26";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAll = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
      # The library needs C++26 static reflection (P2996 and its companions), which GCC has from
      # release 16 on, behind -freflection. The compiler is named explicitly so that a change of
      # the default compiler of nixpkgs does not change the toolchain of this project.
      toolchain = pkgs: pkgs.gcc16Stdenv;
    in
    {
      packages = forAll (pkgs: {
        default = (toolchain pkgs).mkDerivation {
          pname = "dicxx";
          version = "0.1.0";
          src = self;
          nativeBuildInputs = [ pkgs.cmake pkgs.ninja ];
          doCheck = true;
        };
      });

      checks = forAll (pkgs: { default = self.packages.${pkgs.system}.default; });

      devShells = forAll (pkgs: {
        default = (pkgs.mkShell.override { stdenv = toolchain pkgs; }) {
          # go and gzip serve tools/record-gore, which records answers of the reference implementation
          packages = [ pkgs.cmake pkgs.ninja pkgs.gdb pkgs.go pkgs.gzip ];
          # _FORTIFY_SOURCE warns in builds without optimisation, and warnings are errors here
          hardeningDisable = [ "fortify" "fortify3" ];
        };
      });
    };
}
