# Zoetrope

Zoetrope is a VST3 effect and standalone app for rhythmic glitch, gating and motion. Eight effects each follow a curve you draw, looping in time with the song. Twelve scenes hold a full setup of all eight, and you can switch them from the plugin, from automation, or by playing a key.

## The effects

| Lane | The curve moves | Knobs |
| --- | --- | --- |
| Stutter | how fast a grabbed slice repeats; the floor lets sound through | Slowest, Fastest, Gate; Snapped or Gliding |
| Time | how far back the playback head is: ramps slow down or reverse, steps repeat | Range, Fade, Wow |
| Filter | cutoff between Low and High | Low-pass, high-pass, band-pass, notch, comb; Resonance |
| Drive | distortion amount, with loudness kept roughly even | Soft, hard, fold, fuzz; Drive, Tone, Level |
| Crush | bit depth and sample rate | Bits, Rate, Jitter |
| Volume | loudness: gates, pumping, tremolo | Depth, Hold, Make-up |
| Pan | position, or width from mono to wide | Depth, Haas, Mono below |
| Space | how much is thrown into an echo or a room; the tail rings on | Echo, ping-pong, room; Time, Decay, Tone |

Every lane also has a rate (1/32 to 4 bars), a smoothing time, a frequency band it is limited to, and an amount, which is a host parameter. In each scene you can drag the lanes into a different order.

## Scenes and keys

- **Always on.** The selected scene plays all the time. Automate the Scene parameter to switch scenes.
- **Keys.** Sound passes through untouched until a key is held. C plays scene 1, C# scene 2, and so on up to B for scene 12, in any octave. In FL Studio, route a MIDI channel to the plugin's MIDI input port.
- **Start on** waits for the next 1/16, 1/8, 1/4 or bar before a key or scene change starts. **Restart** makes a key start every curve from its beginning.
- To hear a scene, hold its frame in the reel at the bottom.

There are three factory banks: Glitch reel, Motion and Transitions. Save and Load write `.zoetrope` files, which are plain JSON, to `Documents/Zoetrope`.

## Install

Run `dist\Zoetrope-Setup.exe`. It asks whether to install for all users or just you:

- **All users** (needs admin) puts the VST3 in `C:\Program Files\Common Files\VST3`, where FL Studio already looks.
- **Just me** puts it in `%LOCALAPPDATA%\Programs\Common\VST3`. Add that folder to FL Studio's plugin search paths.

The standalone app is optional. Then, in FL Studio, open Options > Manage plugins and click Find installed plugins. Uninstall from Windows Settings > Apps.

`scripts\make-installer.ps1` builds, tests and packages a new installer. It needs Inno Setup 6.6 or later, either installed or in the workspace's `..\.tools\innosetup7`. `installer\make-art.ps1` redraws the wizard art.

## Build and test

Windows needs Visual Studio 2022 Build Tools with the C++ workload. Run these from this folder:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1            # configure, build and run the tests
powershell -ExecutionPolicy Bypass -File scripts\install-vst3.ps1 -SystemWide
```

The first build downloads JUCE 9.0.2, unless the workspace's shared checkout at `..\build-ninja\_deps\juce-src` exists. `build-ninja\ZoetropeSnapshot_artefacts\Release\ZoetropeSnapshot.exe <folder>` draws the window to PNG files and checks the editor's mouse editing.

## Licence

Zoetrope's source code is under the [MIT license](LICENSE). It builds with JUCE under the AGPLv3, so the built plugin, app and installer are distributed under the [AGPLv3](installer/AGPL-3.0.txt). If you want to ship a closed-source build, you need your own [JUCE license](https://juce.com/get-juce/).

The fonts are Bricolage Grotesque, under the SIL Open Font License (`assets/fonts/OFL.txt`).

VST is a registered trademark of Steinberg Media Technologies GmbH.
