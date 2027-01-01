# foo_pod for foobar2000

Independent Windows fork of [musicmusic’s iPod manager](https://github.com/reupen/ipod_manager), based on [08e0657](https://github.com/reupen/ipod_manager/commit/08e0657b5ee09bd05cdb60273e1a139205d4d3f6). The original project and release downloads are at [yuo.be](https://yuo.be/ipod-manager).

**0.7.3-touch.4 · Experimental · foobar2000 x86**

The component and its preferences appear as **foo_pod**. The DLL keeps the original filename `foo_dop.dll` and component identifiers so existing installations can be updated in place. Install only one version at a time.

The target is the **iPod touch (4th generation), A1367, iPod4,1**, specifically iOS 6.1.6. A physical-device test is still required. The upstream component recognised this hardware but did not support native library writes on iOS 5 or later.

## Add music on iOS 6.1.6

Use foobar2000 for Windows **x86** with desktop iTunes and its COM interface. A 64-bit Windows installation is fine. You can leave the optional legacy mobile driver disabled.

### One-time setup

- Back up irreplaceable music. Before connecting the iPod, open **iTunes > Edit > Preferences > Devices** and prevent automatic syncing of iPods, iPhones and iPads. iTunes can otherwise start a sync when it opens, even if you cancel the component’s preview.
- For direct transfers, check **Manually manage music and videos** in the iPod’s **Summary**. If iTunes offers to erase or replace content, cancel and use the PC command below. The component never changes these settings.

### Transfer from foobar2000

- Connect just the unlocked A1367 by USB. Choose **File > iPod > Synchronise**, uncheck **Media library** and select a small playlist for the first test.
- With iTunes closed, choose **Enable and start** once to let foo_pod launch it for transfers. It tries to minimise the new window. iTunes may appear briefly or need attention. An existing window is left alone. To turn this off, uncheck **Start iTunes automatically for music transfers** under **Preferences > Tools > foo_pod > Mobile Devices**.
- Check the iPod name, iOS version and **Add** or **Skip** actions in the preview. Choose **Continue** to add the music or **Stop** to cancel. Let iTunes finish copying before ejecting. The component keeps iTunes open because copies may still be pending.
- **Send playlists**, **Send to iPod** and **Sync with iPod** use the same preview for a USB-only or read-only A1367. **File > iPod > Properties** checks detection without requesting a launch.
- To prepare a local playlist instead, right-click the tracks and select **iPod > Add to iTunes on this PC**. This command works with the iPod disconnected. Review the playlist and [Apple’s sync controls](https://support.apple.com/en-us/108347) before transferring. Device commands never fall back to the PC library.

**On iOS 6 these commands only add music.** The plugin never requests a mirror sync, removes existing tracks or auto-ejects the touch. Each run creates fresh playlists and may duplicate previously transferred music. Selected playlists keep their names. The media library gets a separate playlist. Files shared between playlists in one run are imported once and linked to the other playlists.

The component checks that one USB A1367 and one compatible iTunes device source are visible. It rechecks the source ID, name and version after confirmation. The COM interface does not verify the device serial number. A device visible only over Wi-Fi cannot be targeted directly.

Each playlist preserves the order of the first occurrence of each file path. Supported input extensions are MP3, M4A, AAC, WAV, AIF and AIFF. The actual codec must also be supported by iTunes and the iPod. Unsupported entries such as FLAC or cue subsongs are counted and skipped. Convert them first with foobar2000. An inaccessible supported file stops the preflight before any playlist is created. This route does not run the legacy tag remapping, ReplayGain conversion, artwork or transcoding pipeline.

**Stop** stops queuing tracks. An in-progress copy may finish. Check iTunes before retrying a partial import. New playlists and previously accepted items are left in place. The command never requests a full sync or deletes an existing playlist. iTunes retains its own sync settings.

## Read the device

For **File > iPod > Load library**, the existing mobile driver requires compatible 32-bit Apple Mobile Device Support and CoreFoundation libraries. Both combined and separate Apple Application Support installations are checked. Enable mobile device support in foo_pod preferences and restart foobar2000. These legacy dependencies may be unavailable on current systems. If they fail to load, leave this option off and use the iTunes command above.

On an A1367 with iOS 5, iOS 6 or unverified firmware, the component scans the audio files that Apple File Conduit exposes under `/iTunes_Control/Music/Fxx`. It reads tags into the configured local playlist. A successful scan replaces that playlist’s contents with an undo backup. An empty, cancelled or failed scan leaves its previous contents alone. Access to these files depends on the device and Apple driver. This scan does not reconstruct the device’s playlists, ratings or play counts.

The legacy database writer, cache updates and direct file mutations are blocked on these devices. Recognised iOS 4 releases retain the original database checks and dependency requirements. Other iPod families retain their existing code paths. Connect one player at a time when using an A1367.

## Build and test

- Clone with `git clone --recurse-submodules https://github.com/leonardecavele/foo_pod.git` or run `git submodule update --init --recursive` after cloning.
- Install Visual Studio 2022 with the v143 C++ x86 toolset, C++ ATL for x86/x64, Windows 10 or 11 SDK and [vcpkg](https://github.com/microsoft/vcpkg).
- From a Visual Studio Developer PowerShell in the repository root, run the following commands. The vcpkg integration command sets up MSBuild integration for your user account.

```powershell
vcpkg install ms-gsl:x86-windows wil:x86-windows
vcpkg integrate install
.\tools\build.ps1
```

For a Visual Studio 2019 installation with matching ATL, pass `-Toolset v142` to the build script. The script compiles the portable tests, builds `vc16/ipod_manager.sln` in Release/Win32 and packages `build/foo_dop.fb2k-component`. Install it in a separate portable foobar2000 x86 profile for testing.

The GitHub Actions workflow runs tests and a Windows build. Private repositories retain a test package for seven days after a non-PR build. On public repositories, only a push to `main` whose tip commit message includes `[test-dll]` uploads the component DLL and notices for one day. The public artifact excludes third-party DLLs. No GitHub release is created.

Run the portable tests without the Windows SDK on Linux or macOS with a C++17 compiler.

```sh
set -e
mkdir -p build
for source in tests/*.cpp; do
    test_bin="build/$(basename "$source" .cpp)"
    c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror "$source" -o "$test_bin"
    "$test_bin"
done
```

See the [hardware test checklist](docs/a1367-testing.md) before calling a build compatible.

## Licence

The iPod manager source code (contained in the `foo_dop` directory) is released under the Lesser GNU Public Licence (LGPL) (see `foo_dop/COPYING` and `foo_dop/COPYING.LESSER`).

The iPod manager SDK source code (contained in the `dop-sdk` directory) is released under the BSD Zero Clause (0BSD) licence (see `dop-sdk/LICENCE`).

### Before distributing

The plugin links to the prebuilt `MobileDeviceSign/iTunesCrypt.dll` included in the original repository. The source licence for `foo_dop` does not establish redistribution terms for every bundled binary. Check the original binary, SDK and submodule terms before making this repository public or distributing a component package. Keep the upstream notices and the matching source available. This fork does not add Apple installers or the optional legacy `iPhoneCalc.dll`.

## Acknowledgements

This repository includes the following libraries used to build foo_pod.

### zlib

Copyright (C) 1995-2010 Jean-loup Gailly and Mark Adler

http://zlib.net

For the licence, please see `zlib-1.2.5/zlib.h`


### SQLite

Public domain

https://www.sqlite.org
