MIVUU - Version 4
Launcher für Old und New 3DS mit Luma3DS            (English: README-English.txt)

INSTALLIEREN
1. Den Ordner "3ds" aus der ZIP auf die SD-Karte kopieren (alte Version überschreiben).
2. Homebrew Launcher öffnen und Mivuu starten. Beim ersten Mal startet die Einrichtung.
3. Kommt "Kein Ton: DSP-Firmware fehlt": L + Steuerkreuz unten + SELECT drücken,
   "Miscellaneous options" > "Dump DSP firmware", dann Mivuu neu starten.

STEUERUNG
Steuerkreuz / Circle Pad   auswählen          A oder zweimal antippen   starten / öffnen
X                          Menü
L                          Discord-Chat       R                         Freunde
Kachel halten und ziehen   verschieben, auf einem Ordner loslassen = hineinlegen
"+ Neu" oben links         Ordner oder Widget hinzufügen
B                          Ordner verlassen   START                     Schnellmenü
SELECT                     Spiel suchen

UPDATES
Beim Start schaut Mivuu auf GitHub nach und zeigt oben kurz an, wenn es eine neue Version gibt. Zum Holen: X > Einstellungen,
dort steht sie ganz oben, dann "Jetzt aktualisieren". Mivuu lädt sie, prüft die Datei und startet danach neu (mit Autostart
der ganze 3DS). Cover, Ordner und Einstellungen bleiben. Ohne deine Zustimmung wird nichts geladen.
Welche Version du hast, steht ganz unten in den Einstellungen. Klappt es nicht, geht der Weg von Hand weiter.

SPRACHE
Deutsch, Englisch oder Französisch: ganz am Anfang der Einrichtung oder später unter X > Einstellungen > "Sprache". Spielnamen kommen
weiter in der Sprache, die in den Systemeinstellungen vom 3DS steht.

NINTENDO ODER PRETENDO
Beim Start zeigt Mivuu kurz an, auf welchen Servern du bist. Die Freundesliste (R) gehört immer zu diesem Konto: auf
Pretendo siehst du deine Pretendo-Freunde, bei Nintendo die Nintendo-Freunde. Selbst eingetragene stehen in beiden.
Umschalten geht mit Pretendos App "Nimbus". Der Hinweis zeigt das ausgewählte Konto, nicht ob die Server gerade laufen.

KACHELGRÖSSE
Die zwei Knöpfe oben rechts auf dem Touchscreen: links kleiner, rechts größer (1 bis 4 Reihen).
Bei 3 Reihen zeigen Widgets weniger, bei 4 Reihen behalten sie ihre normale Größe.

ANIMIERTE COVER, HINTERGRÜNDE UND LOGOS
X > "Cover ändern" (oder Hintergrund / Logo), dann unten auf "Animiert" tippen oder START drücken.
Nach A lädt Mivuu die Datei im Hintergrund und wandelt sie um, oben steht der Fortschritt. Auf dem
Old 3DS kann das bei großen Dateien ein paar Minuten dauern. Bewegt wird immer das ausgewählte Spiel,
mit bis zu 12 Bildern pro Sekunde und höchstens 12 Sekunden. "Alle Bilder holen" nimmt nur statische.

AUTOSTART UND HOME-TASTE
Braucht Luma3DS 13.5 oder neuer. Ältere Versionen starten Nintendos HOME-Menü nicht mit, dann öffnet
sich statt des Spiels wieder Mivuu. Luma updaten (am PC):
1. github.com/LumaTeam/Luma3DS/releases öffnen und die ZIP der neuesten Version laden.
2. Daraus NUR die Datei boot.firm auf die SD-Karte kopieren (ganz oben, ersetzen).
3. Beim ersten Start zeigt Luma sein Einstellungsmenü, weil es sie zurücksetzt. START drücken.
Danach in Mivuu:
X > Einstellungen > "Autostart und HOME-Taste" > Einschalten, dann den 3DS neu starten.
- Mivuu startet beim Einschalten von selbst.
- Bei einem Update von Hand reicht es, den Ordner zu ersetzen. Beim nächsten Spielstart tauscht Mivuu die boot.3dsx selbst aus.
- Kommt Mivuu zweimal hintereinander nicht hoch, schaltet es den Autostart von allein ab.
- HOME im Spiel startet den 3DS neu und führt so zurück zu Mivuu. NICHT GESPEICHERTES GEHT VERLOREN,
  also vorher im Spiel speichern. Nie HOME drücken, während das Spiel speichert!
