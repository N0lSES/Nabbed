# Nabbed

A desktop recorder for Windows that remembers. Save the good bit after it's happened. One small program, nothing to install, no account, and free.

![The main window](assets/Nabbed.png)

- **Saves what just happened.** It holds on to the last 15 seconds to 5 minutes. Press **Alt + F9** and it's a clip. Press it twice for the last 2 minutes
- **Records** with **Alt + F10**, and pauses. If the PC crashes, the recording is still there
- **Laid out like OBS:** scenes, sources, a mixer and a live picture. Add a screen, a window, a game, a camera, a picture, words, or the song that's playing. Drag them around, drag an edge to crop, lock what should stay put
- **Every sound apart,** so you can turn one down later: the desktop, voice chat, music and your mic
- **Trims:** cut the ends, make it tall for a phone, fit it into 10 MB, copy, paste
- **Everything stays on your computer**

## Get it

1. Download `Nabbed.exe` from the [newest release](https://github.com/N0lSES/Nabbed/releases/latest) and open it. Keep it wherever you like. (Windows may warn about a program it hasn't seen: **More info → Run anyway**.)
2. It asks whether to hold on to the last 30 seconds, then sits by the clock.
3. When something's worth keeping, press **Alt + F9**. It's in **Your clips**, and in `Videos\Nabbit\Nabbed`.

If you have [Nabbit](https://github.com/N0lSES/Nabbit), its Apps page installs Nabbed and keeps it up to date.

## Shortcuts

| Press | |
|---|---|
| **Alt + F9** | Save the last while. Twice: the last 2 minutes |
| **Alt + F10** | Start and stop recording |
| **Alt + F11** | Mark a moment, to find it on the timeline later |
| **Alt + N** | A small menu over whatever you're in |

They can all be changed in Settings, and there are more there: pause, the next scene, and muting the mic. NVIDIA's and AMD's own recorders use some of the same ones.

## Trimming

![Trimming a clip](assets/trim.png)

Drag the red ends. Pick a shape and a size, turn sounds up or down, then copy it, save it, or send it to a friend through Nabbit. The original stays as it was.

## Sound

Each clip has everything mixed together first, which is what players and Discord play, and then each of these on its own:

- **Desktop:** everything that isn't one of the others, games and browsers included
- **Voice chat:** Discord, TeamSpeak, Zoom and the like
- **Music:** Nabbit, Spotify and the like
- **Mic:** you. Mute it in the window if you'd rather not be in it

## Good to know

- **Frames missed while you play?** The bottom line in the window counts them. A game that takes all of the graphics card leaves too little for recording: limit its frame rate a little, or pick 720p or 30 fps in Settings.
- **For the heaviest games,** run Nabbed as administrator and turn off **Hardware-accelerated GPU scheduling** in Windows' graphics settings, then restart. Nabbed then gets its turn on the graphics card before the game does.
- **Which smoothness?** 60 for games that run at about 60 fps. **As the screen** for games that run faster and keep up with your screen.
- It asks Windows what a game looks like and never touches the game. A few older ones in exclusive full screen can't be seen that way: set those to borderless.
- If a game runs as administrator, Windows hides the shortcuts from Nabbed unless it does too.
- Hearing programs apart needs Windows 10 version 2004 or newer. Before that, everything the PC plays is on one track.
- Colours can look washed out if your screen is in HDR.

## Building it

Visual Studio 2022 and CMake:

```
cmake -B build -A x64
cmake --build build --config Release
```

## License

GPL-3.0. Nabbed is its own program, built with a lot learned from [OBS Studio](https://github.com/obsproject/obs-studio). What it's made with is in [NOTICES.md](NOTICES.md).
