# Changelog

## 0.3.0

A plainer look that's easier to read.

- Ordinary flat gray buttons, and Windows' own font everywhere.
- No more grainy background, and nothing in the window moves by itself: no points and lines at the mouse, no light under it, still titles.
- Grays are plain gray now, without the warm tint, and colors are full strength: the sound meters go from gray to yellow to red, and a pure red square means it's recording.
- The menu over your game and its notes match.
- In a small window all four sounds fit again.

## 0.2.1

- Fixed: the new look came out half finished: another font, no moving titles or background, and a main button you couldn't read.

## 0.2.0

A new look, the same one as Nabbit's.

- Dark and black and white, with a pixel font that's easy to read, moving titles and a grainy background. Color comes from your clips.
- New buttons, sliders, checkboxes and lists.
- The menu over your game and its notes match.
- Everything is where it was, and recording works the same.

## 0.1.8

Recordings are a lot smoother, above all next to heavy games.

**Smoother**

- Every frame is recorded when it's shown, with the time it was shown. Before, Nabbed took pictures by its own clock, which skipped some frames and doubled others.
- **As the screen**, a new choice under Smoothness, records every frame your screen shows, up to 240 a second. Settings tells you when the number you've picked doesn't divide evenly into your screen's.
- A game that runs a little faster than the recording, 62 fps at 60 say, no longer loses a frame now and then.
- Moving the mouse no longer adds extra frames.

**Next to heavy games**

- Your screen, and games that fill it, are captured in a quicker way, the one OBS uses for screens.
- Run as administrator, and with Windows' hardware-accelerated GPU scheduling off, Nabbed gets its turn on the graphics card before the game does.
- A game that takes the whole graphics card while it loads can still freeze the recording for a moment, but no longer splits it in two or empties the replay.
- The picture in Nabbed's own window never holds up the recording, and isn't drawn while a game covers it.
- Less work for the graphics card and the processor.

**And**

- If the window goes blank, it notices and draws itself again.
- Opening a newer Nabbed closes the older one that's still running. Before, you got the old one back.
- The log lists the stutters in a recording: when, how long, and what held it up.

## 0.1.1

For games that take everything the graphics card has.

- On NVIDIA cards, Nabbed now talks to the card's encoder directly, the way OBS does, and keeps up to 12 pictures on the go. Before, it was one at a time, so a heavy game could make it skip frames. If the card or its driver won't have it, it records the way it did before.
- It asks for its turn on the card the way OBS does, so a game can't push it to the back of the line.
- What it needs on the card stays there when a game fills up the card's memory.

## 0.1.0

The first one.

- Holds on to the last 15 seconds to 5 minutes of whatever you're doing. Alt + F9 saves it, and pressing it twice saves the last 2 minutes.
- Records, with Alt + F10, and pauses. A crash or a power cut costs a couple of seconds, not the recording.
- Scenes and sources: a screen, a window, a game, a camera, a picture, words, and the song that's playing. Drag them around the live picture, drag an edge to crop, lock the ones that should stay. Scenes fade into each other.
- Desktop, voice chat, microphone and music each on a track of their own, with their own volume. Desktop is everything that isn't one of the others.
- A small menu over the game (Alt + N), and Alt + F11 to mark a moment.
- Your clips by game, with stars, joining and a limit on the space they take.
- Trimming, tall and square clips, and fitting into 10 MB or any size you like.