- Landest du trotzdem in Nintendos HOME-Menü: Mivuu öffnen, X > Einstellungen > "Autostart und
  HOME-Taste". Oben steht ein HOME-Code, der zeigt, wo es gehakt hat.
- Der Bildschirm wird dabei kurz schwarz, das dauert so lange wie das Einschalten.
- Das gilt für Spiele, die du in Mivuu startest, ab etwa 5 Sekunden nach dem Start.
- Normal bleibt HOME bei Spielen mit eigenem Luma-Plugin (Cheats), bei DS-Spielen und auf dem
  Old 3DS bei großen Spielen, für die der 3DS neu startet (zum Beispiel Smash Bros.).
- In Mivuu selbst führt HOME ins normale HOME-Menü.
Was Mivuu dafür ändert: Es sichert deine boot.3dsx als 3ds/Mivuu/boot-original.3dsx, legt sich
selbst als boot.3dsx ab und stellt in luma/config.ini autoboot_mode und plugin_loader_enabled um.
"Ausschalten" macht alles rückgängig. Der Homebrew Launcher ist über START erreichbar.
Startet etwas nicht mehr: beim Einschalten SELECT halten, in Lumas Menü "Hbmenu autoboot" auf Off
stellen und START drücken.

MUSIK-PLAYER
Das Widget "Musik" auswählen und noch einmal antippen: Der ganze Bildschirm wird zum Player. B führt zurück.
Eigene Musik: Lege je Album einen Ordner in 3ds/Mivuu/music/ auf der SD-Karte an, zum Beispiel music/Undertale/.
- Geht mit mp3, ogg, flac und wav. Namen, Interpret und Cover liest Mivuu aus den Dateien.
- Fehlt das Cover: ein Bild als cover.png oder cover.jpg in den Ordner legen.
- Beim ersten Öffnen liest Mivuu alles ein und merkt es sich in mivuu.txt. Bei großen Alben dauert das einen Moment.
Tasten: A abspielen, L / R vorheriger und nächster Song, START Pause, Y mischen, X wiederholen (Album, ein Song, aus).
Auf der Leiste mit den Balken kannst du mit dem Stift vor- und zurückspringen.
Mit Kopfhörern spielt deine Musik auch zugeklappt weiter, die Bildschirme gehen dabei aus. Das braucht Akku, weil der 3DS
wach bleibt: drück Pause, wenn er schlafen soll. Ohne Kopfhörer schläft er ganz normal. Startest du ein Spiel, hört die Musik auf.
Die eingebaute Musik schaltest du mit dem kleinen Pausenknopf auf dem Widget aus, das bleibt auch nach dem Neustart so.
Jedes Spiel kann einen eigenen Hover-Sound haben, siehe EIGENE DATEIEN.

NOTUU
Deine Notizen, ganz links unten im Dock. "Schreiben" für Text, "Zeichnen" für Bilder mit dem Stift.
- Y heftet eine Notiz als Kachel auf den Homescreen, nochmal Y macht sie kleiner, dann nimmt es sie wieder weg.
- X auf einem Spiel > "Notizen dazu" zeigt nur die Notizen zu diesem Spiel.
- Beim Zeichnen: X Radierer, Y rückgängig, START alles weg, B speichert und schließt.

TEXTE VON MIVUU ÄNDERN (am PC)
3ds/Mivuu/mivuu_textes.py ist ein kleiner Editor (Python 3.8 oder neuer, Oberfläche auf Französisch) für alle deutschen,
englischen und französischen Texte. Er schreibt 3ds/Mivuu/lang.txt, Mivuu liest das beim Start. Datei löschen: alles wie vorher.

TEXTUU, DER TEXTEDITOR
Anfangs ausgeschaltet. Einschalten: "+ Neu" oben links > "Textuu". Mit der Kachel steht es auch im Schnellmenü (START).
Dateien: A öffnen, Y neue Datei, X löschen (zweimal), SELECT umbenennen, B zurück. Los geht es in 3ds/Mivuu/texts, über
"Übergeordneter Ordner" kommt man an den Rest der SD-Karte. Umbenennen und löschen geht nur bei Textdateien (.txt, .ini ...).
Im Text: oben steht er, unten ist eine Tastatur in der Belegung deiner Sprache.
- Steuerkreuz bewegt den Cursor. L halten + Steuerkreuz: auswählen. R halten: Zeilenanfang, Zeilenende, ganze Seite.
- A neue Zeile, Y rückgängig, X Menü, START speichern, SELECT Tastatur des 3DS, B zurück.
- Umschalten zweimal schnell: bleibt an. "#+=" Zeichen, "äöü" Umlaute und Akzente.
- Oranger Punkt: noch nicht gespeichert. Wird Mivuu übers HOME-Menü beendet, landet es in 3ds/Mivuu/texts/recovery.txt.
- Dateien bis 256 KB. Kodierung (UTF-8 oder Latin-1) und Zeilenenden (Windows oder Unix) bleiben, wie sie waren.

