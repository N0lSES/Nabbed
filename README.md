<p align="center"><img src="assets/icon.png" width="128" alt=""></p>
<h1 align="center">Nabbed</h1>
<p align="center">A desktop recorder that remembers. Save the good bit after it's happened.</p>

Nabbed records your desktop, laid out like OBS: scenes, sources, a mixer and a live picture. It also holds on to the last while all by itself. Something's worth keeping, you press **Alt + F9**, and it's a clip. Press it twice for the last 2 minutes.

- **The last 15 seconds to 5 minutes**, saved with one press. Nothing is written to the disk until then.
- **Record** with Alt + F10, and pause when you like. If the PC crashes, the recording is still there.
- **Scenes and sources**: a screen, a window, a game, a camera, a picture, words, or the song that's playing. Drag them around, drag an edge to crop, lock what should stay put.
- **Every sound apart**, on a track of its own:
  - **Desktop**: everything that isn't one of the others, games and browsers included.
  - **Voice chat**: Discord, TeamSpeak, Zoom and the like.
  - **Music**: Nabbit, Spotify and the like.
  - **Mic**: you.
- **Trim it**: cut the ends, make it tall for a phone, fit it into 10 MB, copy, paste.
- **For games too**: it can follow whichever game you're in, sort clips by game, and show a small menu over it with Alt + N. Alt + F11 marks a moment to find later.
- **Sends to friends** through [Nabbit](https://github.com/N0lSES/Nabbit), if you have it.

Everything stays on your computer. There's no account, and nothing is uploaded.

## Good to know

- It asks Windows what the game looks like and never touches the game itself. A few older games in exclusive full screen can't be seen that way: set those to borderless.
- If a game runs as administrator, Windows hides the shortcuts from Nabbed unless it does too.
- Hearing programs apart needs Windows 10 version 2004 or newer. Before that, everything the PC plays is on one track.
- NVIDIA's and AMD's own recorders use some of the same shortcuts. All of them can be changed in Settings.

## Building it

Windows, Visual Studio 2022 and CMake:

```
cmake -B build -A x64
cmake --build build --config Release
```

## License

GPL-3.0. Built with a lot learned from [OBS Studio](https://github.com/obsproject/obs-studio); see [NOTICES.md](NOTICES.md).
