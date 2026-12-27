MIVUU - Version 4 + français et Textuu
Lanceur pour Old et New 3DS avec Luma3DS            (Deutsch: README.txt, English: README-English.txt)

INSTALLATION
1. Copie le dossier « 3ds » du ZIP sur ta carte SD (remplace une version plus ancienne).
2. Ouvre le Homebrew Launcher et lance Mivuu. La première fois, la configuration démarre.
3. Si tu vois « Pas de son : firmware DSP absent » : appuie sur L + croix bas + SELECT,
   « Miscellaneous options » > « Dump DSP firmware », puis relance Mivuu.

COMMANDES
Croix / pad circulaire     choisir            A ou double toucher       lancer / ouvrir
X                          menu
L                          chat Discord       R                         amis
Maintenir et glisser       déplacer une tuile, la lâcher sur un dossier pour la ranger dedans
« + Nouveau » en haut      ajouter un dossier ou un widget
B                          quitter un dossier START                     menu rapide
SELECT                     rechercher un jeu

MISES À JOUR
Au démarrage, Mivuu regarde sur GitHub et signale brièvement une nouvelle version. ATTENTION : cette édition est modifiée. La
version officielle la remplacerait, donc sans le français ni Textuu tant que l'auteur ne les a pas repris. Rien n'est
téléchargé sans ton accord : n'appuie simplement pas sur « Mettre à jour ». Ta version est affichée tout en bas des réglages.

LANGUE
Allemand, anglais ou français : au tout début de la configuration, ou plus tard dans X > Réglages > « Langue ». Les noms des
jeux gardent la langue choisie dans les paramètres de la 3DS.

MODIFIER LES TEXTES DE MIVUU (sur PC)
3ds/Mivuu/mivuu_textes.py est un petit éditeur pour PC (Python 3.8 ou plus récent, python.org). Mets la carte SD dans le PC et
lance-le : il trouve la carte tout seul, sinon « Ouvrir la carte SD ... ». Choisis un texte, change-le en français, anglais ou
allemand, puis « Enregistrer ». « Masquer » fait disparaître un texte, « Original » le rétablit.
- Les %d et %s sont remplacés par des nombres et des noms : garde-les, dans le même ordre. L'éditeur le vérifie.
- Tes changements sont dans 3ds/Mivuu/lang.txt. Efface ce fichier pour tout remettre comme avant.

TEXTUU, L'ÉDITEUR DE TEXTE
Désactivé au départ. Pour l'activer : « + Nouveau » en haut à gauche > « Textuu ». Avec la tuile, il est aussi dans le menu
rapide (START). Pour le désactiver : X sur la tuile > « Retirer le widget ».
Fichiers : A ouvrir, Y nouveau fichier, X supprimer (deux fois), SELECT renommer, B retour. Le premier dossier est
3ds/Mivuu/texts, « Dossier parent » mène au reste de la carte SD. Seuls les fichiers texte (.txt, .ini, .cfg, .json, .md,
.lua ...) peuvent être renommés ou supprimés ici.
Dans un texte : l'écran du haut montre le texte, celui du bas un clavier (AZERTY en français).
- Croix : déplacer le curseur. L maintenu + croix : sélectionner. R maintenu + croix : début / fin de ligne, page.
- A nouvelle ligne, Y annuler, X menu, START enregistrer, SELECT clavier de la 3DS, B retour.
- Flèche : majuscule ; deux appuis rapides la verrouillent. « #+= » : symboles. « éàç » : accents.
- Menu : enregistrer sous, rechercher, tout remplacer, aller à la ligne, tout sélectionner, rétablir, date, taille du texte.
- Un point orange près du nom : modifications non enregistrées. En quittant, Textuu demande s'il faut les garder. Si Mivuu
  est fermé d'un coup par le menu HOME, elles vont dans 3ds/Mivuu/texts/recovery.txt et l'original reste intact.
- Fichiers jusqu'à 256 Ko. Encodage (UTF-8 ou Latin-1) et fins de ligne (Windows ou Unix) sont conservés.
- Prudence avec les fichiers de configuration (luma/config.ini ...) : une erreur peut empêcher un programme de démarrer.

