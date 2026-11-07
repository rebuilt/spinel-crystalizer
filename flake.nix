{
  description = "Spinel — AOT Ruby compiler (C backend and experimental Crystal backend)";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";

  outputs =
    { self, nixpkgs }:
    let
      systems = [
        "x86_64-linux"
        "aarch64-linux"
        "x86_64-darwin"
        "aarch64-darwin"
      ];

      # The Crystal backend's allowlist is written against one Crystal release
      # (.github/workflows/crystal.yml pins the same one); a newer or older
      # stdlib silently changes which programs build and pass. Pin the upstream
      # release tarball instead of using nixpkgs' crystal (1.19.1).
      crystalVersion = "1.21.1";

      crystalSources = {
        x86_64-linux = {
          url = "https://github.com/crystal-lang/crystal/releases/download/${crystalVersion}/crystal-${crystalVersion}-1-linux-x86_64.tar.gz";
          hash = "sha256-CLV3nfjPKAxKeZWZhiu+TUIQO6CCqnNClWJxPIqfO0M=";
        };
        aarch64-linux = {
          url = "https://github.com/crystal-lang/crystal/releases/download/${crystalVersion}/crystal-${crystalVersion}-1-linux-aarch64.tar.gz";
          hash = "sha256-o3Nlt59Y1M0ythE7u5mD4h60HSM2Z+ADwBlSDjwkXkk=";
        };
        x86_64-darwin = {
          url = "https://github.com/crystal-lang/crystal/releases/download/${crystalVersion}/crystal-${crystalVersion}-1-darwin-universal.tar.gz";
          hash = "sha256-ujT6f7i8i5UfEtF+EvacnXzM44kAyqS4oX8bTynTdgU=";
        };
        aarch64-darwin = {
          url = "https://github.com/crystal-lang/crystal/releases/download/${crystalVersion}/crystal-${crystalVersion}-1-darwin-universal.tar.gz";
          hash = "sha256-ujT6f7i8i5UfEtF+EvacnXzM44kAyqS4oX8bTynTdgU=";
        };
      };

      # The compiler ships as a static, self-locating tree (bin, lib,
      # share/crystal/src); these are the libraries its *output* programs link
      # against. The wrapper only supplies the tools it shells out to.
      crystalFor =
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          inherit (pkgs) lib;
          src = crystalSources.${system};
          linkLibs = [
            pkgs.boehmgc
            pkgs.pcre2
            pkgs.libevent
            pkgs.libyaml
            pkgs.zlib
            pkgs.libxml2
            pkgs.openssl
            pkgs.gmp
          ];
        in
        pkgs.stdenv.mkDerivation {
          pname = "crystal";
          version = crystalVersion;

          src = pkgs.fetchurl { inherit (src) url hash; };

          nativeBuildInputs = [ pkgs.makeWrapper ];
          buildInputs = linkLibs;

          installPhase = ''
            runHook preInstall
            mkdir -p $out
            cp -r bin lib share $out/
            patchShebangs $out/bin
            wrapProgram $out/bin/crystal \
              --suffix PATH : ${
                lib.makeBinPath [
                  pkgs.pkg-config
                  pkgs.stdenv.cc
                  pkgs.which
                ]
              } \
              --suffix CRYSTAL_LIBRARY_PATH : ${lib.makeLibraryPath linkLibs} \
              --suffix PKG_CONFIG_PATH : ${lib.makeSearchPathOutput "dev" "lib/pkgconfig" linkLibs}
            runHook postInstall
          '';

          dontStrip = true;

          meta = {
            description = "The Crystal programming language (upstream release binary)";
            homepage = "https://crystal-lang.org/";
            license = lib.licenses.asl20;
            mainProgram = "crystal";
            platforms = lib.attrNames crystalSources;
          };
        };

      devShellFor =
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
          inherit (pkgs) lib;
          onLinux = pkgs.stdenv.hostPlatform.isLinux;
          # HEAD does not compile under gcc 14+ (a C23 incompatible-pointer-type
          # error in src/codegen_crystal.c); the README measures with gcc 13, so
          # pin it. macOS keeps its clang.
          shellStdenv = if onLinux then pkgs.gcc13Stdenv else pkgs.stdenv;
          ruby = pkgs.ruby_4_0;
          crystal = crystalFor system;
          linkLibs = [
            pkgs.openssl
            pkgs.zlib
            pkgs.libyaml
            pkgs.pcre2
            pkgs.libevent
            pkgs.boehmgc
            pkgs.libxml2
            pkgs.gmp
          ];
        in
        (pkgs.mkShell.override { stdenv = shellStdenv; }) {
          packages = [
            crystal
            ruby
            pkgs.gnumake
            pkgs.pkg-config
            pkgs.git
            pkgs.curl
            pkgs.cacert
            pkgs.which
            pkgs.ccache
            pkgs.perl
          ]
          ++ linkLibs
          # -lcrypt (common.mk) is libxcrypt on Linux; macOS has it in libSystem.
          ++ lib.optionals onLinux [ pkgs.libxcrypt ];

          shellHook = ''
            # `make deps` vendors the prism gem's C sources; one of them includes
            # <ruby.h> and ruby/config.h, so the Ruby header directories go on
            # CPATH (the repo's Makefile does not add them itself).
            export CPATH="$(${ruby}/bin/ruby -e 'print RbConfig::CONFIG["rubyhdrdir"]'):$(${ruby}/bin/ruby -e 'print RbConfig::CONFIG["rubyarchhdrdir"]')"''${CPATH:+:$CPATH}
            export SSL_CERT_FILE="${pkgs.cacert}/etc/ssl/certs/ca-bundle.crt"

            echo "Spinel dev shell"
            echo "  crystal: $(${crystal}/bin/crystal --version | head -n1)"
            echo "  ruby:    $(${ruby}/bin/ruby -v)"
            echo "  cc:      $(${shellStdenv.cc}/bin/cc --version | head -n1)"

            if [ ! -e vendor/prism/include/prism.h ]; then
              echo "  note:    run 'make deps' once to vendor prism/rbs"
            fi
          '';
        };
    in
    {
      packages = nixpkgs.lib.genAttrs systems (system: {
        crystal = crystalFor system;
        default = crystalFor system;
      });

      devShells = nixpkgs.lib.genAttrs systems (system: {
        default = devShellFor system;
      });

      formatter = nixpkgs.lib.genAttrs systems (system: nixpkgs.legacyPackages.${system}.nixfmt);
    };
}
