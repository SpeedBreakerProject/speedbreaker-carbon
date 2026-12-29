# Changelog

What changed in each SpeedBreaker: Carbon release, newest first. Each release's notes on GitHub
start from its entry here, and the game shows the entry once, the first time a new version starts
(offline: it's built into the game).

## v0.1.5

### What's new

- **Cops in Quick Race** (pull request #13 by HungryManticore): Quick Race > Quick Race Options
  has a Cops row for city races such as Circuit, Sprint and Speedtrap. On puts the police in the
  race. The original game has all of this, but never showed the row. Off by default, and not in
  split screen or with Tracking Mode on Ranked. On Circuit it takes the place of Tracking Mode,
  which stays on Unranked there.
- **Motion Blur Off** (GitHub issue #9, asked for by Igor4276): Settings > Graphics > Motion
  Blur has Original, the default, and Off. Off removes the game's screen-wide blur at speed and
  keeps the rest of the picture.
- **Sharper menus, HUD and movies**: above 1x Internal Resolution, the text, icons and panels
  are enlarged with a sharper filter instead of a blur, and so are the game's 720p movies.
  Settings > Graphics > Sharper UI and Movie Upscaling turn it off.
- **The first race after installing or updating starts with whole pictures**: until now parts of
  them were missing for its first seconds. The game now waits until its shaders are built, once:
  2 to 3 seconds on an M1 Pro Mac, 3 to 4 on a laptop with Intel graphics.
- **Faster on Intel's built-in graphics, with the same picture**: about 6% more frames on a
  laptop with UHD 620 graphics (Windows).
- **Internal Resolution 0.75x**: a step below 1x, for slow graphics chips. The picture is a
  little softer. On a laptop with Intel UHD 620 graphics, a race's start runs at 45 fps instead
  of 38.
- **Less work for the CPU** on Macs, iPhones, iPads, the Steam Deck and the Steam Machine (from
  Simonxdd's work on Most Wanted): the game sleeps while it waits, instead of checking again and
  again. On an M1 Pro Mac at 2x, a race's start takes 87% of one CPU core instead of 114%.
- **Hide Xbox Live Entries** (GitHub issue #14, asked for by osricen): Settings > Fixes, off by
  default. On, the menus leave out what needs Xbox Live, which isn't available here: Quick Match
  and Custom Match; in Quick Race, the online race types Pursuit Tag and Pursuit Knockout and
  the Xbox Live game mode; the leaderboard and Xbox Live player stats in Statistics; the
  marketplace in the car shop; Xbox Live in Options; and the buttons for it in My Cars,
  Challenge Series, Reward Cards and Photo Mode.
- **No more "Cannot connect to Xbox Live!" at the start** (GitHub issue #14, asked for by
  osricen): for a new player, or without a saved alias, the game tried to sign in to Xbox Live
  as the main menu opened. It no longer does that by itself.
- **Player 1 follows the controller you last pressed**, with no setting needed. In split screen,
  player 1 keeps the controller used before it began.
- **Check for Updates** works on Windows too, and can look by itself: Settings > Advanced >
  Check for Updates at Startup, off by default.
- The reflections on the cars are drawn with four samples a pixel, as the game asks for. Their
  edges are a little smoother. Not on Intel's built-in graphics, where they would cost up to 10%
  of the speed.
- 7.1 Speakers (Settings > Audio, off by default): the surround channels play on both pairs of a
  7.1 speaker system.
- Settings > Graphics: Internal Resolution is now the first row, and a one-time note says how to
  open the settings, until you've opened them yourself (both from GitHub issue #14).

### Fixes

- **A crash in pursuits** (GitHub issue #12, reported by sharezaboi): when your pursuit ended
  while the police were still chasing another driver, and you were standing still or nearly so,
  for example in a hiding spot, the game could crash.
- **The sound on Windows with stereo speakers or headphones** (GitHub issue #15, reported by
  osricen): the game played about 10 dB quieter than it should. SpeedBreaker now mixes its 5.1
  sound down itself, at the game's own level, with a limiter that keeps the loudest moments from
  distorting. If you turned the Windows volume up for SpeedBreaker: Carbon, you can turn it back
  down.
- **The mini-map's roads meet**: where two pieces of the mini-map join, roads jumped by a pixel
  or more.
- **The maps on 16:10 and 4:3 screens** (a Steam Deck, many Macs): a strip of the map showed
  above and below the black bars. The bars now reach the screen's edges.
- Mac: Cmd+, opens and closes the settings. One press did both at once, so nothing seemed to
  happen.
- Mac: the wired Redgear Pro controller works (reported by safwanchapz2025-hub for Most Wanted,
  its GitHub issue #123). It was listed, but nothing it sent arrived.
- A game copy set up by hand with files missing or cut short is no longer started, where it
  crashed: the game says so and the log names the files.
- When the graphics driver stops answering, the game closes within a few seconds and writes a
  crash report.
- SteamOS: the launcher deletes the libraries an update left in `lib/`, and says so if the
  system is too old for the download.
- Steam Frame: faster drawing (the driver draws straight to memory).
- Windows: an install into a folder you choose puts a shortcut in it, and the installer's last
  page offers one for the desktop.
- RecompLauncher on Linux starts `speedbreaker.sh`.

## v0.1.4

### What's new

- **Controller remapping**: Settings > Controls > Controller has a row for each driving action,
  named as Carbon's own Options > Controls names them (Brake/Reverse, Handbrake, Change View, SMS,
  Activate Crew Member and the rest). Press A on a row, then the button you want for it; the action
  that had that button takes the row's old one. Start cancels, X puts a row back, and Reset to
  Default puts them all back to the game's Configuration 1. A change applies at once, even in a
  race, and the game's own controls screen shows your buttons. Steering stays on the left stick,
  the menus keep A and B, and the keyboard and a racing wheel keep the game's own bindings. It's
  the remapping of SpeedBreaker for Most Wanted v0.2.8, first asked for there (its GitHub
  issue #27), and builds on feelbadinc's work.

### Fixes

- Windows: the game no longer sometimes closes by itself as it starts, before its window
  appears. On our test laptop it happened in about 4 launches in 100, and v0.1.3 did it too.
- Steam Frame on SteamOS 0.5.11: the game crashed about 15 seconds after it started, right after
  the intro movie, and v0.1.3 does too. The graphics driver that came with that update fails on
  the way the game's shaders write the Xbox 360's multiply. On the Frame, SpeedBreaker now writes
  it another way, with the same picture. Other devices are unchanged.

## v0.1.3

### Fixes

- The game no longer crashes when it awards an achievement, such as at the end of the Challenge
  Series' first circuit (GitHub issue #7, thanks denysmalykhin for the report). Achievements
  aren't kept anywhere yet; the game just carries on.
- AMD Radeon on Windows: on AMD's own driver, pixel shaders now keep the Xbox 360's registers as
  separate variables, the fix SpeedBreaker for Most Wanted v0.2.2 made for its black verge grass
  (its issue #67). No Carbon picture is known to be wrong there; this keeps Carbon's shaders
  compiled the same way as Most Wanted's. Other GPUs and drivers run the same shaders as before.

## v0.1.2

### What's new

- **Two-player split screen** (Quick Race > Quick Race Options > Game Mode: Split Screen): the
  second controller now joins at "PLAYER 2 Please press START on second controller.", as in
  SpeedBreaker for Most Wanted. Before, the game only ever saw one controller and that screen
  waited forever (GitHub issue #5, thanks andrew-ch141).

### More about it

- The controller you use in the menus is player 1; the other one becomes player 2 when you press
  START on that screen. If player 2's controller is unplugged mid-race, the game pauses and says
  so until it's back. NFSMW_SPLIT_SCREEN=0 keeps one controller only, as in v0.1.1.

## v0.1.1

### What's new

- **HDR with Carbon's own highlights.** On a Mac with an HDR display, on SteamOS and the Steam
  Deck OLED with HDR on, and on Linux and Windows PCs whose system is in HDR (Settings > Display >
  HDR Output, off by default, with HDR Strength and HDR Paper White as in Most Wanted), Carbon's
  picture keeps the light its scene holds above white: tail lights, street lights, lit windows,
  nitrous flames and sparks glow brighter than white instead of the 360's clipped highlights,
  rolled off into the display's headroom. Large bright areas, such as tyre smoke and the sun's
  halo, are held to a soft glow instead of a flat blown-out blob, while small lights keep their
  full brightness. The rest of the picture, the HUD and the game seen through the settings
  overlay stay as in SDR. On a Mac, HDR Format chooses Auto, Extended Linear or HDR10 (PQ). With
  HDR off, nothing changes. Built on danielgpinheiro's HDR output for Most Wanted (GitHub pull
  request #38, and Carbon's #2).
- **A sharp rear-view mirror.** The mirror now renders at the Internal Resolution, like the rest
  of the scene, so above 1x it's as sharp as the road behind it instead of the 360's
  stair-stepped 320x240.

### More about it

- Each part of the screen adds at most a tenth of white above SDR (NFSMW_HDR_LOCAL_BUDGET=0 turns
  that local limit off), on top of the frame-average limiter that dims a mostly white frame.
  NFSMW_SCALE_MIRROR=0 keeps the mirror at 1x.
- A possible fix for black grass and ground on AMD Radeon RX 6000 cards under Windows (in Most
  Wanted, the distant grass on the roadside verges: GitHub issue #67): shaders that look up their
  lighting per pixel now read it another way, which other GPUs draw the same as before. It isn't
  confirmed by testers yet; if you still see black patches on an AMD card, please report them
  (NFSMW_CONST_REL_RING=0: the old read).

## v0.1.0

### What's new

- **Need for Speed: Carbon, native, for its 20th anniversary.** SpeedBreaker: Carbon runs the Xbox
  360 game recompiled for your computer, on SpeedBreaker's engine: a Mac with Apple silicon,
  SteamOS (Steam Deck, Steam Machine and other x86-64 Linux PCs) and the Steam Frame, as a big
  flat screen in the headset (not VR).
- **Windows (beta).** Windows 10 and 11 PCs (64-bit, with an AVX2 CPU) get SpeedBreaker: Carbon
  as a beta, on its own pre-release download. So far it has been tested on one laptop with Intel
  graphics.
- **iPhone and iPad (experimental).** SpeedBreaker Carbon is its own app, beside SpeedBreaker for
  Most Wanted: sideload the IPA or build it with Xcode. A controller or keyboard plays it. So far
  it has been tested on an iPhone 18 Pro Max.
- **Your own disc.** The first start installs the game from your copy of the USA Collector's
  Edition: a disc image (.iso) or the files extracted from one, checked file by file. Other
  editions aren't supported yet. No game data comes with SpeedBreaker: Carbon.
- **Any screen.** Fill Screen fills 16:10, 21:9 and taller screens without stretching, and renders
  the screen's own shape (a Steam Deck draws 1280x800). Internal Resolution renders above the
  360's 720p (Auto picks from the screen and the GPU), with anti-aliasing, sharpening and
  anisotropic filtering.
- **As on the 360.** A steady 60 fps, the movies paced as on the console, the nitrous light trails
  at the 360's length, and the 360's display gamma, so the game's own Brightness slider works.
- **Controllers and keyboard.** Xbox, PlayStation and other controllers with rumble, and a
  keyboard you can rebind. F1 (or Back + Start) opens the settings over the game; Quit Game is
  there too.
- **When something goes wrong**, Settings > Advanced > Save Bug Report puts the logs and a
  screenshot in one .zip for you to send. Check for Updates asks GitHub for a newer
  SpeedBreaker: Carbon, only when you press it.

### More about it

- Not in this first release: two-player split screen, Smooth Motion and the language choice of
  SpeedBreaker for Most Wanted. Carbon plays in its disc's language.
- Your saves and settings live in their own folder, apart from SpeedBreaker for Most Wanted's:
  both can be installed side by side.