NINTENDO OU PRETENDO
Au démarrage, Mivuu indique brièvement sur quels serveurs tu es. La liste d'amis (R) correspond toujours à ce compte : amis
Pretendo sur Pretendo, amis Nintendo sur Nintendo. Les amis ajoutés à la main apparaissent dans les deux.
Pour changer, utilise l'application « Nimbus » de Pretendo. Le message montre le compte choisi, pas l'état des serveurs.

TAILLE DES TUILES
Les deux boutons en haut à droite de l'écran tactile : à gauche plus petit, à droite plus grand (1 à 4 rangées).
Avec 3 rangées les widgets affichent moins de choses, avec 4 ils gardent leur taille normale.

JAQUETTES, FONDS ET LOGOS ANIMÉS
X > « Changer la jaquette » (ou le fond / le logo), puis touche « Animées » en bas ou appuie sur START.
Après A, Mivuu télécharge et convertit le fichier en arrière-plan, la progression s'affiche en haut. Sur une Old 3DS, les gros
fichiers prennent quelques minutes. Seul le jeu choisi bouge, avec 12 images par seconde et 12 secondes au maximum.
« Récupérer toutes les images » n'utilise que des images fixes.

DÉMARRAGE AUTO ET BOUTON HOME
Il faut Luma3DS 13.5 ou plus récent. Les versions plus anciennes ne lancent pas le menu HOME de Nintendo en arrière-plan, et
Mivuu se rouvre à la place du jeu. Mettre à jour Luma (sur PC) :
1. Ouvre github.com/LumaTeam/Luma3DS/releases et télécharge le ZIP de la dernière version.
2. Copie UNIQUEMENT le fichier boot.firm à la racine de la carte SD (remplacer).
3. Au premier démarrage, Luma affiche ses réglages car il les réinitialise. Appuie sur START.
Puis dans Mivuu :
X > Réglages > « Démarrage auto et bouton HOME » > Activer, puis redémarre la 3DS.
- Mivuu démarre tout seul quand tu allumes la 3DS.
- Pour une mise à jour à la main, remplace le dossier. Mivuu remplace boot.3dsx lui-même au prochain lancement d'un jeu.
- Si Mivuu ne démarre pas deux fois de suite, il désactive lui-même le démarrage auto.
- HOME dans un jeu redémarre la 3DS et ramène à Mivuu. TOUT CE QUI N'EST PAS SAUVEGARDÉ EST PERDU : sauvegarde d'abord.
  N'appuie jamais sur HOME pendant que le jeu sauvegarde !
- Si tu arrives quand même dans le menu HOME de Nintendo : Mivuu > X > Réglages > « Démarrage auto et bouton HOME ». Un code
  HOME en haut montre où cela a bloqué.
- L'écran devient noir un moment, le temps d'un démarrage de la 3DS.
- Cela marche pour les jeux lancés depuis Mivuu, environ 5 secondes après le lancement.
- HOME reste normal dans les jeux avec leur propre plugin Luma (cheats), dans les jeux DS et, sur Old 3DS, dans les gros jeux
  qui redémarrent la console (Smash Bros. par exemple).
- Dans Mivuu même, HOME mène au menu HOME normal.
Ce que Mivuu modifie : il sauvegarde ton boot.3dsx sous 3ds/Mivuu/boot-original.3dsx, prend sa place et change autoboot_mode
et plugin_loader_enabled dans luma/config.ini. « Désactiver » annule tout. START mène au Homebrew Launcher.
Si quelque chose ne démarre plus : maintiens SELECT en allumant, mets « Hbmenu autoboot » sur Off dans le menu de Luma et
appuie sur START.

LECTEUR DE MUSIQUE
Choisis le widget « Musique » et touche-le encore : tout l'écran devient le lecteur. B pour revenir.
Ta musique : un dossier par album dans 3ds/Mivuu/music/ sur la carte SD, par exemple music/Undertale/.
- Lit mp3, ogg, flac et wav. Noms, artiste et pochette viennent des fichiers.
- Pas de pochette ? Mets une image cover.png ou cover.jpg dans le dossier.
- Mivuu lit tout à la première ouverture du lecteur et le retient dans mivuu.txt. Les gros albums prennent un moment.
Boutons : A lecture, L / R titre précédent et suivant, START pause, Y aléatoire, X répéter (album, un titre, non).
Glisse le stylet sur la barre pour te déplacer dans un titre.
Avec un casque branché, ta musique continue capot fermé, écrans éteints. Cela use la batterie, car la 3DS reste éveillée : mets
en pause pour qu'elle dorme. Sans casque, elle dort comme d'habitude. Lancer un jeu arrête la musique.
Le petit bouton pause du widget coupe la musique intégrée. Elle reste coupée après un redémarrage.

