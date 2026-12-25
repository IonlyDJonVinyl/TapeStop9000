# BEST F\*CKING TAPESTOP EVER 9000

A VST3 and standalone tape effect for Windows and macOS by [IonlyDJonVinyl](https://github.com/IonlyDJonVinyl). The plug-in is listed in DAWs as **PEPPY TapeStop 9000**.
Download the [latest release](https://github.com/IonlyDJonVinyl/TapeStop9000/releases/latest) and extract the ZIP.
Windows x64 and universal macOS (Apple Silicon + Intel) builds are included;
the VST3 bundle and standalone application are both in the package.
The macOS builds are ad-hoc signed, not notarized. On first launch,
right-click the app and choose Open, or clear the quarantine flag:
`xattr -dr com.apple.quarantine "PEPPY TapeStop 9000.vst3"`.

![TapeStop 9000 editor](docs/editor.png)

## Features

- **Two editable curves** â€” `START` (ramp up from stopped) and `STOP` (ramp down to stopped). Drag nodes, drag tension handles to bias each segment concave/convex, right-click to add a node, double-click to delete.
- **STOP / KILL button** â€” toggle latch the slowdown.
- **DIRECTION** â€” hold SLIP REV for immediate reverse and release to return to live playback. REV latches and ramps the motor. FWD restores forward playback. Host automation holds its selected direction.
- **X-PAD** â€” eight beat loops from a sixteenth note to four bars, BPM-synced to the host. Reverse playback wraps inside the captured loop.
- **Tape character stack** â€” Wow, Flutter, Noise, Saturate.
- **Instability stack** â€” Wobble, Dropouts, Pitch Drift, Random.
- **Engine quality modes** â€” Ultra Clean, Vintage Sampler, Cassette, VHS, MPC 60, CDJ Brake, Corrupted (each blends bit reduction, sample-rate reduction, low-pass coloration, and noise).
- **MODE** â€” Tape, Vinyl, Power Loss, Melt, Drunk Motor, Gravity, Reverse Brake. Click to change the motor only. Shift-click to load both matching curves.
- **STOP** â€” click once to brake, again to restart. Inertia smooths the rate, Friction shapes synced stops and scales free timing, Torque affects the restart.
- **IN and OUT** â€” independent peak meters per channel. A single centred lane appears on a mono bus.
- **MIX** â€” blends the processed signal with the original input. The output trim follows the blend.

## Factory presets

The PRESET menu groups 52 sounds in seven banks. Init / Clean restores the
default parameters and linear curves. Save As creates your own XML copy.

| Bank | Sounds | Try |
| --- | ---: | --- |
| Originals | 4 | Boss Fight Pause, Tape Meltdown |
| On the Grid | 8 | 1 Bar Two-Step dips twice before the stop |
| Cuts & Brakes | 8 | Backspin Bite goes briefly into reverse |
| Turntables | 8 | Bent Spindle adds a slow pitch cycle |
| Tape Room | 8 | Walkman Jog combines wow and a faster wobble |
| Sampler Damage | 8 | 8-Bit Downshift drops speed in steps |
| Live Loops (auto capture) | 8 | 3/4 Polymeter repeats three beats against four |

Only Live Loops arms a pad on selection. Capture starts on the next beat
when host transport and position are available, or immediately otherwise.
Click the lit pad to release. STOP remains a manual latch throughout.
Synced divisions use 4/4. The brake ends on the selected duration regardless
of Friction. Without host tempo, playback uses 120 BPM. X-PAD follows the
host tempo independently of the STOP sync switch.

## Release notifications

While an editor is visible the plugin checks GitHub Releases in the background.
It compares stable tags such as `v1.1.0` numerically with the CMake project
version. A newer release offers **View release** and **Later**. Opening the page
is optional. The plugin never downloads or installs a replacement binary.
Open instances share a check. A successful check has a 24-hour cooldown in
the current host process. Failed checks are silent and retry after an hour.

The default build reads public releases over HTTPS on Windows and macOS.
No account or token is needed. An optional private Windows build can use
`-DTAPESTOP9000_PRIVATE_RELEASES=ON` and the signed-in GitHub CLI in Program
Files instead. No access token is bundled.

## Asset note

The header and PEPPY signature are embedded SVG paths. JUCE draws the panel,
legends and controls at the editor size.

## Curve editor controls

- **Left-click + drag an internal node** â€” move it; semantic endpoints stay fixed
- **Left-click + drag the small mid-segment dot** â€” bias the segment between concave / linear / convex
- **Right-click on empty space** â€” insert a new node
- **Double-click on empty space** â€” insert a new node
- **Right-click or double-click a non-anchor node** â€” delete it

## Presets and automation

Save, Save As and Delete manage user presets under
`%APPDATA%/PEPPY/TapeStop9000/Presets/`. Presets saved by earlier versions under
`%APPDATA%/BadAssAudio/` are copied over automatically on first launch. Factory names are reserved.
Input gain, Output gain, Random, Rebound and the START trigger are available
to the host. Direction replaces the old Reverse switch for automation.

## Licence

Free to use, also in commercial productions. The source code is not public. See [LICENSE](LICENSE). Built with JUCE.
