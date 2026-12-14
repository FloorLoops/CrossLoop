# CrossLoop firmware fork

CrossLoop is a custom OS for the X4 Pro and X3, based on CrossPoint. The current testing line is 0.9.0. New builds show `CrossLoop 0.9.0-rc.N` in About; the original trial used the internal label `Personal 1.0.0-rc.1`. The initial OTA setup uses a manual application update to make that version transition. Subsequent releases must increase their version. Existing storage paths and board identifiers remain compatible. Upstream source, license and notices are retained.

This local fork starts at [CrossPoint 2.0.0](https://github.com/crosspoint-reader/crosspoint-reader/releases/tag/2.0.0), commit `42d58daaabcf469a2e5e1ba871714fb9dcf51d29`. The firmware, SDK, license, and upstream notices remain in the source tree.

## Build on Windows

Use a short path without spaces for both targets, especially the X3 tuned ESP-IDF framework. Use the supplied SDK in the source archive. For a Git checkout initialize pinned submodules. Keep the PlatformIO environment outside the source tree and retain the specified 6.1.19 tool version in both the outer and internal build environments.

~~~powershell
python -m venv ..\x4-build-tools
& ..\x4-build-tools\Scripts\python.exe -m pip install -r .\build-requirements-windows.txt
.\Build-X4Pro.ps1 -Device x4pro -Jobs 2
.\Build-X4Pro.ps1 -Device x3 -Jobs 2
~~~

Use optional -BuildPythonPath, -CorePath and -GitDirectory to reuse an existing toolchain. The helper compiles one board per invocation. A plain PlatformIO run now selects the paired profiles in platformio.crossloop.ini. Keep platformio.local.ini absent in release builds. An ignored local override could change the result.

| Model | Profile | Application |
|---|---|---|
| X4 Pro, ESP32-S3 | crossloop-x4pro | .pio/build/crossloop-x4pro/firmware.bin |
| X3, ESP32-C3 | crossloop-x3 | .pio/build/crossloop-x3/firmware.bin |

The X4 Pro keeps upstream PSRAM and USB defaults. X3 uses the tuned SDK and a dedicated model marker. Both profiles link the packaged SDK and enable the same application hub. Check the release version in src/network/PersonalRelease.h, the image and board identity, the two OTA slot sizes and the signature before distribution. Never offer a merged flash image as an update.

Read the [release procedure](personal_features/OTA.md) and [device checklist](personal_features/RC8-TESTING.md). Building does not publish, upload, write storage or confirm operation on a reader.

Before release, run `python -B test/test_crossloop_profiles.py`. This compares all shared dependencies, including both decoder revisions and both model selections, to the base profiles. A pin or package mismatch blocks release.
