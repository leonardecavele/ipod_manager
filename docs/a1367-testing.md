# A1367 hardware test plan

Target hardware is iPod touch 4G, Apple product iPod4,1, USB 05AC:129E, iOS 6.1.6. Use a disposable foobar2000 x86 profile and test media you can replace. Record the Windows, iTunes, Apple driver and component versions. Do not publish serial numbers, UDIDs, addresses, personal paths or raw device logs.

## Before connecting

- Keep independent copies of existing music and playlists. Check the iTunes automatic sync preference before plugging in. Do not switch a populated device to a different library or accept a replacement prompt.
- Start with the mobile driver disabled. Select a FLAC, a stream or a missing file. Preflight should stop before a playlist is created.
- With desktop iTunes open and no iPod, select two known-good MP3 or AAC/M4A tracks. Include a Unicode path and a repeated path. Only the PC destination should be enabled. Cancel and verify no new playlist. Repeat with the PC option and check the two files appear once in selection order.

## Regression check for Synchronise

- Leave mobile device support off. With desktop iTunes showing the USB A1367, check **File > iPod > Properties**. Expect the USB model and, if iTunes exposes the source, the device name and firmware.
- Make two local playlists containing the same test MP3 and one different track each. Add a FLAC to one list. In **Synchronise**, uncheck **Media library** and select both playlists. Expect the iTunes destination picker with two lists, three files and one skipped entry. Cancel. No playlist, deletion, eject or sync request should occur.
- Repeat on the PC destination. Confirm both playlist names, the order of the supported tracks and the shared song in both playlists. Verify the device has not been targeted. Use fresh test names for further runs.
- Repeat **Send playlists**, **Send to iPod** and **Sync with iPod** (if enabled) with one MP3. Verify that cancelling the picker never continues into native sync. With a classic iPod alone, verify the original sync preview still opens and cancel it.

## USB import

- Connect only the A1367. Wait for it to appear in iTunes. Confirm the destination dialog shows the expected name and version. Disconnect it while the dialog is open, then confirm. The stale target must be rejected.
- On a device already configured for manual music management, try a single MP3 using **Add to iPod**. Check the new playlist and play the track in Music after iTunes finishes and the device is ejected. Verify existing music and playlists are intact.
- If iTunes refuses the operation, record the error and the last confirmed track count. Check for an empty or partial playlist. Use the PC option and review the sync selection in iTunes. Never accept a prompt to replace existing music during this test.
- With a second Apple player attached, the direct option should be unavailable. With only one device attached, stop an import between tracks. Check the reported count against iTunes and verify no unrequested retry.

## Reading and regression checks

- With compatible legacy Apple libraries, enable mobile support and restart foobar2000. Open the device properties and confirm the model, software version and read-only state.
- Put a marker track in the local autosend playlist. Selecting the panel node should leave it intact. Use **Load library**, verify titles and playback, then undo the replacement. Cancel another scan and verify the marker remains.
- Check empty media, unavailable folders, locked playlists and disconnection using a test device. Native write commands should report read-only without creating a cache or sync marker.
- On another supported model, check device detection, normal library loading and existing menu commands. Test any legacy writes only with disposable media.

## Scope of the automated tests

The portable suites cover model and firmware classification, media path filtering, ambiguous USB devices, target changes, input extensions and simulated iTunes transfers. They do not prove driver compatibility, COM support in a given iTunes release, or playback on physical hardware.
