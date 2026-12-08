![Afterglow lettering beside a tilted pink ring with 48 tapered gold rays against a violet night sky](assets/readme/night.svg)

![v0.0.9 pre-release](assets/readme/version.svg) ![C++20](assets/readme/cpp.svg) ![Windows WASAPI](assets/readme/audio.svg)

> Lo, the ring hath eight and forty spokes, and the first beareth the mark of eight and forty hertz. By chance alone did number rhyme with note.

# Afterglow

Play a track with a kick and a hi-hat. The kick swells the pink rim. The hi-hat lifts a gold wedge farther around the circle. Each wedge reads a different part of the same 2,048-sample spectrum.

![Live Afterglow window with a gold wordmark, pink rim, active wedges and a centered track title](assets/readme/live-window.png)

*Live Windows playback at 3840 × 2160. The device line and part of the media title are masked for privacy.*

[Watch the 30-second Afterglow demo: Overmono’s “Windsor Drop”](https://youtu.be/ZUCrjNheuUU)

## Reading the ring

Afterglow listens to the default Windows multimedia playback endpoint through WASAPI loopback. Audio from players and browsers on that endpoint drives the display. The microphone stays out of the signal path. Changing the default output moves the listener to the new endpoint.

The 48 wedges divide the spectrum logarithmically. Each crown rounds or sharpens with its own band. Strong bass flexes the rim, sustained bass adds a gradual rebound, and bands near their peaks pull the ring slightly oval. The numbers inside show nominal band centers in hertz.

Each wedge has a curved base that meets the outside of the solid pink stroke. As the ring swells or tilts, the base follows its contour. Each base spans 80% of its angular lane, leaving a gap even where the lowest and highest bands meet.

Follow the labels past **15k** and you arrive back at **48**. Those frequencies sit at opposite ends of the spectrum but share an edge on the drawing. A moving label tugs the next by 75% per hop before the combined motion is bounded. Wrapping the indices keeps that elastic motion continuous across the seam.

The labels use their own clock. Their swell and rebound take 30% longer than before, which makes an accent easier to follow around the circle. The ring and wedges keep their original timing.

Above the stationary Hertz legend, Afterglow shows the title that a playing Windows media session publishes. It prefers the current player and can use a single unambiguous playing session. When playback pauses or no playing title is available, the line disappears. Long titles are trimmed to fit inside the rim.

The custom title bar pairs Newsreader Italic with Manrope. Double-click the wordmark to open this repository. Drag the space beside it to move the window, or double-click that space to maximize or restore.

## Build in Visual Studio

Install the Visual Studio Community 2026 Desktop development with C++ workload, Windows SDK and CMake tools. From a Developer PowerShell in the repository root:

```powershell
cmake -S . -B build-vs -G "Visual Studio 18 2026" -A x64
cmake --build build-vs --config Release
ctest --test-dir build-vs -C Release --output-on-failure
```

Open `build-vs/Afterglow.slnx`, select **Release | x64** and the **Afterglow** startup project, then press **Ctrl+F5** while audio is playing. Closing the window stops the listener. The optional `Afterglow.exe --probe probe.txt` writes capture statistics after three seconds.

## Inside the source

| File | What to look for |
| --- | --- |
| [main.cpp](main.cpp) | Start with the reading map. Follow a Windows audio packet through mono conversion to the shared band array and Direct2D paint. |
| [spectrum.h](spectrum.h) | Hann window, FFT and logarithmic band energies. |
| [ring_motion.h](ring_motion.h) | Bass envelopes, rebound and directional deformation. |
| [frequency_label.h](frequency_label.h) and [device_footer.h](device_footer.h) | Compact frequency text and the local machine-name display. |
| [now_playing.cpp](now_playing.cpp) and [now_playing.h](now_playing.h) | Background Windows media-session selection and title updates. |
| [now_playing_test.cpp](now_playing_test.cpp) | Selection, stale replies and single-line metadata fixtures. |
| [spectrum_test.cpp](spectrum_test.cpp) | Synthetic signal, motion and footer checks. |

## Development status

[v0.0.9](https://github.com/tejas-adg/Afterglow/releases/tag/v0.0.9) is the tagged source-only pre-release. Current main adds custom window controls, the now-playing title and slower frequency-label motion. The footer still displays v0.0.9. The spectrum, now-playing and wedge geometry tests pass in x64 Release on the development machine.

Before internet distribution, set up Azure Artifact Signing Basic and a verified Public Trust profile. Sign and timestamp the final Release executable, verify its signature, and test it with Smart App Control enabled.

## Next experiments

Compare waveform and spectrum response using the same synthetic signal. For future language ports, hold the FFT size, smoothing, render size and frame target fixed. Profile CPU use and frame timing on the same machine.
