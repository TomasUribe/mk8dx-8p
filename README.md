# mk8dx-8p

[![Latest release](https://img.shields.io/github/v/release/TomasUribe/mk8dx-8p)](https://github.com/TomasUribe/mk8dx-8p/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/TomasUribe/mk8dx-8p/total)](https://github.com/TomasUribe/mk8dx-8p/releases)
[![Buy Me a Coffee](https://img.shields.io/badge/support-buy%20me%20a%20coffee-ffdd00?logo=buymeacoffee&logoColor=black)](https://www.buymeacoffee.com/papux200)

**Play Mario Kart 8 Deluxe with 5 to 8 players in split screen, on an original Nintendo Switch.**

Nintendo's free update gives 8-player split screen only to the Switch 2. This
mod brings it to Switch consoles running Atmosphère custom firmware.

<p align="center">
  <img src="docs/media/race-8p.jpg" width="90%" alt="Eight players racing in split screen, two rows of four views">
</p>

<p align="center">
  <a href="https://youtu.be/kHIL3J42LIY"><img src="docs/media/showcase-preview.webp" width="60%" alt="Animated preview of the showcase video"></a><br>
  <sub><a href="https://youtu.be/kHIL3J42LIY">Watch the showcase on YouTube (1 minute, with sound)</a></sub>
</p>

## Features

- **5, 6, 7 or 8 players**, picked in the normal Multiplayer menu.
- **A real view for everyone**, with their own items, coins, laps and position.
- **Everyone picks at once**: character, colour, kart, wheels and glider.
- **VS Race, Grand Prix and Balloon Battle.**
- **Anyone can pause** and switch their own smart steering, tilt controls and auto-accelerate.
- **Laid out like the Switch 2 version**, down to the player colours.

## Screenshots

| ![The Multiplayer menu with 8 players selected](docs/media/menu.jpg)<br>**Pick up to 8 players** | ![Eight players choosing characters and colours](docs/media/characters.jpg)<br>**Characters and colours** |
|:---:|:---:|
| ![Eight players choosing kart parts](docs/media/karts.jpg)<br>**Karts, wheels and gliders** | ![An 8-player race with item boxes in the players' colours](docs/media/items.jpg)<br>**Items for everyone** |
| ![Balloon Battle with eight players](docs/media/battle.jpg)<br>**Balloon Battle** | ![The pause menu with assist settings for all eight players](docs/media/pause.jpg)<br>**Anyone can pause** |
| ![A 5-player race with a spare view on the leader](docs/media/race-5p.jpg)<br>**5 players: the spare view follows the leader** | ![A 6-player race](docs/media/race-6p.jpg)<br>**6 players: larger views** |

<p align="center"><sub>Screenshots and video were recorded in the Eden emulator, with the karts driving themselves.</sub></p>

## What you need

- A Switch running [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere/releases)
- Your own copy of the game, with the **v23 update** (`v1507328`). With any other version the mod does nothing.
- A controller for each player

## Quick start

1. **Back up your save**, and **stay offline**: playing online with a modified game can get your console banned.
2. Download the zip from the **[latest release](https://github.com/TomasUribe/mk8dx-8p/releases/latest)** and
   unzip it onto the root of the SD card.
3. Start the game, choose **Multiplayer** and pick 5 to 8 players.

## Turn it on and off

<p align="center">
  <img src="docs/media/app.jpg" width="70%" alt="The app: a large on/off switch beside a TV with eight split-screen views">
</p>

Open **MK8DX 8 Players** in the homebrew menu and press **A**. With the mod off, the game starts unmodified.
**Y** switches 60 fps on for games with 3 or more players. It may need an overclocked console, so it is off by default.
If the game is open, close it and start it again.

Press **X** in the app to look for a newer version and install it. The app goes online only when you press X, and it keeps your settings.

To remove the mod, delete the `exefs` folder's `subsdk9` and `main.npdm` (with `.off` at the end if the mod is off) in
`atmosphere/contents/0100152000022000/`, and `switch/mk8dx-8p.nro`.

## Good to know

- **Tested on a real Switch.** The mod in 0.12.0 passed its whole automatic test on a console: races with 2 to 8 players,
  a battle, pausing, results and the next race. The on/off app has only been tested in the emulator so far, and nobody has played
  with eight real controllers yet. The assist button fix in 0.12.1 has only been tested in the emulator.
- **Races run at full speed**, at about 60 frames per second. Measured on that Switch, docked:

  | players | 5 | 6 | 7 | 8 |
  |---|:---:|:---:|:---:|:---:|
  | frames per second | 60 | 60 | 59 | 57–60 |

  One of the 8-player races dipped to 46 for a moment. The race keeps its speed when that happens.
- **Miis:** players 5-8 can only use the console user's own Mii.
- **Something wrong?** [Open an issue](https://github.com/TomasUribe/mk8dx-8p/issues) and attach `mk8dx-8p/log.txt` from the SD card.

## More

- [Settings, building from source and how it works](docs/DETAILS.md)
- [Testing, also without eight controllers](docs/TESTING.md)
- [What is proven and what is not](docs/PROTOTYPE.md)

## Support

If you like the project and want to support it, you can
[buy me a coffee](https://www.buymeacoffee.com/papux200). Thank you!

[!["Buy Me A Coffee"](https://www.buymeacoffee.com/assets/img/custom_images/orange_img.png)](https://www.buymeacoffee.com/papux200)

## Licence

GPL-2.0, built on [exlaunch](https://github.com/shadowninja108/exlaunch). This repo contains no game code, assets or keys.
Unofficial fan project, not affiliated with or endorsed by Nintendo.