CARDUU UND PULSUU
Zweites Symbol im Dock, auch als Widgets (X > "Neuer Ordner / Widget"). Mivuu zeigt am Anfang einmal, was geteilt würde,
vor dem Mitmachen wird nichts gesendet. X auf deiner eigenen Karte zeigt Pulsuu.
- Carduu: deine Spielerkarte mit Mii, Name, Land, Spielzeit, Erfolgen und deinen 3 meistgespielten Spielen. Bist du
  online, triffst du bis zu drei andere am Tag und sammelst ihre Karten. Je mehr Stunden, desto andere Farben.
- Im Album: A dreht eine Karte um, Y meldet und entfernt sie, X entfernt sie nur. Neue Karten sind erst verdeckt.
- Pulsuu: wie viele gerade online sind und was auf echten 3DS gespielt wird, als Zahlen ohne Namen.
- Nimm nicht deinen echten Namen. Das Land kannst du verstecken.
- Auf dem Server liegen deine Karte, das zuletzt in Mivuu gestartete Spiel, wann du zuletzt da warst und wessen
  Karten du hast. "Nicht mehr mitmachen" löscht alles, genauso 60 Tage ohne Besuch.

SPIELKARTE
Die blau-violette Kachel in Form einer Spielkarte ist der Steckplatz. Karte rein: das Spiel erscheint dort. Karte
raus: der Platz ist leer. Verschieben, Cover ändern und so weiter geht wie bei jedem Spiel. Entfernt? X > "Neuer
Ordner / Widget" > "Spielkarte" holt sie zurück.

ERFOLGE IN SPIELEN
Mivuu zeigt sie, freigeschaltet und eingeblendet werden sie von "3DS Achievements" (LiamTrader43, kostenlos).
Bisher für: Ocarina of Time 3D, Mario Kart 7 (mit Update 1.2) und New Super Mario Bros. 2.
1. 3DS-Achievements.zip laden: github.com/LiamTrader43/3ds-Achievements/releases/latest
   Alles daraus ganz oben auf die SD-Karte kopieren, Ordner zusammenführen.
2. In Mivuu: X > Einstellungen > "Erfolge in Spielen" antippen, dann den 3DS neu starten.
Danach startet Mivuu das Modul bei jedem Einschalten selbst.
- Oben neben dem Cover steht, wie viele du schon hast. X > "Erfolge ansehen" zeigt alle.
- Im Spiel: Einblendung unten beim Freischalten. R + A + Steuerkreuz links öffnet die Liste.
- Der Fortschritt liegt auf der SD-Karte. Er zählt nicht auf retroachievements.org, dort gibt es noch keine 3DS-Spiele.
- "siehe README" beim Einschalten: In /luma/sysmodules oder als .firm in /luma liegen noch andere Dateien. Der
  Luma-Schalter gilt auch für sie. Wenn du sie kennst: beim Einschalten SELECT halten und "Enable loading external
  FIRMs and modules" selbst einschalten.
- Startet der 3DS danach nicht mehr: SELECT halten und denselben Schalter wieder ausschalten.

SCHNELLMENÜ (START)
Helligkeit, WLAN, Akku in Prozent, Jahresrückblick, Sortieren und Suchen, Homebrew Launcher, HOME-Menü.
Beim Sortieren merkt sich Mivuu deine eigene Reihenfolge, "Meine Reihenfolge" holt sie zurück.

3D
Mit dem 3D-Regler bekommen Hintergrund, Cover und Logo oben verschiedene Tiefen.

KEYS EINGEBEN OHNE ABTIPPEN
In der Einrichtung "Am PC oder Handy einfügen" wählen. Der 3DS zeigt eine Adresse und eine PIN.
Adresse im Browser öffnen (gleiches WLAN), PIN und Keys einfügen, senden. Die Seite läuft nur,
solange der 3DS sie anzeigt. Nutze sie nur in deinem eigenen WLAN.

