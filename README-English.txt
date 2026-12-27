MIVUU - Version 4
Launcher for Old and New 3DS with Luma3DS            (Deutsch: README.txt)

INSTALLING
1. Copy the "3ds" folder from the ZIP to your SD card (overwrite an older version).
2. Open the Homebrew Launcher and start Mivuu. The first time, the setup starts.
3. If you see "No sound: DSP firmware missing": press L + D-Pad down + SELECT,
   "Miscellaneous options" > "Dump DSP firmware", then restart Mivuu.

CONTROLS
D-Pad / Circle Pad         select             A or tap twice            launch / open
X                          menu
L                          Discord chat       R                         friends
Hold and drag a tile       move it, drop it on a folder to put it inside
"+ New" top left           add a folder or widget
B                          leave a folder     START                     quick menu
SELECT                     search for a game

UPDATES
At startup Mivuu checks GitHub and briefly shows at the top when there is a new version. To get it: X > Settings, it is the
first entry, then "Update now". Mivuu downloads it, checks the file and restarts (with autostart the whole 3DS). Covers,
folders and settings stay. Nothing is downloaded without your OK.
Your version is shown at the very bottom of the settings. If it does not work, you can still update by hand.

LANGUAGE
German, English or French: at the very start of the setup, or later in X > Settings > "Language". Game names keep the language
set in the System Settings of your 3DS.

NINTENDO OR PRETENDO
At startup Mivuu briefly shows which servers you are on. The friend list (R) always belongs to that account: on Pretendo
you see your Pretendo friends, on Nintendo your Nintendo friends. Friends you added by hand appear in both.
Switch with Pretendo's app "Nimbus". The message shows the selected account, not whether the servers are up right now.

TILE SIZE
The two buttons at the top right of the touch screen: left for smaller, right for bigger (1 to 4 rows).
With 3 rows widgets show less, with 4 rows they keep their normal size.

ANIMATED COVERS, BACKGROUNDS AND LOGOS
X > "Change cover" (or background / logo), then tap "Animated" at the bottom or press START.
After A, Mivuu downloads the file in the background and converts it, progress is shown at the top. On an Old 3DS this
can take a few minutes for big files. Only the selected game moves, with up to 12 frames per second and at most
12 seconds. "Get all images" only uses static ones.

AUTOSTART AND HOME BUTTON
Needs Luma3DS 13.5 or newer. Older versions do not start Nintendo's HOME Menu in the background, so Mivuu opens again
instead of the game. Updating Luma (on a PC):
1. Open github.com/LumaTeam/Luma3DS/releases and download the ZIP of the latest version.
2. Copy ONLY the file boot.firm from it to the root of the SD card (replace).
3. On the first start Luma shows its settings menu because it resets them. Press START.
Then in Mivuu:
X > Settings > "Autostart and HOME Button" > Turn on, then restart the 3DS.
- Mivuu starts by itself when you turn on the 3DS.
- To update by hand, just replace the folder. Mivuu replaces boot.3dsx itself with the next game launch.
- If Mivuu fails to start twice in a row, it turns autostart off by itself.
- HOME in a game restarts the 3DS and so leads back to Mivuu. ANYTHING NOT SAVED IS LOST, so save in the game first.
  Never press HOME while the game is saving!
- If you still end up in Nintendo's HOME Menu: open Mivuu, X > Settings > "Autostart and HOME Button". A HOME code at the
  top shows where it got stuck.
- The screen goes black for a moment, as long as turning on the 3DS takes.
- This works for games started from Mivuu, from about 5 seconds after launch.
- HOME stays normal in games with their own Luma plugin (cheats), in DS games, and on the Old 3DS in big games that make
  the 3DS restart (for example Smash Bros.).
- In Mivuu itself HOME leads to the normal HOME Menu.
What Mivuu changes for this: it backs up your boot.3dsx as 3ds/Mivuu/boot-original.3dsx, puts itself in place as
boot.3dsx and changes autoboot_mode and plugin_loader_enabled in luma/config.ini.
"Turn off" undoes everything. The Homebrew Launcher can be reached with START.
If something does not start anymore: hold SELECT while turning on, set "Hbmenu autoboot" to Off in Luma's menu and
press START.

