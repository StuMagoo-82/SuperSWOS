# SuperSWOS

**A career mode expansion of [OpenSWOS](https://github.com/benbaker76/OpenSWOS), by Stu Magoo Games.**

SuperSWOS keeps *Sensible World of Soccer* playing the way it always has, and gives its career mode a
world that keeps moving: players age, youngsters come through, and clubs buy and sell sensibly. It
works in SWOS 96/97, World 2026-27 and Europe 1984-85, and in ICONS, a world of every club's best-ever squad.

It is an unofficial, free, open source fan project.

## What you need

- Windows 10 or 11
- Your own copy of *Sensible World of Soccer 96/97* (the
  [GOG version](https://www.gog.com/en/game/sensible_world_of_soccer_9697) is the easiest)
- [OpenSWOS](https://baker76.itch.io/openswos), with OpenSWOS Setup run once. The extra worlds are
  added there too.

No original game files are included here, and no world files.

## Installing

1. Download the SuperSWOS zip from **Releases**, right-click it and choose **Extract All**.
2. Open the new folder and double-click **Install SuperSWOS**.
3. Start the game from the **SuperSWOS Open** shortcut on your desktop.

It installs in a folder of its own with its own saves and settings. Your OpenSWOS is not changed.

## What it adds

- **ICONS:** a world where every club has its best squad of all time, and more of its great players come up through the youth team
- Three looks to switch between in OPTIONS: ORIGINAL, SUPER (the TV style) and HD
- An autosave after every match of a career, and saves that show their club, world, season and date
- Players who age, improve, decline and retire. Young ones have to play to get better.
- A youth team at every club
- Computer clubs that strengthen their weakest positions, at home and abroad
- Loans both ways, world transfers, and a player search with filters and a shortlist
- Club money that makes sense for big and small clubs
- News, injuries, bans and the chairman's view
- Honours: every trophy you have won and when, the clubs you have managed and your records
- World 2026-27: transfer windows, a world ranking, and qualifying for every confederation
- Europe 1984-85: an optional Iron Curtain transfer rule
- Edit World: your own names, kits, skin and hair for the world's teams and players, in every new game
- Eleven new shirt designs, and kits that stay yours in a career
- Computer teams that bring on a substitute for an injured player
- Living Crowd: the fans get up as an attack builds and leap when their team scores
- Start a career with a club or a national team
- Screen FX: scan lines, an old TV, a curved TV or black and white
- HD Sprites: the players, the ball, the crowd and the ground in finer detail, with sharp menus and TV graphics to match
- Pitch Invasion: win the title, a cup final or promotion and your fans run on to the pitch
- Angry Fans: boos and rubbish after a home defeat when the board has warned you, and a protest when your job is on the line
- Derby Days: over 300 real rivalries with flares, coloured smoke and a louder crowd
- Big Matches: a screen before each match with form, league places and what is at stake, and a trophy lift when you win one, in careers and in any other cup
- Pitches with a look of their own that wear through the season, and weather: snow, storms, rain and fog
- Night matches under the floodlights
- TV-style scoreboard and menus in the clubs' colours

Nearly every part is a mod, and can be turned off under **OPTIONS, MODS**. The
[mods guide](packaging/superswos/MODS%20GUIDE.txt) says what each one does and lists its settings. It is in every
computer download too.

## Linux, Steam Deck, Mac and Android

The **Releases** page also has test versions for Linux (Steam Deck too), the Mac and Android. They are the same game, but
have had much less testing than the Windows one. The Linux and Mac ones have their own read me. If you try one, please open an issue
and say how it went, good or bad.

### Android (test version)

You need Android 8 or newer on a 64-bit phone or tablet, and a Windows, Mac or Linux computer with OpenSWOS already set up,
once, to copy the game files from.

1. Download the `.apk` on the phone or tablet and open it. Allow the install if Android asks.
2. On the computer, open **OpenSWOS Setup**, choose **phone** and leave that screen open. Both must be on the same Wi-Fi.
   Don't use its QR code: that is for OpenSWOS's own app.
3. Start SuperSWOS on the phone or tablet and tap **Copy from my computer**.

If that doesn't work, connect it by USB and copy your `assets` folder into
`Android/data/com.stumagoogames.superswos/files`.

In the menus, tap a button to choose it. In a match there is a stick and a fire button on the screen.

**Don't uninstall it to update.** Install the new version over the old one: uninstalling deletes your saves and the game files.

## Found a bug?

Open an issue **here**, not on OpenSWOS. Say what you did and what happened, and attach
`SuperSWOS.log` from `Documents\SWOS`. If the game closed by itself, attach `SuperSWOS crash.log` too. Your save helps as well.

## Building

As OpenSWOS: see [docs/BUILDING.md](docs/BUILDING.md), and get the submodules first
(`git submodule update --init --recursive`). The Windows download is made with
`mingw/cross-build.sh NETPLAY=0 SWOS_TEST_RULES=0`.

This repository is the OpenSWOS source at commit `81e57b12` with the SuperSWOS changes on top. The
main ones are `src/living_career.c` (career mode), `src/internationals.c` (national teams),
`src/kit_patterns.c` (shirts), `src/mod_derby.c` (derbies), `src/mod_crowd.c` (the crowd), `src/mod_invasion.c` (the fans on the pitch) and their folders in `bin/mods`.
OpenSWOS's own read me is [README-OpenSWOS.md](README-OpenSWOS.md).

## Credits

- SuperSWOS: Stu Magoo Games, with programming help from Claude (Anthropic)
- Logo and menu backgrounds: Stu Magoo Games, made with ChatGPT
- Built on OpenSWOS by benbaker76 and its contributors
- 2026-27 player ages: OpenSWOS Career+ by benefactorr
- 96/97 and 1984-85 birth dates: Reep
- Polish squads: names from sport.tvp.pl and flashscore.pl; skills are our estimates

Not connected to Sensible Software, the owners of SWOS, or the OpenSWOS team.

## Licence

GNU General Public License, version 3 or later: see [LICENSE](LICENSE).
