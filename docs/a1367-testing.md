# A1367 hardware test plan

Target hardware is iPod touch 4G, Apple product iPod4,1, USB 05AC:129E, iOS 6.1.6. Use a disposable foobar2000 x86 profile and test media you can replace. Record the Windows, iTunes, Apple driver and component versions. Do not publish serial numbers, UDIDs, addresses, personal paths or raw device logs.

## Component identity

- In a disposable profile, install over the previous fork and restart foobar2000. Verify that **Preferences > Components** lists **foo_pod** once, with filename `foo_dop.dll`. Check that **Preferences > Tools > foo_pod** retains the previous settings.

## Before connecting

- Keep independent copies of existing music and playlists. Prevent automatic device sync in iTunes before plugging in. Do not switch a populated device to another library or accept a replacement prompt.
- Start with the mobile driver disabled and iTunes closed. Choose **iPod > Add to iTunes on this PC** on an unsupported or missing file. The command should stop before launch.
- With desktop iTunes open and no iPod, select two known-good MP3 or AAC/M4A tracks. Include a Unicode path and a repeated path. Run the PC command. Verify the preview names this PC and the existing window stays open. Cancel and check no new playlist. Repeat and continue. Both files should appear once in selection order.

## Startup and preview

- Close iTunes. Connect only the A1367 with automatic sync disabled. **File > iPod > Properties** should show the USB model without starting iTunes. If iTunes is already open and exposes the device, expect its name and firmware.
- Make two local playlists containing the same test MP3 and one different track each. Add a FLAC to one list. In **Synchronise**, uncheck **Media library** and select both playlists. Cancel the startup prompt. Confirm iTunes stays closed.
- Repeat and choose **Enable and start**. Check iTunes minimises and device discovery finishes. Expect the usual preview with the iPod name, firmware, two new playlists, three files to add and one skipped entry. Verify Artist, Title and Action for visible rows and after scrolling. Choose **Stop**. Check that no playlist, deletion, eject or sync was requested.
- Close iTunes after all background work completes and repeat. No startup prompt should appear. Clear the setting under **Preferences > Tools > foo_pod > Mobile Devices** and verify the prompt returns on the next cold start. With iTunes already open, confirm the window state stays unchanged.
- Repeat **Send playlists**, **Send to iPod** and **Sync with iPod** (if enabled) with one MP3. Verify that cancelling never continues into native sync. With a classic iPod alone, verify the original sync preview still opens and cancel it.

## USB import

- Disconnect the A1367 during the preview, then confirm. The stale target must be rejected. Check that the component created no local playlist. Attach a second Apple player before starting a new transfer and verify the component blocks the ambiguous selection.
- On a device already configured for manual music management, try a single MP3 using **Send to iPod** and **Continue**. Check the new playlist and play the track in Music after iTunes finishes and the device is ejected. Verify existing music and playlists are intact.
- Test both playlists with fresh names. Check the supported tracks’ order and the shared song in both playlists. Stop a later import between tracks. Check the reported count against iTunes and verify no unrequested retry.
- If iTunes refuses an operation, record the error and last confirmed track count. Check for an empty or partial playlist. Use the separate PC command for local import. Never accept a prompt to replace existing music during this test.

## Reading and regression checks

- With compatible legacy Apple libraries, enable mobile support and restart foobar2000. Open the device properties and confirm the model, software version and read-only state.
- Put a marker track in the local autosend playlist. Selecting the panel node should leave it intact. Use **Load library**, verify titles and playback, then undo the replacement. Cancel another scan and verify the marker remains.
- Check empty media, unavailable folders, locked playlists and disconnection using a test device. Native write commands should report read-only without creating a cache or sync marker.
- On another supported model, check device detection, normal library loading and existing menu commands. Test any legacy writes only with disposable media.

## Scope of the automated tests

The portable suites cover model and firmware classification, media path filtering, ambiguous USB devices, target changes, input extensions, startup, cancellation and simulated iTunes transfers. The Windows suite also exercises property calls and errors with an IDispatch test double. These tests do not prove driver compatibility, COM support in a given iTunes release, or playback on physical hardware.