MUSIC PLAYER
Select the "Music" widget and tap it again: the whole screen turns into the player. B takes you back.
Your own music: make one folder per album in 3ds/Mivuu/music/ on the SD card, for example music/Undertale/.
- Plays mp3, ogg, flac and wav. Names, artist and cover come from the files.
- No cover? Put a picture named cover.png or cover.jpg into the folder.
- Mivuu reads everything the first time you open the player and remembers it in mivuu.txt. Big albums take a moment.
Buttons: A play, L / R previous and next song, START pause, Y shuffle, X repeat (album, one song, off).
Drag along the bar with the stylus to jump within a song.
With headphones plugged in your music keeps playing when you close the lid, with the screens off. That uses battery
because the 3DS stays awake: pause the music if you want it to sleep. Without headphones it sleeps as usual. Starting a game stops the music.
The small pause button on the widget turns the built-in music off. It stays off after a restart.
Each game can have its own hover sound, see YOUR OWN FILES.

NOTUU
Your notes, first icon in the dock. "Write" for text, "Draw" for pictures with the stylus.
- Y pins a note to the HOME screen as a tile, Y again makes it smaller, then removes it.
- X on a game > "Notes about it" shows only the notes for that game.
- While drawing: X eraser, Y undo, START clear, B saves and closes.

CHANGE THE TEXTS OF MIVUU (on a PC)
3ds/Mivuu/mivuu_textes.py is a small editor (Python 3.8 or newer, its window is in French) for all German, English and French
texts. It writes 3ds/Mivuu/lang.txt, which Mivuu reads when it starts. Delete that file to get the original texts back.

TEXTUU, THE TEXT EDITOR
Off at first. To turn it on: "+ New" at the top left > "Textuu". With the tile it is also in the quick menu (START).
Files: A open, Y new file, X delete (twice), SELECT rename, B back. It starts in 3ds/Mivuu/texts, "Parent folder" leads to the
rest of the SD card. Only text files (.txt, .ini, .cfg, .json, .md, .lua ...) can be renamed or deleted here.
In a text: the top screen shows it, the bottom screen is a keyboard in the layout of your language.
- D-Pad moves the cursor. Hold L + D-Pad: select. Hold R + D-Pad: start / end of line, page up / down.
- A new line, Y undo, X menu, START save, SELECT keyboard of the 3DS, B back.
- Shift twice quickly keeps capitals on. "#+=" symbols, "éàç" accents.
- An orange dot means unsaved changes. If Mivuu is closed from the HOME Menu they go to 3ds/Mivuu/texts/recovery.txt.
- Files up to 256 KB. Encoding (UTF-8 or Latin-1) and line ends (Windows or Unix) stay as they were.

CARDUU AND PULSUU
Second icon in the dock, also as widgets (X > "New folder / widget"). Mivuu shows once at the start what would be shared,
nothing is sent before you join. X on your own card shows Pulsuu.
- Carduu: your player card with Mii, name, country, playtime, achievements and your 3 most played games. While you are
  online you meet up to three other players a day and collect their cards. More hours give the card a different color.
- In the album: A flips a card, Y reports and removes it, X only removes it. New cards show a question mark at first.
- Pulsuu: how many players are online and what is being played on real 3DS consoles right now, as numbers without names.
- Pick a name that is not your real one. You can hide your country.
- The server stores your card, the game you last started from Mivuu, when you were last there and whose cards you got.
  "Leave" deletes all of it, and so do 60 days without a visit.

GAME CARD
The blue-violet tile shaped like a game card is the card slot. Insert a card and the game appears there. Take it out and
the slot is empty. Moving it, changing the cover and so on work as with any game. Removed it? X > "New folder / widget" >
"Game card" brings it back.

ACHIEVEMENTS IN GAMES
Mivuu shows them; unlocking and in-game pop-ups come from "3DS Achievements" (LiamTrader43, free).
So far for: Ocarina of Time 3D, Mario Kart 7 (with update 1.2) and New Super Mario Bros. 2.
1. Download 3DS-Achievements.zip: github.com/LiamTrader43/3ds-Achievements/releases/latest
   Copy everything from it to the root of the SD card, merge the folders.