DISCORD MIT DEINEM KONTO (einmalig, am PC, ca. 10 Minuten)
Du meldest dich mit deinem echten Konto an, über Discords offizielle Anmeldung mit Code. Dein
Passwort gibst du nie am 3DS ein. Trage auch nie den Token deines Kontos irgendwo ein, das kann zur
Sperre führen. Discord verlangt dafür eine eigene App, die nur dir gehört:
1. discord.com/developers öffnen, unter "Teams" ein Team anlegen.
2. "New Application": Namen vergeben, dein Team auswählen. Der Name steht später an Nachrichten.
3. In der App links "Discord Social SDK" > "Getting Started" öffnen und das Formular absenden.
4. Links "OAuth2": Client ID und Client Secret kopieren.
5. Links "Bot": "Reset Token" und den Token kopieren. Damit legt Mivuu nur die Verbindung zum
   Kanal an. Der Bot muss auf keinen Server, geschrieben wird mit deinem Konto.
6. In Discord Rechtsklick auf den Textkanal > "Link kopieren". Du brauchst dort die Rechte
   "Kanäle verwalten", "Kanal ansehen" und "Nachrichten senden".
7. Am 3DS L drücken > "Am PC oder Handy einfügen", alles eintragen und senden.
8. Der 3DS zeigt einen Code. discord.com/activate öffnen, Code eingeben, bestätigen. Fertig.
Weitere Kanäle: im Chat X > "Kanal hinzufügen" (bis zu 8). Y entfernt einen Kanal wieder.
Private Nachrichten, Discord-Freunde und Sprachchat bietet Discord auf diesem Weg nicht an.
Abmelden: X > Einstellungen > "Von Discord abmelden". Ganz trennen: in Discord unter
Einstellungen > Autorisierte Apps.

STEAMGRIDDB
steamgriddb.com > Einstellungen > API > Key erstellen. Danach X > Einstellungen > "Alle Bilder holen".

DEIN MII UND FREUNDE
Mivuu zeigt das echte Bild deines Mii. Ist dein 3DS mit Pretendo verbunden, holt es das fertige Bild
von dort. Sonst, und immer bei Freunden oder einem selbst ausgesuchten Mii, zeichnet es Nintendos
Mii-Studio-Server. Dafür schickt Mivuu das Aussehen des Mii dorthin (ohne Namen).
Beim ersten Mal ist WLAN nötig, danach liegt das Bild auf der SD-Karte.
X > Einstellungen > "Mii auswählen" zeigt, woher das Bild kommt oder warum es fehlt.
Dein Mii ganz genau oder ein anderes Bild: als avatar.png (oder .jpg) in 3ds/Mivuu/ legen.

SPIELZEIT
Steht oben neben dem Cover, sobald ein Spiel ausgewählt ist. Mivuu rechnet sie aus dem Verlauf,
den der 3DS fürs Aktivitätsprotokoll führt. Zeit mit zugeklapptem 3DS zählt nicht. Der Verlauf hat
eine Obergrenze: Bei sehr viel gespielter Zeit kann das Aktivitätsprotokoll mehr anzeigen.

JUXT-WIDGET
"+ Neu" oben links > "Juxt-Posts". Zeigt zufällige öffentliche Posts aus Pretendos Juxtaverse, ohne
Anmeldung und ohne Spoiler. A springt zum nächsten Post, oben steht der ganze Text. Zeichnungen siehst du als Bild. Neue Posts holt
es höchstens alle 5 Minuten. Zeigt es "Zugriff blockiert", lässt Juxt Mivuu gerade nicht rein.

EIGENE DATEIEN in 3ds/Mivuu/
games.txt                 welcher Ordner zu welchem Spiel gehört
music/<Album>/            deine Musik, siehe MUSIK-PLAYER
notes/                    Notuu: notes.txt und die Zeichnungen als .png
games/<Title-ID>/         cover.png, hero.png, logo.png (auch .jpg, animiert dazu .anim), hover.wav oder .mp3, name.txt
system/...                das Gleiche fürs Dock (notes, friends, notifications, browser, miiverse)
news.txt, friends.txt     eigene Mitteilungen und Freunde, eine Zeile pro Eintrag
steamgriddb-key.txt, discord.txt   geheim, gib sie nie weiter
netlog.txt                Protokoll bei Internetproblemen, enthält keine Keys

Schrift: Nunito (SIL Open Font License). TLS: Mbed TLS (Apache 2.0). WebP: libwebp (BSD, siehe WebP-LICENSE.txt).
