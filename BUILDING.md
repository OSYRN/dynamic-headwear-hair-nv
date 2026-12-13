# Build

Use Windows, Visual Studio 2022 Build Tools (C++ x86 tools) and a Windows SDK. The command files use the default Build Tools installation path; adjust that line if needed.

- `build-headwear.cmd` builds the independent headwear plugin.
- `build-plugin.cmd` builds the optional Dynamic Hair Physics NV interface update.
- `build.cmd` also builds the 71 existing hair-core tests. Run `build\HairCoreTests.exe`.
- `build-lease-tests.cmd` builds and runs the shared-interface ownership tests.
- `build-headwear-tests.cmd <cap.nif> <hair.nif>` runs the fitting and motion test with your own game/hair assets. These assets are not supplied.
- `build-rim-tests.cmd <cap.nif> <manifest.txt>` checks rim continuity at different hair volumes/densities and tests the local NIF paths listed in the manifest. The legacy fitting header is a regression reference; the runtime uses the updated fitter.

Install the desired DLL and its INI under `Data\NVSE\Plugins`, preferably through a mod manager. xNVSE is installed separately. The test driver, game logs, saves and private extracted assets are not part of this source release.