NOTUU
Tes notes, première icône du dock. « Écrire » pour le texte, « Dessiner » pour les dessins au stylet.
- Y épingle une note sur l'écran d'accueil, Y encore la réduit, puis la retire.
- X sur un jeu > « Notes associées » ne montre que les notes de ce jeu.
- En dessinant : X gomme, Y annuler, START tout effacer, B enregistre et ferme.

CARDUU ET PULSUU
Deuxième icône du dock, et aussi en widgets (« + Nouveau »). Mivuu montre une fois au démarrage ce qui serait partagé. Rien
n'est envoyé tant que tu n'as pas choisi « Participer » ; B ferme la page. Plus tard : Réglages > « Carduu et Pulsuu ».
- Carduu : ta carte de joueur avec Mii, nom, pays, temps de jeu, succès et tes 3 jeux les plus joués. En ligne, tu rencontres
  jusqu'à trois autres joueurs par jour et collectionnes leurs cartes. Plus d'heures donnent une autre couleur à la carte.
- Dans l'album : A retourne une carte, Y la signale et la retire, X la retire seulement.
- Pulsuu : combien de joueurs sont en ligne et à quoi jouent les vraies 3DS en ce moment, en nombres et sans noms.
- Prends un nom qui n'est pas le tien. Tu peux masquer ton pays.
- Le serveur garde ta carte, le dernier jeu lancé depuis Mivuu, ta dernière visite et les cartes reçues. « Ne plus participer »
  efface tout, 60 jours sans visite aussi.
- X sur ta propre carte montre Pulsuu.
- Le serveur est celui de l'auteur de Mivuu, comme dans la version 4 officielle. Une autre adresse se met dans
  3ds/Mivuu/cloud.txt.
- La version 4 officielle permet aussi de mettre une note sur sa carte. Son code n'est pas encore publié, cette édition ne
  l'a donc pas.

CARTE DE JEU
La tuile bleu-violet en forme de carte est le port cartouche. Insère une carte et le jeu apparaît, retire-la et la tuile est
vide. Elle se déplace et se personnalise comme un jeu. Retirée ? X > « Nouveau dossier/widget » > « Carte de jeu ».

SUCCÈS DANS LES JEUX
Mivuu les affiche ; le déblocage et les messages en jeu viennent de « 3DS Achievements » (LiamTrader43, gratuit).
Pour l'instant : Ocarina of Time 3D, Mario Kart 7 (avec la mise à jour 1.2) et New Super Mario Bros. 2.
1. Télécharge 3DS-Achievements.zip : github.com/LiamTrader43/3ds-Achievements/releases/latest
   Copie tout à la racine de la carte SD, fusionne les dossiers.
2. Dans Mivuu : X > Réglages > « Succès dans les jeux », puis redémarre la 3DS.
Ensuite, Mivuu lance le module à chaque allumage.
- À côté de la jaquette, tu vois combien tu en as. X > « Voir les succès » les montre tous.
- En jeu : un message en bas à chaque déblocage. R + A + croix gauche ouvre la liste.
- La progression est sur la carte SD. Elle ne compte pas sur retroachievements.org.
- « voir README » à l'activation : /luma/sysmodules contient d'autres fichiers, ou il y a des .firm dans /luma. Le réglage de
  Luma vaut aussi pour eux. Si tu les connais : maintiens SELECT en allumant et active toi-même « Enable loading external
  FIRMs and modules ».
- Si la 3DS ne démarre plus ensuite : maintiens SELECT et désactive ce même réglage.

MENU RAPIDE (START)
Luminosité, Wi-Fi, batterie, bilan de l'année, tri et recherche, Carduu, Textuu (si activé), Homebrew Launcher, menu HOME.
En triant, Mivuu retient ton propre ordre, « Mon ordre » le rétablit.

3D
Avec le curseur 3D, le fond, la jaquette et le logo de l'écran du haut ont des profondeurs différentes.

