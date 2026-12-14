# TextScope release command reference

Run from the TextScope repository root with the
[platform dependencies](DEVELOPER_GUIDE.md#dependencies-and-platform-setup)
installed. Use clean, committed sources when publishing. Package installation,
runtime, signatures, checksums and provenance are verified manually; only
application tests gate standalone builds. Examples use `0.1.0`;
update filenames and tags when the version changes.

## Standalone packages

### Release build and tests

macOS/Linux:

```sh
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DTEXTSCOPE_BUILD_TESTS=ON -DTEXTSCOPE_BUILD_EXAMPLE_PLUGIN=ON \
  -DTEXTSCOPE_BUNDLE_RUNTIME=ON -DTEXTSCOPE_INSTALL_EXAMPLE_PLUGIN=OFF
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

Add `-DCMAKE_PREFIX_PATH=/path/to/Qt` if needed. For Windows, use the
**MSYS2 UCRT64 shell** and add `-DCMAKE_CXX_COMPILER=g++`.
Ninja chooses concurrency automatically. Do not reuse another compiler's cache.

### Stage an installation (optional)

```sh
cmake --install build/release --prefix "$PWD/build/release/stage"
```

Creates the installed application layout and bundled runtime dependencies for
inspection. It does not install into the system application directory.

### Create a package

```sh
cpack --config build/release/CPackConfig.cmake -B build/release
```

CPack performs its own staging; the optional staging command is not required.

| Platform | Output | Launch after installation/extraction |
|---|---|---|
| macOS | DMG | Move `textscope.app` to Applications, then open it |
| Linux | TAR.GZ | `bin/tscope` |
| Windows UCRT64 | ZIP | `bin/tscope.exe` |

Packages and `.sha256` sidecars go to `build/release`. Extract complete archives,
not just executables. macOS builds are architecture-specific and ad-hoc signed,
**not Developer ID signed or notarized**.

For a macOS app installed in Applications, optionally expose the launcher
(check that the destination link does not already exist):

```sh
mkdir -p "$HOME/.local/bin"
ln -s /Applications/textscope.app/Contents/MacOS/tscope "$HOME/.local/bin/tscope"
```

Add that directory to PATH. Homebrew and pacman expose `tscope` automatically;
for standalone Linux/Windows archives, add the extracted `bin` directory to PATH.

## Source archive

```sh
cmake -P packaging/PrepareSource.cmake
```

Produces `build/releases/textscope-0.1.0-source.tar.gz` and its checksum.
The archive includes source provenance and excludes build/editor outputs.
Uncommitted changes are not rejected; they are recorded as `dirty=true` in
`SOURCE-MANIFEST.txt`. Never publish dirty snapshots.
Different same-name archives are protected: use `-DOUTPUT=<new-absolute-directory>`
for another local snapshot.

## Package recipes

Run after source preparation:

```sh
cmake -P packaging/PrepareRecipes.cmake
```

Generates recipes under `build/releases/homebrew`, `build/releases/arch` and
`build/releases/msys2`, with the source version, URL and checksum.
Downloads default to
`https://github.com/deepak-rawat/textscope/releases/download/textscope-v<VERSION>`.
Override with `-DRELEASE_URL=<base-url>` or `-DARCHIVE=<absolute-source-archive>`.

Recipes build and test from source with package-manager dependencies and runtime
bundling **OFF**. Preparation alone does not compile, install or publish anything.
There is no managed-package validation workflow; build and install the
Homebrew, Arch and MSYS2 recipes manually with the commands below before
distributing them.

### Homebrew public tap

The `deepak-rawat/tap` formula builds from source on Apple Silicon with macOS
Tahoe (26) or later. After publishing the GitHub release, verify the generated
formula's URL and SHA-256 against the **published** source archive. Copy
`homebrew/Formula/textscope.rb` from the generated recipes into `Formula/textscope.rb`
in [deepak-rawat/homebrew-tap](https://github.com/deepak-rawat/homebrew-tap),
then commit and push it there. Tap publication is manual; never publish a
`file://` URL or a checksum from a separately generated archive.

```sh
brew update
brew install --build-from-source deepak-rawat/tap/textscope
brew test deepak-rawat/tap/textscope
codesign --verify --deep --strict "$(brew --prefix textscope)/textscope.app"
tscope sample.log
```

Homebrew signs the app ad hoc in `post_install`; `brew test` checks the installed
launcher's version. The app uses Homebrew-managed libraries, not a bundled runtime.

### Arch Linux

```sh
cd build/releases/arch
makepkg --syncdeps --cleanbuild
makepkg --printsrcinfo > .SRCINFO
sudo pacman -U ./textscope-*.pkg.tar.zst
```

### MSYS2 UCRT64

Use the UCRT64 shell:

```sh
cd build/releases/msys2
makepkg-mingw --syncdeps --cleanbuild
pacman -U ./mingw-w64-ucrt-x86_64-textscope-*.pkg.tar.zst
```

For unpublished Arch/MSYS2 testing, copy the matching source archive beside
PKGBUILD. Do not run makepkg as root. Windows managed packages and standalone
ZIPs both use UCRT64 GCC, not MSVC/vcpkg.

## Draft releases and manual publication

Update the version in `CMakeLists.txt` (the indented `    VERSION x.y.z` line of
the multi-line `project()` call, which release scripts parse), commit and push,
then run from the
repository root:

```sh
git tag textscope-v0.1.0
git push origin textscope-v0.1.0
```

Alternatively: **Actions > TextScope release > Run workflow**, supplying
an existing matching tag. The [release workflow](../.github/workflows/textscope-release.yml)
validates the tag/version and builds the exact tagged commit.
After all required jobs pass, it assembles the assets, rechecks that the tag has
not moved, and creates a **draft**; it never publishes automatically.

Draft assets: macOS DMG, Linux TAR.GZ, UCRT64 Windows ZIP, source archive, and
recipe archive; each has a `.sha256` sidecar, plus `SHA256SUMS`. The recipe archive
contains the Homebrew formula and Arch/MSYS2 PKGBUILDs; native managed packages
and build-generated `.SRCINFO` are not included.
The Windows ZIP is built separately with bundling ON.
Assembly copies the expected files and generates checksums. It does not check
incoming checksums, package contents, recipe/source consistency or source
provenance; missing assets still fail. No ZIP/DMG/TAR is extracted, mounted or
launched by CI. Automated offscreen Qt functional tests remain enabled.
Performance tests and benchmarks run in the separate manual
**TextScope performance validation** workflow.

Download the draft assets and verify:

```sh
sha256sum --check SHA256SUMS
# macOS alternative:
shasum -a 256 --check SHA256SUMS
```

Before publishing, verify manually:

- Extract/mount each standalone package and launch it without development
  dependencies on PATH (for Windows, remove MSYS2 and confirm Qt's
  `qwindows.dll` platform plug-in is present, possibly under `share/qt6/plugins`).
- Check that `textscope --version` and `tscope --version` report the release
  version, then test GUI launch, file/filter operations and uninstall.
- On macOS, run `codesign --verify --deep --strict` on the app.
- Compare checksums, `SOURCE-MANIFEST.txt` revision/`dirty=false`, and each
  recipe's source URL and SHA-256 against the source archive.
- Check bundled dependencies, [license/source obligations](../THIRD_PARTY_NOTICES.md)
  and signing. Managed packages must not contain private runtimes or example plug-ins.
- Test recipes with local source archives until publication; draft URLs are not public.
- Open the draft in GitHub Releases and select **Publish release**.

Existing releases are not overwritten. If upload fails, inspect/delete the
partial draft before rerunning. Never move a release tag to different source.

### Outstanding release readiness

- Complete a native draft-release run and clean-machine checks, especially the UCRT64 ZIP.
- Verify managed upgrades/uninstall, public tap updates and additional architectures.
- Audit exact dependency versions, notices, source obligations and SBOM.
- Add macOS Developer ID signing, hardened-runtime/JIT checks and notarization.
- Public Homebrew tap/bottle publication is not automated.

## Local validation

From the repository root:

```sh
actionlint .github/workflows/*.yml
```

There are no packaging tests; package and installer checks are manual. Failed CI
test logs are available as workflow artifacts.
