# Changelog

## 0.1.8

What's recorded moves like the game did, and it keeps up with games that take everything the graphics card has.

- Every frame a game or a screen shows is recorded when it comes, with the exact time it was shown. Before, Nabbed took a picture 60 times a second by its own clock, which skipped some frames and doubled others. From a screen that's faster than what's recorded, it takes as many a second as you asked for.
- Smoothness has a new choice, As the screen. It records every picture your screen shows, up to 240 a second, and is the smoothest there is. Settings says so when what you've picked doesn't go into your screen evenly.
- Times are evened out to the pace of the screen, as Windows gives them a millisecond or so off.
- Recording fewer pictures than the screen shows no longer keeps a processor core busy.
- A game that takes the whole graphics card while it loads no longer makes the encoder start over, which lost more than the wait did and split a recording in two.
- A game that shows only a little more than what's recorded, 62 a second at 60 say, is recorded whole. Before, one was left out now and then, which looked like a stutter.
- Moving the mouse no longer adds extra pictures to a recording.
- The picture in Nabbed's own window is drawn on the side, and never holds up the recording.
- Run as administrator, and with Windows' hardware-accelerated GPU scheduling off, Nabbed gets its turn on the graphics card before the game does, as OBS does.
- A screen, and a game that fills one, is read straight off the screen, as OBS does. Before, Windows was asked to put a picture together for it, and next to a heavy game that came late.
- When the card has more to do than it can, only new pictures are sent to be recorded, so copies of the same one don't take up the room. They count as missed.
- The replay stays when the encoder has to start again. Before, it was emptied.
- However few pictures get through, there's still one a second that a clip can start from.
- What's recorded is most often one game or one screen, and that goes straight to the encoder now, with less work for the card.
- The log says how long each step takes, and how full and how busy the graphics card is.
- If Nabbed's window goes blank, which can happen after a game has kept the graphics card to itself, it notices and draws itself again.
- Opening a newer Nabbed closes the older one that started with Windows, and takes its place. Before, the old one simply stayed.
- It always records the newest picture. A game faster than 60 fps could fill up the queue, and Nabbed got pictures that were already old.
- Drawing no longer waits for anything slow: looking for games, starting to capture a window, packing the sound, or saving a clip.
- The picture in Nabbed's window isn't drawn while a game covers it.
- The log lists the stutters in a recording: when, how long, and what held it up.
- The log says how many new pictures a second the game really gave, so stutter can be traced.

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