ENTRER LES CLÉS SANS LES TAPER
Dans la configuration, choisis « Coller depuis un PC ou téléphone ». La 3DS affiche une adresse et un PIN. Ouvre l'adresse
dans un navigateur (même Wi-Fi), saisis le PIN, colle les clés, envoie. La page n'existe que tant que la 3DS l'affiche.
À n'utiliser que sur ton propre Wi-Fi.

DISCORD AVEC TON COMPTE (une fois, sur PC, environ 10 minutes)
Tu te connectes avec ton vrai compte par la connexion officielle de Discord avec un code. Tu ne saisis jamais ton mot de passe
sur la 3DS. Ne saisis jamais non plus le token de ton compte, cela peut te faire bannir. Il te faut ta propre application :
1. Ouvre discord.com/developers et crée une équipe sous « Teams ».
2. « New Application » : choisis un nom et ton équipe. Le nom apparaîtra sur tes messages.
3. Dans l'application, ouvre « Discord Social SDK » > « Getting Started » à gauche et envoie le formulaire.
4. « OAuth2 » à gauche : copie le client ID et le client secret.
5. « Bot » à gauche : « Reset Token » et copie le token. Mivuu ne l'utilise que pour se lier au salon. Le bot n'a besoin de
   rejoindre aucun serveur, les messages partent avec ton compte.
6. Dans Discord, clic droit sur le salon textuel > « Copier le lien ». Il te faut les droits « Gérer les salons », « Voir le
   salon » et « Envoyer des messages ».
7. Sur la 3DS : L > « Coller depuis un PC ou téléphone », remplis tout et envoie.
8. La 3DS affiche un code. Ouvre discord.com/activate, saisis le code, confirme. Terminé.
Autres salons : dans le chat X > « Ajouter un salon » (8 au maximum). Y retire un salon.
Discord ne permet pas les messages privés, les amis Discord ni le vocal de cette manière.
Se déconnecter : X > Réglages > « Se déconnecter de Discord ». Couper l'accès : dans Discord, Paramètres > Applis autorisées.

STEAMGRIDDB
steamgriddb.com > Preferences > API > crée une clé. Puis X > Réglages > « Récupérer toutes les images ».

TON MII ET TES AMIS
Mivuu montre la vraie image de ton Mii. Si ta 3DS est liée à Pretendo, elle vient de là. Sinon, et toujours pour les amis ou un
Mii choisi par toi, le serveur Mii Studio de Nintendo la dessine. Mivuu y envoie l'apparence du Mii (sans le nom). Le Wi-Fi
est nécessaire la première fois, ensuite l'image est sur la carte SD.
X > Réglages > « Choisir un Mii » montre d'où vient l'image ou pourquoi elle manque.
Ton Mii exact ou une autre image : mets-la dans 3ds/Mivuu/ sous le nom avatar.png (ou .jpg).

TEMPS DE JEU
Affiché à côté de la jaquette dès qu'un jeu est choisi. Mivuu le calcule avec l'historique que la 3DS garde pour le journal
d'activités. Le temps capot fermé ne compte pas. L'historique est limité : le journal peut afficher plus.

WIDGET JUXT
« + Nouveau » en haut à gauche > « Posts Juxt ». Montre des posts publics au hasard du Juxtaverse de Pretendo, sans connexion et
sans spoilers. A passe au post suivant, le texte complet est en haut. Nouveaux posts toutes les 5 minutes au plus.
« Accès bloqué » : Juxt ne laisse pas entrer Mivuu pour l'instant.

TES FICHIERS dans 3ds/Mivuu/
games.txt                 quel dossier va avec quel jeu
games/<Title ID>/         cover.png, hero.png, logo.png (aussi .jpg, animés en .anim), hover.wav ou .mp3, name.txt
system/...                pareil pour le dock (notes, friends, notifications, browser, miiverse)
music/<Album>/            ta musique, voir LECTEUR DE MUSIQUE
notes/                    Notuu : notes.txt et les dessins en .png
texts/                    Textuu : tes textes
lang.txt                  tes textes modifiés, voir MODIFIER LES TEXTES DE MIVUU
news.txt, friends.txt     tes propres infos et amis, une entrée par ligne
steamgriddb-key.txt, discord.txt   secrets, ne jamais les partager
netlog.txt                journal des problèmes réseau, sans clés

Police : Nunito (SIL Open Font License). TLS : Mbed TLS (Apache 2.0). WebP : libwebp (BSD, voir WebP-LICENSE.txt).
