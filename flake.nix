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
      # Clang 23 has no static reflection; the library has a second frontend for such a compiler, and
      # the presets clang and clang-sanitize test it. The package "clang" builds and tests with
      # that Clang, which uses the standard library of GCC 16 here (libstdc++).
      clangToolchain = pkgs: pkgs.llvmPackages_23.stdenv;

      # Who cannot install GCC 16 does not have its standard library either. The same Clang is
      # therefore tried with the standard libraries that such a machine has: that of LLVM (libc++),
      # and that of an older release of GCC.
      #
      # The driver of nixpkgs for libc++ finds the library, when it links, through the environment
      # of a build. Here the place of the library is added to the driver itself, so that the driver
      # links in the development shell too.
      clangWithLibcxx = pkgs: pkgs.llvmPackages_23.libcxxClang.override (old: {
        nixSupport = (old.nixSupport or { }) // {
          cc-ldflags = (old.nixSupport.cc-ldflags or [ ]) ++ [ "-L${pkgs.llvmPackages_23.libcxx}/lib" ];
        };
      });
      # The oldest release of GCC that nixpkgs has: the suite passes with its standard library, but
      # for two example programs that need what it lacks (docs/compiler-support.md). The name of its
      # driver, of its preset and of its package has the number.
      oldLibstdcxx = pkgs: pkgs.gcc13;
      oldLibstdcxxName = "clang-libstdcxx13";
      clangWithOldLibstdcxx = pkgs: pkgs.llvmPackages_23.clang.override { gccForLibs = (oldLibstdcxx pkgs).cc; };

      # The development shell gets the drivers of Clang under names of their own: the package of
      # Clang also has a c++ and a cc, and the compiler of the shell stays GCC. clang++ is Clang
      # with the standard library of GCC 16; the presets of CMakePresets.json name the others.
      clangDrivers = pkgs: pkgs.runCommand "dicxx-clang-drivers-${pkgs.llvmPackages_23.clang.version}" { } ''
        mkdir -p $out/bin
        ln -s ${pkgs.llvmPackages_23.clang}/bin/clang++ $out/bin/clang++
        ln -s ${clangWithLibcxx pkgs}/bin/clang++ $out/bin/clang++-libcxx
        ln -s ${clangWithOldLibstdcxx pkgs}/bin/clang++ $out/bin/${nixpkgs.lib.replaceStrings [ "clang" ] [ "clang++" ] oldLibstdcxxName}
      '';

      # the library, built and tested in the sandbox with the compiler of a stdenv
      dicxxWith = stdenv: pkgs: name: stdenv.mkDerivation {
        pname = name;
        version = "0.1.0";
        src = self;
        nativeBuildInputs = [ pkgs.cmake pkgs.ninja ];
        doCheck = true;
      };
    in
    {
      packages = forAll (pkgs: {
        default = dicxxWith (toolchain pkgs) pkgs "dicxx";
        # the same library, built and tested with the frontend without static reflection
        clang = dicxxWith (clangToolchain pkgs) pkgs "dicxx-clang";
        # and that frontend with the other standard libraries
        clang-libcxx = dicxxWith (pkgs.overrideCC (clangToolchain pkgs) (clangWithLibcxx pkgs)) pkgs "dicxx-clang-libcxx";
        ${oldLibstdcxxName} =
          dicxxWith (pkgs.overrideCC (clangToolchain pkgs) (clangWithOldLibstdcxx pkgs)) pkgs "dicxx-${oldLibstdcxxName}";
      });

      checks = forAll (pkgs: {
        default = self.packages.${pkgs.system}.default;
        clang = self.packages.${pkgs.system}.clang;
        clang-libcxx = self.packages.${pkgs.system}.clang-libcxx;
        ${oldLibstdcxxName} = self.packages.${pkgs.system}.${oldLibstdcxxName};
      });

      devShells = forAll (pkgs: {
        default = (pkgs.mkShell.override { stdenv = toolchain pkgs; }) {
          # go and gzip serve tools/record-gore, which records answers of the reference implementation
          packages = [ pkgs.cmake pkgs.ninja pkgs.gdb pkgs.go pkgs.gzip (clangDrivers pkgs) ];
          # _FORTIFY_SOURCE warns in builds without optimisation, and warnings are errors here
          hardeningDisable = [ "fortify" "fortify3" ];
        };
      });
    };
}
