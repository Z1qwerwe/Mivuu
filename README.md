<p align="center"><img src="docs/logo.png" width="420" alt="Mivuu"></p>

A custom launcher for modded Old and New Nintendo 3DS consoles (Luma3DS) that takes the place of the HOME Menu.
Made by Z1qwer.

| HOME screen | Menu | Quick menu |
|---|---|---|
| ![HOME screen with tiles and widgets](docs/home.png) | ![Tile menu](docs/menu.png) | ![Quick menu](docs/quick-menu.png) |

## Features

- Tiles you can move, folders, and widgets for clock, music and Juxt posts (drawings included)
- Music player for your own albums, keeps playing with the lid closed when headphones are plugged in
- Notuu: write and draw notes and pin them to the HOME screen
- Textuu: edit text files on the SD card with its own on-screen keyboard
- Carduu: collect player cards from around the world (optional)
- Pulsuu: see what the 3DS world is playing (optional)
- Covers, backgrounds and logos from SteamGridDB, also animated
- Autostart, and the HOME Button leads from a game back to Mivuu (by restarting, **unsaved progress is lost**)
- Friend list that shows whether you are on Nintendo or Pretendo servers
- Your real Mii, playtime, year in review, achievements
- Discord channels with your own account, through Discord's official sign-in
- Light and dark mode, themes, English, German and French
- Tells you about new versions and installs them from GitHub when you say so

## Installing

You need a 3DS with Luma3DS (13.5 or newer for autostart).

1. Download `Mivuu-SD.zip` from the [latest release](https://github.com/Z1qwerwe/Mivuu/releases/latest) and copy the `3ds` folder from it to your SD card.
2. Start Mivuu from the Homebrew Launcher. The setup does the rest.

Full guide: [English](README-English.txt) · [Deutsch](README.txt) · [Français](README-Francais.txt)

## Server

Carduu and Pulsuu talk to a small Cloudflare Worker, the code is in [`server`](server). Joining is optional and can be undone in Mivuu, which deletes everything stored about you.

[![Deploy to Cloudflare](https://deploy.workers.cloudflare.com/button)](https://deploy.workers.cloudflare.com/?url=https://github.com/Z1qwerwe/Mivuu/tree/main/server)

To use your own copy, put its address into `3ds/Mivuu/cloud.txt` on the SD card.

## Credits

[libctru, citro2d, citro3d](https://github.com/devkitPro) · [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) ·
[libwebp](source/webp/LICENSE.txt) · [dr_libs](https://github.com/mackron/dr_libs) · [stb](https://github.com/nothings/stb) ·
[Nunito](assets/Nunito-LICENSE.txt)

Not affiliated with Nintendo, Pretendo, Discord or SteamGridDB.