2. In Mivuu: tap X > Settings > "Achievements in games", then restart the 3DS.
From then on Mivuu starts the module every time you turn on the 3DS.
- Next to the cover you see how many you have. X > "View achievements" shows all of them.
- In a game: a pop-up at the bottom when you unlock one. R + A + D-Pad left opens the list.
- Progress is stored on the SD card. It does not count on retroachievements.org, which has no 3DS games yet.
- "see README" when turning it on: /luma/sysmodules contains other files, or there are .firm files in /luma. The Luma
  switch applies to those too. If you know them: hold SELECT while turning on and enable "Enable loading external FIRMs
  and modules" yourself.
- If the 3DS does not start afterwards: hold SELECT and turn the same switch off again.

QUICK MENU (START)
Brightness, Wi-Fi, battery percentage, year in review, sort and search, Homebrew Launcher, HOME Menu.
When sorting, Mivuu remembers your own order, "My order" brings it back.

3D
With the 3D slider, background, cover and logo on the top screen get different depths.

ENTERING KEYS WITHOUT TYPING
In the setup choose "Paste on a PC or phone". The 3DS shows an address and a PIN. Open the address in a browser (same
Wi-Fi), paste the PIN and keys, send. The page only runs while the 3DS shows it. Only use it in your own Wi-Fi.

DISCORD WITH YOUR ACCOUNT (once, on a PC, about 10 minutes)
You sign in with your real account through Discord's official sign-in with a code. You never enter your password on the
3DS. Never enter your account token anywhere either, that can get you banned. Discord requires an app of your own:
1. Open discord.com/developers and create a team under "Teams".
2. "New Application": pick a name and choose your team. The name will appear on your messages.
3. In the app open "Discord Social SDK" > "Getting Started" on the left and submit the form.
4. "OAuth2" on the left: copy the client ID and client secret.
5. "Bot" on the left: "Reset Token" and copy the token. Mivuu only uses it to connect to the channel. The bot does not
   have to join any server, messages are sent with your account.
6. In Discord right-click the text channel > "Copy Link". You need the permissions "Manage Channels", "View Channel" and
   "Send Messages" there.
7. On the 3DS press L > "Paste on a PC or phone", fill in everything and send.
8. The 3DS shows a code. Open discord.com/activate, enter the code, confirm. Done.
More channels: in the chat X > "Add channel" (up to 8). Y removes a channel.
Discord does not offer direct messages, Discord friends or voice chat this way.
Sign out: X > Settings > "Sign out of Discord". Disconnect completely: in Discord under Settings > Authorized Apps.

STEAMGRIDDB
steamgriddb.com > Preferences > API > create a key. Then X > Settings > "Get all images".

YOUR MII AND FRIENDS
Mivuu shows the real image of your Mii. If your 3DS is connected to Pretendo, it gets the finished image from there.
Otherwise, and always for friends or a Mii you picked yourself, Nintendo's Mii Studio server draws it. For this Mivuu
sends the look of the Mii there (without the name). Wi-Fi is needed the first time, then the image is on the SD card.
X > Settings > "Choose Mii" shows where the image comes from or why it is missing.
Your exact Mii or another image: put it in 3ds/Mivuu/ as avatar.png (or .jpg).

PLAYTIME
Shown next to the cover as soon as a game is selected. Mivuu calculates it from the history the 3DS keeps for the
Activity Log. Time with the 3DS closed does not count. The history has a limit: with a lot of playtime the Activity Log
can show more.

JUXT WIDGET
"+ New" top left > "Juxt posts". Shows random public posts from Pretendo's Juxtaverse, without signing in and without
spoilers. A jumps to the next post, the full text is on the top screen. Drawings show as pictures. It gets new posts every 5 minutes at most. If it
shows "Access blocked", Juxt is not letting Mivuu in right now.

YOUR OWN FILES in 3ds/Mivuu/
games.txt                 which folder belongs to which game
music/<Album>/            your music, see MUSIC PLAYER
notes/                    Notuu: notes.txt and the drawings as .png
games/<Title ID>/         cover.png, hero.png, logo.png (also .jpg, animated ones as .anim), hover.wav or .mp3, name.txt
system/...                the same for the dock (notes, friends, notifications, browser, miiverse)
news.txt, friends.txt     your own notifications and friends, one line per entry
steamgriddb-key.txt, discord.txt   secret, never share them
netlog.txt                log for internet problems, contains no keys

Font: Nunito (SIL Open Font License). TLS: Mbed TLS (Apache 2.0). WebP: libwebp (BSD, see WebP-LICENSE.txt).
