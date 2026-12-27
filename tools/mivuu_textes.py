#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Éditeur des textes de Mivuu (3DS) : français, anglais et allemand.

Lancement : double-clic, ou « python mivuu_textes.py ». Python 3.8+ avec Tkinter, rien à installer.
Les changements vont dans 3ds/Mivuu/lang.txt sur la carte SD. Mivuu les lit au démarrage, sans recompilation.
"""
import os
import re
import string
import sys
import tkinter as tk
from tkinter import filedialog, messagebox, ttk

LANGS = (("fr", "Français"), ("en", "Anglais"), ("de", "Allemand"))
MAX_BYTES = 200          # Mivuu ignore les textes plus longs
HEADER = "# Textes de Mivuu, écrits par mivuu_textes.py : langue <tab> texte allemand d'origine <tab> nouveau texte\n"
# Même découpage que spec() dans source/lang.c
SPEC = re.compile(r"%[ #+\-.0-9lhz]*[\s\S]?")


# ------------------------------------------------------------------ données
def original(row, lang):
    return row[{"de": 1, "en": 2, "fr": 3}[lang]]


def check(base, new):
    """Erreur qui empêcherait Mivuu d'utiliser ce texte, ou None."""
    if "\t" in new or "\n" in new or "\r" in new:
        return "Pas de tabulation ni de retour à la ligne."
    if len(new.encode("utf-8")) > MAX_BYTES:
        return "Texte trop long (%d octets au maximum)." % MAX_BYTES
    if new and SPEC.findall(base) != SPEC.findall(new):
        wanted = SPEC.findall(base)
        if wanted:
            return "Il faut garder exactement, dans cet ordre : " + "   ".join(wanted)
        return "Le signe % n'est pas possible dans ce texte."
    return None


def width(text):
    """Largeur en pixels sur la 3DS (police normale)."""
    return sum(WIDTHS.get(c, 9) for c in SPEC.sub("88", text))


def warn(row, new):
    """Remarques qui n'empêchent pas l'enregistrement."""
    out = []
    odd = sorted({c for c in SPEC.sub("", new) if c not in WIDTHS})
    if odd:
        out.append("absent de la police de Mivuu : " + " ".join(odd))
    room = max(width(original(row, l)) for l, _ in LANGS)
    if width(new) > room * 1.05 + 4:
        out.append("plus large que l'original, il sera peut-être coupé par « ... »")
    return out


def parse(text):
    """Contenu de lang.txt -> ({(langue, clé): texte}, lignes inconnues à conserver)."""
    keys = {row[1]: row for row in BASE}
    changes, other = {}, []
    for line in text.lstrip("\ufeff").replace("\r\n", "\n").split("\n"):
        part = line.split("\t", 2)
        if not line or line == HEADER.strip():
            continue
        if len(part) == 3 and part[0] in ("fr", "en", "de") and part[1] in keys:
            if part[2] != original(keys[part[1]], part[0]):
                changes[part[0], part[1]] = part[2]
        else:
            other.append(line)
    return changes, other


def dump(changes, other=()):
    lines = ["%s\t%s\t%s\n" % (l, k, changes[l, k]) for l, k in sorted(changes)]
    return HEADER + "".join(o + "\n" for o in other) + "".join(lines)


def save_file(path, text):
    """Écrit à côté puis remplace ; l'ancienne version reste en .bak."""
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    if os.path.exists(path):
        os.replace(path, path + ".bak")
    os.replace(tmp, path)


def mivuu_folder(root):
    """Dossier Mivuu à partir de la carte SD, du dossier 3ds ou du dossier Mivuu lui-même."""
    for sub in ("", "Mivuu", os.path.join("3ds", "Mivuu")):
        p = os.path.join(root, sub) if sub else root
        if os.path.isfile(os.path.join(p, "Mivuu.3dsx")):
            return p
    return None


def guess_folder():
    home = os.path.expanduser("~")
    roots = [os.path.dirname(os.path.abspath(__file__))]
    if os.name == "nt":
        roots += [d + ":\\" for d in string.ascii_uppercase[3:]]
        appdata = os.environ.get("APPDATA", "")
        roots += [os.path.join(appdata, n, "sdmc") for n in ("Azahar", "Citra", "Lime3DS")]
    else:
        for base in ("/Volumes", "/media/" + os.path.basename(home), "/run/media/" + os.path.basename(home)):
            if os.path.isdir(base):
                roots += [os.path.join(base, d) for d in sorted(os.listdir(base))]
        roots += [os.path.join(home, ".local/share/azahar-emu/sdmc"), os.path.join(home, "Library/Application Support/Azahar/sdmc")]
    for r in roots:
        try:
            found = mivuu_folder(r)
        except OSError:
            continue
        if found:
            return found
    return None


# ------------------------------------------------------------------ interface
BG, PANEL, FIELD, INK, SOFT = "#1e1e28", "#282836", "#333346", "#ececf6", "#a0a0b8"
ACCENT, CHANGED, BAD, WARN = "#7a68e0", "#ffc06a", "#ff7a86", "#ffc06a"


class App:
    def __init__(self, root):
        self.root = root
        self.path, self.changes, self.other = None, {}, []
        self.saved = dump({})
        self.row, self.loading = None, False
        root.title("Textes de Mivuu")
        root.geometry("1100x720")
        root.minsize(820, 560)
        root.configure(bg=BG)
        self.style()
        self.build()
        root.protocol("WM_DELETE_WINDOW", self.close)
        root.bind("<Control-s>", lambda e: self.save())
        root.bind("<Control-o>", lambda e: self.choose())
        root.bind("<Control-f>", lambda e: self.search.focus_set())
        folder = guess_folder()
        if folder:
            self.open(folder)
        self.refresh()

    def style(self):
        s = ttk.Style()
        s.theme_use("clam")
        font = ("Segoe UI", 10)
        s.configure(".", background=BG, foreground=INK, fieldbackground=FIELD, font=font, bordercolor=PANEL, lightcolor=PANEL, darkcolor=PANEL)
        s.configure("Soft.TLabel", foreground=SOFT)
        s.configure("TButton", background=FIELD, padding=(12, 6), borderwidth=0)
        s.map("TButton", background=[("active", ACCENT)], foreground=[("disabled", SOFT)])
        s.configure("Main.TButton", background=ACCENT, foreground="#ffffff")
        s.configure("TEntry", insertcolor=INK, padding=6)
        s.configure("TCheckbutton", background=BG, indicatorbackground=FIELD, indicatorforeground=INK)
        s.map("TCheckbutton", background=[("active", BG)])
        s.map("TCombobox", fieldbackground=[("readonly", FIELD)], foreground=[("readonly", INK)])
        s.configure("TCombobox", arrowcolor=INK, background=FIELD, padding=5)
        self.root.option_add("*TCombobox*Listbox.background", FIELD)
        self.root.option_add("*TCombobox*Listbox.foreground", INK)
        s.configure("Treeview", background=PANEL, fieldbackground=PANEL, foreground=INK, rowheight=26, borderwidth=0)
        s.configure("Treeview.Heading", background=FIELD, foreground=SOFT, relief="flat", padding=5)
        s.map("Treeview.Heading", background=[("active", FIELD)])
        s.map("Treeview", background=[("selected", ACCENT)], foreground=[("selected", "#ffffff")])
        s.configure("Vertical.TScrollbar", background=FIELD, troughcolor=BG, arrowcolor=SOFT)

    def build(self):
        bar = ttk.Frame(self.root, padding=(12, 12, 12, 6))
        bar.pack(fill="x")
        ttk.Button(bar, text="Ouvrir la carte SD ...", command=self.choose).pack(side="left")
        ttk.Button(bar, text="Enregistrer", style="Main.TButton", command=self.save).pack(side="left", padx=8)
        self.where = ttk.Label(bar, style="Soft.TLabel")
        self.where.pack(side="left", padx=6)

        bar = ttk.Frame(self.root, padding=(12, 0, 12, 8))
        bar.pack(fill="x")
        ttk.Label(bar, text="Rechercher").pack(side="left")
        self.query = tk.StringVar()
        self.query.trace_add("write", lambda *a: self.refresh())
        self.search = ttk.Entry(bar, textvariable=self.query, width=34)
        self.search.pack(side="left", padx=8)
        self.group = ttk.Combobox(bar, state="readonly", width=20, values=["Toutes les parties"] + sorted({r[0] for r in BASE}))
        self.group.current(0)
        self.group.bind("<<ComboboxSelected>>", lambda e: self.refresh())
        self.group.pack(side="left", padx=8)
        self.only = tk.BooleanVar()
        ttk.Checkbutton(bar, text="Modifiés seulement", variable=self.only, command=self.refresh).pack(side="left", padx=8)
        self.count = ttk.Label(bar, style="Soft.TLabel")
        self.count.pack(side="right")

        edit = ttk.Frame(self.root, padding=(12, 8, 12, 12))   # placé avant la liste : reste visible si la fenêtre est petite
        edit.pack(side="bottom", fill="x")
        edit.columnconfigure(1, weight=1)
        self.vars, self.entries, self.notes = {}, {}, {}
        for i, (lang, name) in enumerate(LANGS):
            ttk.Label(edit, text=name).grid(row=i * 2, column=0, sticky="w", padx=(0, 10))
            v = tk.StringVar()
            v.trace_add("write", lambda *a, l=lang: self.typed(l))
            e = ttk.Entry(edit, textvariable=v, font=("Segoe UI", 12))
            e.grid(row=i * 2, column=1, sticky="ew")
            ttk.Button(edit, text="Masquer", command=lambda l=lang: self.vars[l].set("")).grid(row=i * 2, column=2, padx=(8, 0))
            ttk.Button(edit, text="Original", command=lambda l=lang: self.reset(l)).grid(row=i * 2, column=3, padx=(6, 0))
            n = ttk.Label(edit, style="Soft.TLabel")
            n.grid(row=i * 2 + 1, column=1, columnspan=3, sticky="w", pady=(1, 7))
            self.vars[lang], self.entries[lang], self.notes[lang] = v, e, n

        box = ttk.Frame(self.root, padding=(12, 0))
        box.pack(fill="both", expand=True)
        self.tree = ttk.Treeview(box, columns=("fr", "en", "de", "group"), show="headings", selectmode="browse")
        for c, t, w in (("fr", "Français", 320), ("en", "Anglais", 290), ("de", "Allemand", 290), ("group", "Partie", 110)):
            self.tree.heading(c, text=t, anchor="w")
            self.tree.column(c, width=w, minwidth=80, stretch=c != "group")
        self.tree.tag_configure("changed", foreground=CHANGED)
        scroll = ttk.Scrollbar(box, command=self.tree.yview)
        self.tree.configure(yscrollcommand=scroll.set)
        scroll.pack(side="right", fill="y")
        self.tree.pack(side="left", fill="both", expand=True)
        self.tree.bind("<<TreeviewSelect>>", lambda e: self.select())

    # -------------------------------------------------------------- liste
    def now(self, row, lang):
        return self.changes.get((lang, row[1]), original(row, lang))

    def touched(self, row):
        return any((l, row[1]) in self.changes for l, _ in LANGS)

    def values(self, row):
        return [self.now(row, l) or "(masqué)" for l, _ in LANGS] + [row[0]]

    def refresh(self):
        q, group = self.query.get().casefold().strip(), self.group.get()
        keep = self.row
        self.tree.delete(*self.tree.get_children())
        shown = 0
        for i, row in enumerate(BASE):
            if self.group.current() > 0 and row[0] != group:
                continue
            if self.only.get() and not self.touched(row):
                continue
            if q and not any(q in t.casefold() for l, _ in LANGS for t in (self.now(row, l), original(row, l))):
                continue
            self.tree.insert("", "end", iid=str(i), values=self.values(row), tags=("changed",) if self.touched(row) else ())
            shown += 1
        iid = str(BASE.index(keep)) if keep else ""
        if not (iid and self.tree.exists(iid)):
            iid = next(iter(self.tree.get_children()), "")
        if iid:
            self.tree.selection_set(iid)
            self.tree.update_idletasks()
            self.tree.see(iid)
        else:
            self.show(None)
        self.found = shown
        self.status()

    def status(self):
        n = len(self.changes)
        self.count.configure(text="%d textes affichés, %d modifié%s" % (self.found, n, "s" if n > 1 else ""))
        self.where.configure(text=self.path or "Aucune carte SD ouverte")
        self.root.title(("● " if self.dirty() else "") + "Textes de Mivuu")

    def select(self):
        sel = self.tree.selection()
        if sel:
            self.show(BASE[int(sel[0])])

    def show(self, row):
        self.row, self.loading = row, True
        for l, _ in LANGS:
            self.vars[l].set(self.now(row, l) if row else "")
            self.entries[l].configure(state="normal" if row else "disabled")
        self.loading = False
        for l, _ in LANGS:
            self.note(l)

    # -------------------------------------------------------------- édition
    def note(self, lang):
        label = self.notes[lang]
        if not self.row:
            label.configure(text="")
            return
        base, new = original(self.row, lang), self.vars[lang].get()
        error = check(base, new)
        hints = [] if error or new == base else warn(self.row, new)
        if error:
            label.configure(text="Non retenu. " + error, foreground=BAD)
        elif hints:
            label.configure(text="Attention : " + " ; ".join(hints), foreground=WARN)
        elif not new:
            label.configure(text="Masqué dans Mivuu. Original : " + base, foreground=SOFT)
        else:
            label.configure(text="%d px%s" % (width(new), "" if new == base else ". Original : " + base), foreground=SOFT)

    def typed(self, lang):
        if self.loading or not self.row:
            return
        base, new, key = original(self.row, lang), self.vars[lang].get(), (lang, self.row[1])
        if check(base, new) is None:            # sinon la dernière version valable reste
            if new == base:
                self.changes.pop(key, None)
            else:
                self.changes[key] = new
            iid = str(BASE.index(self.row))
            if self.tree.exists(iid):
                self.tree.item(iid, values=self.values(self.row), tags=("changed",) if self.touched(self.row) else ())
        self.note(lang)
        self.status()

    def reset(self, lang):
        if self.row:
            self.vars[lang].set(original(self.row, lang))

    # -------------------------------------------------------------- fichier
    def dirty(self):
        return dump(self.changes, self.other) != self.saved

    def invalid(self):
        return [n for l, n in LANGS if self.row and check(original(self.row, l), self.vars[l].get())]

    def may_leave(self):
        if not self.dirty() and not self.invalid():
            return True
        answer = messagebox.askyesnocancel("Textes de Mivuu", "Enregistrer les modifications ?")
        return self.save() if answer else answer is False

    def choose(self):
        if not self.may_leave():
            return
        root = filedialog.askdirectory(title="Carte SD, ou dossier 3ds/Mivuu")
        if not root:
            return
        folder = mivuu_folder(root)
        if folder:
            self.open(folder)
            self.refresh()
        else:
            messagebox.showerror("Textes de Mivuu", "Mivuu.3dsx est introuvable ici.\nChoisis la carte SD ou son dossier 3ds/Mivuu.")

    def open(self, folder):
        path, text = os.path.join(folder, "lang.txt"), ""
        if os.path.exists(path):
            try:
                with open(path, encoding="utf-8") as f:
                    text = f.read()
            except (OSError, UnicodeDecodeError) as e:
                messagebox.showerror("Textes de Mivuu", "Impossible de lire lang.txt :\n%s" % e)
                return
        self.path = path
        self.changes, self.other = parse(text)
        self.saved = dump(self.changes, self.other)
        self.row = None

    def save(self):
        bad = self.invalid()
        if bad:
            messagebox.showerror("Textes de Mivuu", "Corrige d'abord le texte en rouge (%s)." % ", ".join(bad))
            return False
        path = self.path
        if not path:
            path = filedialog.asksaveasfilename(title="Enregistrer dans 3ds/Mivuu", initialfile="lang.txt", defaultextension=".txt")
            if not path:
                return False
        text = dump(self.changes, self.other)
        try:
            save_file(path, text)
        except OSError as e:
            messagebox.showerror("Textes de Mivuu", "Enregistrement impossible :\n%s" % e)
            return False
        self.path, self.saved = path, text
        self.status()
        self.count.configure(text="Enregistré. Relance Mivuu pour voir le résultat.")
        return True

    def close(self):
        if self.may_leave():
            self.root.destroy()


# ------------------------------------------------------------------ textes et police, générés par tools/generer.py
BASE = [  # partie, allemand (sert de clé), anglais, français
    ('Général', '"Link kopieren" und hier einfügen.', 'choose "Copy Link" and paste it here.', '« Copier le lien » et colle-le ici.'),
    ('Général', '%d Punkte%s', '%d points%s', '%d points%s'),
    ('Général', '%d Spiele', '%d games', '%d jeux'),
    ('Textuu', '%d ausgewählt', '%d selected', '%d sélectionnés'),
    ('Textuu', '%d mal ersetzt', 'Replaced %d times', 'Remplacements : %d'),
    ('Carduu / Pulsuu', '%d spielen gerade', '%d playing now', '%d en train de jouer'),
    ('Général', '%d von %d Erfolgen', '%d of %d achievements', '%d succès sur %d'),
    ('Général', '%d von %d Erfolgen, %d von %d Punkten', '%d of %d achievements, %d of %d points', '%d succès sur %d, %d points sur %d'),
    ('Général', '%d von %d Teilen, %d Punkte', '%d of %d parts, %d points', '%d éléments sur %d, %d points'),
    ('Textuu', '%ld Bytes', '%ld bytes', '%ld octets'),
    ('Textuu', '%ld KB', '%ld KB', '%ld Ko'),
    ('Général', '%lu mal', '%lu times', '%lu fois'),
    ('Musique', '%s%s%d Songs', '%s%s%d songs', '%s%s%d titres'),
    ('Musique', '%s%s1 Song', '%s%s1 song', '%s%s1 titre'),
    ('Carduu / Pulsuu', '%u Erfolge', '%u achievements', '%u succès'),
    ('Général', '%u Min.', '%u min', '%u min'),
    ('Général', '%u Std. %u Min.', '%u h %u min', '%u h %u min'),
    ('Carduu / Pulsuu', '%u Std. gespielt', '%u h played', '%u h de jeu'),
    ('Général', '(Bild oder Datei)', '(picture or file)', '(image ou fichier)'),
    ('Général', ', lädt', ', charging', ', en charge'),
    ('Général', ', verpassbar', ', missable', ', manquable'),
    ('Général', '1 Spiel', '1 game', '1 jeu'),
    ('Général', '1 Treffer', '1 result', '1 résultat'),
    ('Carduu / Pulsuu', '1 spielt gerade', '1 playing now', '1 en train de jouer'),
    ('Général', '3DS neu starten', 'Restart the 3DS', 'Redémarrer la 3DS'),
    ('Textuu', '3DS-Tastatur', '3DS keyboard', 'Clavier de la 3DS'),
    ('Général', 'API-Key von SteamGridDB', 'API key from SteamGridDB', 'Clé API de SteamGridDB'),
    ('Général', 'API-Key von steamgriddb.com', 'API key from steamgriddb.com', 'Clé API de steamgriddb.com'),
    ('Général', 'API-Key wird nicht akzeptiert', 'API key not accepted', 'Clé API refusée'),
    ('Général', 'Abbrechen', 'Cancel', 'Annuler'),
    ('Général', 'Abgebrochen', 'Cancelled', 'Annulé'),
    ('Général', 'Abgemeldet', 'Signed out', 'Déconnecté'),
    ('Général', 'Akku', 'Battery', 'Batterie'),
    ('Général', 'Aktiv', 'Active', 'Actif'),
    ('Général', 'Aktiv ab dem nächsten Neustart.', 'Active after the next restart.', 'Actif après le prochain redémarrage.'),
    ('Général', 'Aktualisieren', 'Refresh', 'Actualiser'),
    ('Musique', 'Alben werden gelesen ... %d', 'Reading albums ... %d', 'Lecture des albums ... %d'),
    ('Général', 'Alle Bilder holen', 'Get all images', 'Récupérer toutes les images'),
    ('Notuu', 'Alle Plätze sind voll, lösch erst eine Notiz', 'All slots are full, delete a note first', "Tout est plein, supprime d'abord une note"),
    ('Textuu', 'Alles auswählen', 'Select all', 'Tout sélectionner'),
    ('Général', 'Alles bereit!', 'All set!', 'Tout est prêt !'),
    ('Textuu', 'Alles ersetzen ...', 'Replace all ...', 'Tout remplacer ...'),
    ('Général', 'Alles wie vorher', 'Everything as before', 'Tout redevient comme avant'),
    ('Général', 'Am PC oder Handy einfügen', 'Paste on a PC or phone', 'Coller depuis un PC ou téléphone'),
    ('Général', 'Am PC oder Handy: discord.com/activate', 'On a PC or phone: discord.com/activate', 'Sur PC ou téléphone : discord.com/activate'),
    ('Général', 'Am einfachsten, gleiches WLAN nötig', 'Easiest, needs the same Wi-Fi', 'Le plus simple, même Wi-Fi requis'),
    ('Général', 'Am öftesten gestartet', 'Most launched', 'Le plus souvent lancé'),
    ('Général', 'An', 'On', 'Activé'),
    ('Général', 'An ab dem nächsten Neustart', 'On after the next restart', 'Actif au prochain redémarrage'),
    ('Général', 'Andere Module in /luma: siehe README', 'Other modules in /luma: see README', 'Autres modules dans /luma : voir README'),
    ('Général', 'Andere sehen Mii, Name, Land, 3 Spiele,', 'Others see your Mii, name, country, 3 games,', 'Les autres voient Mii, nom, pays, 3 jeux,'),
    ('Général', 'Anderer Kanal', 'Other channel', 'Autre salon'),
    ('Général', 'Anderes Mii aussuchen', 'Pick another Mii', 'Choisir un autre Mii'),
    ('Général', 'Anderes Spiel', 'Other game', 'Autre jeu'),
    ('Général', 'Anderes Spiel (%d/%d)', 'Other game (%d/%d)', 'Autre jeu (%d/%d)'),
    ('Général', 'Angemeldet!', 'Signed in!', 'Connecté !'),
    ('Général', 'Animation gespeichert!', 'Animation saved!', 'Animation enregistrée !'),
    ('Général', 'Animiert', 'Animated', 'Animées'),
    ('Général', 'Anleitung in der README', 'Instructions in the README', 'Instructions dans le README'),
    ('Général', 'Anmelden', 'Sign in', 'Connexion'),
    ('Discord', 'Anmeldung abgelehnt', 'Sign-in was declined', 'Connexion refusée'),
    ('Notuu', 'Anpinnen', 'Pin to HOME', 'Épingler'),
    ('Général', 'Antippen zum Aktualisieren', 'Tap to update', 'Toucher pour mettre à jour'),
    ('Général', 'Antippen zum Einschalten', 'Tap to turn on', 'Toucher pour activer'),
    ('Général', 'Antippen zum Umschalten', 'Tap to switch', 'Toucher pour basculer'),
    ('Général', 'Antippen zum Ändern', 'Tap to change', 'Toucher pour modifier'),
    ('Carduu / Pulsuu', 'Argentinien', 'Argentina', 'Argentine'),
    ('Général', 'Aus', 'Off', 'Désactivé'),
    ('Général', 'Aus dem Ordner nehmen', 'Take out of folder', 'Sortir du dossier'),
    ('Général', 'Aus der Freundesliste', 'From the Friend List', "Depuis la liste d'amis"),
    ('Général', 'Aus, antippen zum Einschalten', 'Off, tap to turn on', 'Désactivé, toucher pour activer'),
    ('Général', 'Ausschalten', 'Turn off', 'Désactiver'),
    ('Général', 'Aussehen', 'Look', 'Apparence'),
    ('Carduu / Pulsuu', 'Australien', 'Australia', 'Australie'),
    ('Général', 'Auswählen', 'Select', 'Choisir'),
    ('Général', 'Autostart', 'Autostart', 'Démarrage auto'),
    ('Général', 'Autostart ausschalten', 'Turn autostart off', 'Désactiver le démarrage auto'),
    ('Général', 'Autostart und HOME-Taste', 'Autostart and HOME Button', 'Démarrage auto et bouton HOME'),
    ('Notuu', 'Bearbeiten', 'Edit', 'Modifier'),
    ('Général', 'Bei Discord anmelden', 'Sign in to Discord', 'Se connecter à Discord'),
    ('Carduu / Pulsuu', 'Belgien', 'Belgium', 'Belgique'),
    ('Général', 'Bild', 'Picture', 'Image'),
    ('Général', 'Bild auswählen', 'Choose picture', 'Choisir une image'),
    ('Général', 'Bild von SteamGridDB', 'Image from SteamGridDB', 'Image de SteamGridDB'),
    ('Général', 'Bild zu einem Spiel von SteamGridDB', 'Image for a game from SteamGridDB', "Image d'un jeu depuis SteamGridDB"),
    ('Général', 'Bilder zurücksetzen', 'Reset images', 'Réinitialiser les images'),
    ('Discord', 'Bitte neu bei Discord anmelden', 'Please sign in to Discord again', 'Reconnecte-toi à Discord'),
    ('Général', 'Bitte nicht ausschalten', 'Please do not turn off', 'Ne pas éteindre'),
    ('Général', 'Blatt', 'Leaf', 'Feuille'),
    ('Général', 'Blitz', 'Lightning', 'Éclair'),
    ('Général', 'Bot-Token der App', 'Bot token of the app', "Token du bot de l'application"),
    ('Carduu / Pulsuu', 'Brasilien', 'Brazil', 'Brésil'),
    ('Général', 'Braucht Luma3DS 13.5 oder neuer', 'Needs Luma3DS 13.5 or newer', 'Nécessite Luma3DS 13.5 ou plus récent'),
    ('Carduu / Pulsuu', 'Bulgarien', 'Bulgaria', 'Bulgarie'),
    ('Carduu / Pulsuu', 'Carduu  ·  %d Karten', 'Carduu  ·  %d cards', 'Carduu  ·  %d cartes'),
    ('Carduu / Pulsuu', 'Carduu  ·  1 Karte', 'Carduu  ·  1 card', 'Carduu  ·  1 carte'),
    ('Général', 'Carduu und Pulsuu', 'Carduu and Pulsuu', 'Carduu et Pulsuu'),
    ('Général', 'Chatte mit deinem eigenen Konto.', 'Chat with your own account.', 'Discute avec ton propre compte.'),
    ('Carduu / Pulsuu', 'Chile', 'Chile', 'Chili'),
    ('Carduu / Pulsuu', 'China', 'China', 'Chine'),
    ('Général', 'Client ID der App', 'Client ID of the app', "Client ID de l'application"),
    ('Général', 'Client ID, Secret und Bot-Token fehlen noch', 'Client ID, secret and bot token are still missing', 'Client ID, secret ou token manquant'),
    ('Général', 'Client Secret der App', 'Client secret of the app', "Client secret de l'application"),
    ('Général', 'Controller', 'Controller', 'Manette'),
    ('Carduu / Pulsuu', 'Costa Rica', 'Costa Rica', 'Costa Rica'),
    ('Général', 'Cover', 'Cover', 'Jaquettes'),
    ('Général', 'Cover ändern', 'Change cover', 'Changer la jaquette'),
    ('Général', 'Cover, Hintergründe und Logos', 'Covers, backgrounds and logos', 'Jaquettes, fonds et logos'),
    ('Général', 'Cover, Ordner und Einstellungen bleiben.', 'Covers, folders and settings stay.', 'Jaquettes, dossiers et réglages restent.'),
    ('Général', 'Dafür gibt es keine Bilder', 'There are no images for this', 'Aucune image pour cela'),
    ('Général', 'Danach ist alles aktiv', 'Then everything is active', 'Ensuite, tout sera actif'),
    ('Général', 'Danach startet Mivuu neu', 'Mivuu restarts afterwards', 'Mivuu redémarre ensuite'),
    ('Général', 'Dann starten Spiele sofort wieder', 'Then games will launch again', 'Les jeux se lanceront à nouveau'),
    ('Général', 'Dark Mode', 'Dark Mode', 'Mode sombre'),
    ('Général', 'Dark Mode ist an', 'Dark Mode is on', 'Le mode sombre est activé'),
    ('Général', 'Das Bild ist nicht animiert oder defekt', 'This image is not animated or is broken', 'Image non animée ou endommagée'),
    ('Général', 'Das Bild ist zu groß für den 3DS', 'This image is too big for the 3DS', 'Image trop grande pour la 3DS'),
    ('Général', 'Das Bild kommt von Pretendo oder Nintendo.', 'The image comes from Pretendo or Nintendo.', "L'image vient de Pretendo ou Nintendo."),
    ('Général', 'Das Mii konnte nicht gelesen werden', 'Could not read this Mii', 'Impossible de lire ce Mii'),
    ('Discord', 'Das erlaubt Discord hier nicht', 'Discord does not allow this here', "Discord ne l'autorise pas ici"),
    ('Général', 'Das hat nicht geklappt, WLAN an?', 'That did not work, is Wi-Fi on?', 'Échec, le Wi-Fi est-il activé ?'),
    ('Textuu', 'Das ist keine Textdatei', 'This is not a text file', "Ce n'est pas un fichier texte"),
    ('Général', 'Das ist keine gültige Kanal-ID', 'That is not a valid channel ID', 'ID de salon non valide'),
    ('Textuu', 'Datei ist zu groß', 'File is too big', 'Fichier trop volumineux'),
    ('Textuu', 'Datei schließen', 'Close file', 'Fermer le fichier'),
    ('Textuu', 'Datum und Uhrzeit', 'Date and time', 'Date et heure'),
    ('Général', 'Dauert zwei Minuten', 'Takes two minutes', 'Prend deux minutes'),
    ('Général', 'Defekt', 'Broken', 'Illisible'),
    ('Général', 'Dein %d', 'Your %d', 'Ton année %d'),
    ('Général', 'Dein Luma3DS ist zu alt', 'Your Luma3DS is too old', 'Ton Luma3DS est trop ancien'),
    ('Général', 'Dein Mii', 'Your Mii', 'Ton Mii'),
    ('Général', 'Deine Freunde und eigene Einträge', 'Your friends and your own entries', 'Tes amis et tes propres entrées'),
    ('Carduu / Pulsuu', 'Deine Karte', 'Your card', 'Ta carte'),
    ('Carduu / Pulsuu', 'Deine Karte ist gelöscht', 'Your card is deleted', 'Ta carte est supprimée'),
    ('Général', 'Deine Karte wird gelöscht ...', 'Deleting your card ...', 'Suppression de ta carte ...'),
    ('Général', 'Deine Reihenfolge ist zurück', 'Your order is back', 'Ton ordre est rétabli'),
    ('Général', 'Deine alte Karte wird noch gelöscht', 'Your old card is still being deleted', 'Ancienne carte en cours de suppression'),
    ('Textuu', 'Den Namen gibt es hier schon', 'That name already exists here', 'Ce nom existe déjà ici'),
    ('Général', 'Der 3DS gibt den Spielverlauf nicht her', 'The 3DS will not share the play history', "La 3DS ne donne pas l'historique de jeu"),
    ('Général', 'Der 3DS startet jetzt neu.', 'The 3DS will now restart.', 'La 3DS va redémarrer.'),
    ('Général', 'Der Autostart braucht Luma3DS 13.5,', 'Autostart needs Luma3DS 13.5,', 'Le démarrage auto exige Luma3DS 13.5,'),
    ('Discord', 'Der Code ist abgelaufen', 'The code has expired', 'Le code a expiré'),
    ('Textuu', 'Der Name ist zu lang', 'The name is too long', 'Le nom est trop long'),
    ('Général', 'Der Ordner ist leer', 'This folder is empty', 'Le dossier est vide'),
    ('Textuu', 'Der Text ist zu lang', 'The text is too long', 'Le texte est trop long'),
    ('Carduu / Pulsuu', 'Deutschland', 'Germany', 'Allemagne'),
    ('Général', 'Dezember', 'December', 'Décembre'),
    ('Général', 'Diamant', 'Diamond', 'Diamant'),
    ('Général', 'Die Datei kam beschädigt an', 'The file arrived damaged', 'Le fichier reçu est endommagé'),
    ('Textuu', 'Die Datei lässt sich nicht öffnen', "This file can't be opened", "Impossible d'ouvrir ce fichier"),
    ('Musique', 'Die Musik lässt sich nicht abspielen', "This music can't be played", 'Impossible de lire cette musique'),
    ('Général', 'Die Spielkarte fehlt', 'The game card is missing', 'La carte de jeu est absente'),
    ('Notuu', 'Die Zeichnung lässt sich nicht öffnen', "This drawing can't be opened", "Impossible d'ouvrir ce dessin"),
    ('Général', 'Dienstag', 'Tuesday', 'Mardi'),
    ('Musique', 'Diese Dateien kann Mivuu nicht abspielen', "Mivuu can't play these files", 'Mivuu ne peut pas lire ces fichiers'),
    ('Général', 'Diese Freunde bitte im Original löschen', 'Please delete these friends in the original app', "Supprime ces amis dans l'app d'origine"),
    ('Textuu', 'Dieser Name geht leider nicht', "That name isn't allowed", "Ce nom n'est pas autorisé"),
    ('Discord', 'Discord antwortet nicht', 'Discord is not responding', 'Discord ne répond pas'),
    ('Discord', 'Discord nimmt die App-Daten nicht an', 'Discord rejects the app details', "Discord refuse les données de l'application"),
    ('Général', 'Discord-Kanal', 'Discord channel', 'Salon Discord'),
    ('Général', 'Discord-Kanäle', 'Discord channels', 'Salons Discord'),
    ('Discord', 'Discord-Limit erreicht, später weiter', 'Discord limit reached, try later', 'Limite Discord atteinte, réessaie plus tard'),
    ('Général', 'Donnerstag', 'Thursday', 'Jeudi'),
    ('Général', 'Dort diesen Code eingeben.', 'Enter this code there.', 'Saisis-y ce code.'),
    ('Général', 'Downloads, neue Spiele, eigene News', 'Downloads, new games, your own news', 'Téléchargements, nouveaux jeux, tes infos'),
    ('Général', 'Du bist auf den Nintendo-Servern', 'You are on the Nintendo servers', 'Tu es sur les serveurs Nintendo'),
    ('Général', 'Du bist auf den Pretendo-Servern', 'You are on the Pretendo servers', 'Tu es sur les serveurs Pretendo'),
    ('Général', 'Du bist dabei!', "You're in!", 'Tu participes !'),
    ('Général', 'Du brauchst dort "Kanäle verwalten".', 'You need "Manage Channels" there.', 'Il te faut « Gérer les salons ».'),
    ('Général', 'Du hast Mivuu %s. Größe: %.1f MB', 'You have Mivuu %s. Size: %.1f MB', 'Tu as Mivuu %s. Taille : %.1f Mo'),
    ('Général', 'Du hast die neueste Version.', 'You have the latest version.', 'Tu as la dernière version.'),
    ('Général', 'Du kannst es jederzeit ändern.', 'You can change it at any time.', 'Modifiable à tout moment.'),
    ('Général', 'Du schreibst als %s', 'Writing as %s', 'Tu écris en tant que %s'),
    ('Général', 'Dunkel, gut für abends', 'Dark, nice for evenings', 'Sombre, idéal le soir'),
    ('Carduu / Pulsuu', 'Dänemark', 'Denmark', 'Danemark'),
    ('Carduu / Pulsuu', 'Ecuador', 'Ecuador', 'Équateur'),
    ('Musique', 'Eigene Alben: Ordner nach 3ds/Mivuu/music', 'Your albums: folders in 3ds/Mivuu/music', 'Tes albums : dossiers dans 3ds/Mivuu/music'),
    ('Général', 'Eigene Firmware in /luma: siehe README', 'Custom firmware in /luma: see README', 'Firmware perso dans /luma : voir README'),
    ('Général', 'Eigene News', 'Your news', 'Tes infos'),
    ('Général', 'Eigenes Bild', 'Your own image', 'Image perso'),
    ('Général', 'Eigenes Bild (avatar.png)', 'Your own image (avatar.png)', 'Image perso (avatar.png)'),
    ('Général', 'Einen Moment noch ...', 'One moment ...', 'Encore un instant ...'),
    ('Textuu', 'Einfügen', 'Paste', 'Coller'),
    ('Musique', 'Eingebaute Musik', 'Built-in music', 'Musique intégrée'),
    ('Général', 'Eingeschaltet!', 'Turned on!', 'Activé !'),
    ('Général', 'Einmal nötig: eine App bei Discord anlegen.', 'Needed once: create an app on Discord.', 'À faire une fois : créer une app sur Discord.'),
    ('Général', 'Einrichtung nochmal starten', 'Run setup again', 'Relancer la configuration'),
    ('Général', 'Einschalten', 'Turn on', 'Activer'),
    ('Carduu / Pulsuu', 'Einstellen', 'Settings', 'Réglages'),
    ('Général', 'Einstellungen', 'Settings', 'Réglages'),
    ('Musique', 'Einzelne Songs', 'Single songs', 'Titres seuls'),
    ('Général', 'Entfernen', 'Remove', 'Retirer'),
    ('Général', 'Erfolge', 'Achievements', 'Succès'),
    ('Général', 'Erfolge ansehen', 'View achievements', 'Voir les succès'),
    ('Général', 'Erfolge in Spielen', 'Achievements in games', 'Succès dans les jeux'),
    ('Textuu', 'Ersetzen durch', 'Replace with', 'Remplacer par'),
    ('Général', 'Erst "3DS Achievements" installieren, siehe README', 'Install "3DS Achievements" first, see README', 'Installe 3DS Achievements, voir README'),
    ('Textuu', 'Erst Text auswählen: L halten', 'Select text first: hold L', "Sélectionne d'abord : maintiens L"),
    ('Carduu / Pulsuu', 'Estland', 'Estonia', 'Estonie'),
    ('Général', 'Farben oder ein Bild zu einem Spiel', 'Colors or an image for a game', "Couleurs ou image d'un jeu"),
    ('Général', 'Februar', 'February', 'Février'),
    ('Général', 'Fehlt', 'Missing', 'Manquante'),
    ('Général', 'Fertig', 'Done', 'Terminé'),
    ('Général', 'Fertig!', 'Done!', 'Terminé !'),
    ('Général', 'Fertig: %d Bilder geladen', 'Done: %d images loaded', 'Terminé : %d images chargées'),
    ('Carduu / Pulsuu', 'Finnland', 'Finland', 'Finlande'),
    ('Général', 'Flamme', 'Flame', 'Flamme'),
    ('Carduu / Pulsuu', 'Frankreich', 'France', 'France'),
    ('Général', 'Freigeschaltet, %d Punkte', 'Unlocked, %d points', 'Débloqué, %d points'),
    ('Général', 'Freitag', 'Friday', 'Vendredi'),
    ('Amis', 'Freund', 'Friend', 'Ami'),
    ('Général', 'Freunde', 'Friends', 'Amis'),
    ('Général', 'Freunde auf Pretendo und eigene Einträge', 'Friends on Pretendo and your own entries', 'Amis sur Pretendo et tes propres entrées'),
    ('Général', 'Freunde bei Nintendo und eigene Einträge', 'Friends on Nintendo and your own entries', 'Amis sur Nintendo et tes propres entrées'),
    ('Accueil', 'Freundesliste', 'Friend List', "Liste d'amis"),
    ('Général', 'Für Cover, Hintergründe, Logos und Themes.', 'For covers, backgrounds, logos and themes.', 'Pour jaquettes, fonds, logos et thèmes.'),
    ('Général', 'Geht auch mit SELECT', 'Also works with SELECT', 'Marche aussi avec SELECT'),
    ('Général', 'Geht hier nicht', 'Not available here', 'Indisponible ici'),
    ('Textuu', 'Geht nur bei Textdateien', 'Only works with text files', 'Fichiers texte uniquement'),
    ('Général', 'Geht später in den Einstellungen', 'You can do this later in Settings', 'Possible plus tard dans les réglages'),
    ('Général', 'Gelöschtes Spiel', 'Deleted game', 'Jeu supprimé'),
    ('Carduu / Pulsuu', 'Gemeldet und entfernt', 'Reported and removed', 'Signalé et retiré'),
    ('Juxt', 'Gerade keine Posts', 'No posts right now', "Aucun post pour l'instant"),
    ('Carduu / Pulsuu', 'Gerade spielt niemand', 'Nobody is playing right now', 'Personne ne joue'),
    ('Général', 'Gespeichert', 'Saved', 'Enregistrée'),
    ('Général', 'Gespeichert!', 'Saved!', 'Enregistré !'),
    ('Carduu / Pulsuu', 'Getroffen am %s', 'Met on %s', 'Rencontré le %s'),
    ('Général', 'GitHub antwortet gerade nicht', 'GitHub is not responding right now', "GitHub ne répond pas pour l'instant"),
    ('Général', 'Gleich nochmal versuchen', 'Try again in a moment', 'Réessaie dans un instant'),
    ('Carduu / Pulsuu', 'Griechenland', 'Greece', 'Grèce'),
    ('Carduu / Pulsuu', 'Großbritannien', 'United Kingdom', 'Royaume-Uni'),
    ('Général', 'HOME im Spiel startet neu und führt hierher.', 'HOME in a game restarts and leads here.', 'HOME en jeu redémarre et ramène ici.'),
    ('Général', 'Hallo', 'Hello', 'Bonjour'),
    ('Général', 'Hallo!', 'Hello!', 'Bonjour !'),
    ('Général', 'Hat nicht geklappt', 'That did not work', 'Échec'),
    ('Général', 'Hell oder dunkel?', 'Light or dark?', 'Clair ou sombre ?'),
    ('Général', 'Hell und perlig', 'Bright and pearly', 'Clair et nacré'),
    ('Général', 'Helligkeit', 'Brightness', 'Luminosité'),
    ('Général', 'Herz', 'Heart', 'Cœur'),
    ('Général', 'Hier eintippen', 'Type it here', 'Saisir ici'),
    ('Textuu', 'Hier ist noch nichts', 'Nothing here yet', "Rien ici pour l'instant"),
    ('Général', 'Himmel', 'Sky', 'Ciel'),
    ('Général', 'Hintergrund ändern', 'Change background', 'Changer le fond'),
    ('Général', 'Hintergründe', 'Backgrounds', 'Fonds'),
    ('Général', 'Hoch / Runter: ältere Nachrichten', 'Up / Down: older messages', 'Haut / Bas : messages plus anciens'),
    ('Carduu / Pulsuu', 'Hongkong', 'Hong Kong', 'Hong Kong'),
    ('Général', 'Im Browser am PC oder Handy öffnen', 'Open in a browser on a PC or phone', 'À ouvrir sur PC ou téléphone'),
    ('Général', 'Im Schnitt %s pro Spieltag', '%s per day on average', 'En moyenne %s par jour de jeu'),
    ('Général', 'In diesem Jahr war nichts', 'Nothing this year', 'Rien cette année-là'),
    ('Général', 'In einen Ordner legen', 'Put in a folder', 'Ranger dans un dossier'),
    ('Général', 'In welchen Ordner?', 'Which folder?', 'Dans quel dossier ?'),
    ('Carduu / Pulsuu', 'Indien', 'India', 'Inde'),
    ('Accueil', 'Internetbrowser', 'Internet Browser', 'Navigateur Internet'),
    ('Carduu / Pulsuu', 'Irland', 'Ireland', 'Irlande'),
    ('Carduu / Pulsuu', 'Israel', 'Israel', 'Israël'),
    ('Carduu / Pulsuu', 'Italien', 'Italy', 'Italie'),
    ('Général', 'Jahr danach', 'Next year', 'Suivante'),
    ('Général', 'Jahr davor', 'Last year', 'Précédente'),
    ('Général', 'Jahresrückblick', 'Year in review', "Bilan de l'année"),
    ('Général', 'Januar', 'January', 'Janvier'),
    ('Carduu / Pulsuu', 'Japan', 'Japan', 'Japon'),
    ('Général', 'Jetzt aktualisieren', 'Update now', 'Mettre à jour'),
    ('Général', 'Juli', 'July', 'Juillet'),
    ('Général', 'Juni', 'June', 'Juin'),
    ('Juxt', 'Juxt antwortet nicht', 'Juxt is not responding', 'Juxt ne répond pas'),
    ('Juxt', 'Juxt-Limit erreicht', 'Juxt limit reached', 'Limite Juxt atteinte'),
    ('Général', 'Juxt-Posts', 'Juxt posts', 'Posts Juxt'),
    ('Général', 'Kachel halten: verschieben', 'Hold a tile: move it', 'Maintenir une tuile : la déplacer'),
    ('Notuu', 'Kachel kleiner', 'Smaller tile', 'Réduire tuile'),
    ('Général', 'Kachel verschieben', 'Move tile', 'Déplacer la tuile'),
    ('Notuu', 'Kachel weg', 'Remove tile', 'Retirer tuile'),
    ('Carduu / Pulsuu', 'Kanada', 'Canada', 'Canada'),
    ('Général', 'Kanal', 'Channel', 'Salon'),
    ('Général', 'Kanal hinzufügen', 'Add channel', 'Ajouter un salon'),
    ('Discord', 'Kanal nicht verknüpfbar, Rechte prüfen', 'Cannot link channel, check permissions', 'Salon non liable, vérifie les droits'),
    ('Général', 'Kanal-ID', 'Channel ID', 'ID du salon'),
    ('Général', 'Kann man jederzeit rückgängig machen', 'You can undo this at any time', 'Annulable à tout moment'),
    ('Carduu / Pulsuu', 'Karte', 'Card', 'Carte'),
    ('Général', 'Karte nicht lesbar', 'Card not readable', 'Carte illisible'),
    ('Général', 'Karte teilen und andere treffen', 'Share your card and meet others', "Partage ta carte et rencontre d'autres joueurs"),
    ('Général', 'Karten anderer Spieler', 'Cards of other players', 'Cartes des autres joueurs'),
    ('Général', 'Karten ansehen', 'View cards', 'Voir les cartes'),
    ('Carduu / Pulsuu', 'Kein Mii gefunden', 'No Mii found', 'Aucun Mii trouvé'),
    ('Général', 'Kein Mii gefunden, hier aussuchen', 'No Mii found, pick one here', 'Aucun Mii trouvé, choisis-en un ici'),
    ('Général', 'Kein Spielverlauf', 'No play history', 'Aucun historique de jeu'),
    ('Général', 'Kein Ton', 'No sound', 'Aucun son'),
    ('Général', 'Kein Ton: DSP-Firmware fehlt (siehe README)', 'No sound: DSP firmware missing (see README)', 'Pas de son : firmware DSP absent'),
    ('Général', 'Kein Treffer', 'No results', 'Aucun résultat'),
    ('Général', 'Keine Erfolge', 'No achievements', 'Aucun succès'),
    ('Général', 'Keine Musik', 'No music', 'Aucune musique'),
    ('Accueil', 'Keine Spielkarte', 'No game card', 'Pas de carte de jeu'),
    ('Juxt', 'Keine Verbindung', 'No connection', 'Aucune connexion'),
    ('Général', 'Key: steamgriddb.com > Einstellungen > API', 'Key: steamgriddb.com > Preferences > API', 'Clé : steamgriddb.com > Preferences > API'),
    ('Général', 'Kirschblüte', 'Cherry blossom', 'Fleur de cerisier'),
    ('Notuu', 'Kleine Kachel', 'Small tile', 'Petite tuile'),
    ('Carduu / Pulsuu', 'Kolumbien', 'Colombia', 'Colombie'),
    ('Général', 'Kommt bald', 'Coming soon', 'Bientôt disponible'),
    ('Textuu', 'Kopieren', 'Copy', 'Copier'),
    ('Général', 'Kopieren klappt nicht, SD-Karte voll?', 'Could not copy, SD card full?', 'Copie impossible, carte SD pleine ?'),
    ('Textuu', 'Kopiert', 'Copied', 'Copié'),
    ('Carduu / Pulsuu', 'Kroatien', 'Croatia', 'Croatie'),
    ('Général', 'Krone', 'Crown', 'Couronne'),
    ('Général', 'L / R: %d von %d', 'L / R: %d of %d', 'L / R : %d sur %d'),
    ('Général', 'L: Discord-Chat     R: Freunde', 'L: Discord chat     R: Friends', 'L : chat Discord     R : amis'),
    ('Général', 'Lade Bilder ...', 'Loading images ...', 'Chargement des images ...'),
    ('Général', 'Lade Freunde ...', 'Loading friends ...', 'Chargement des amis ...'),
    ('Général', 'Land: nicht zeigen', 'Country: hidden', 'Pays : masqué'),
    ('Général', 'Land: zeigen', 'Country: shown', 'Pays : affiché'),
    ('Général', 'Lavendel', 'Lavender', 'Lavande'),
    ('Carduu / Pulsuu', 'Lettland', 'Latvia', 'Lettonie'),
    ('Général', 'Letzter HOME-Code: %s', 'Last HOME code: %s', 'Dernier code HOME : %s'),
    ('Général', 'Lieblingsmonat', 'Favorite month', 'Mois préféré'),
    ('Notuu', 'Liegt jetzt auf dem Homescreen', 'Now on your HOME screen', "Ajouté à l'écran d'accueil"),
    ('Général', 'Liegt jetzt auf der Hauptseite', 'Now on the main page', 'De retour sur la page principale'),
    ('Général', 'Light Mode', 'Light Mode', 'Mode clair'),
    ('Général', 'Light Mode ist an', 'Light Mode is on', 'Le mode clair est activé'),
    ('Général', 'Links / Rechts: %d %%', 'Left / Right: %d %%', 'Gauche / Droite : %d %%'),
    ('Carduu / Pulsuu', 'Litauen', 'Lithuania', 'Lituanie'),
    ('Général', 'Logo ändern', 'Change logo', 'Changer le logo'),
    ('Notuu', 'Los', 'Go', 'OK'),
    ('Général', "Los geht's", "Let's go", "C'est parti"),
    ('Général', 'Luma updaten', 'Update Luma', 'Mettre à jour Luma'),
    ('Général', 'Luma-Einstellungen nicht gefunden', 'Luma settings not found', 'Réglages de Luma introuvables'),
    ('Général', 'Luma-Einstellungen nicht änderbar', 'Could not change Luma settings', 'Réglages de Luma non modifiables'),
    ('Carduu / Pulsuu', 'Luxemburg', 'Luxembourg', 'Luxembourg'),
    ('Général', 'Lädt ...', 'Loading ...', 'Chargement ...'),
    ('Général', 'Längste Session', 'Longest session', 'Plus longue session'),
    ('Général', 'Läuft noch nicht, 3DS neu starten', 'Not running yet, restart the 3DS', 'Pas encore lancé, redémarre la 3DS'),
    ('Général', 'Läuft, antippen zum Stoppen', 'Running, tap to stop', 'En cours, toucher pour arrêter'),
    ('Général', 'Löschen', 'Delete', 'Supprimer'),
    ('Général', 'Löscht deine Karte vom Server', 'Deletes your card from the server', 'Supprime ta carte du serveur'),
    ('Carduu / Pulsuu', 'Mach mit, dann triffst du andere.', 'Join in to meet others.', "Participe pour rencontrer d'autres joueurs."),
    ('Général', 'Mai', 'May', 'Mai'),
    ('Carduu / Pulsuu', 'Malaysia', 'Malaysia', 'Malaisie'),
    ('Carduu / Pulsuu', 'Malta', 'Malta', 'Malte'),
    ('Général', 'Mehr Bild-Widgets gehen nicht', 'No more picture widgets possible', 'Plus de widget image possible'),
    ('Général', 'Mehr Ordner gehen nicht', 'No more folders possible', 'Plus de dossier possible'),
    ('Général', 'Mehr dazu in der App 3DS Achievements', 'More in the 3DS Achievements app', "Plus d'infos dans l'app 3DS Achievements"),
    ('Général', 'Mehrere Treffer', 'Several results', 'Plusieurs résultats'),
    ('Général', 'Mein Mii nehmen', 'Use my Mii', 'Utiliser mon Mii'),
    ('Général', 'Meine Reihenfolge', 'My order', 'Mon ordre'),
    ('Carduu / Pulsuu', 'Meistgespielt', 'Most played', 'Le plus joué'),
    ('Carduu / Pulsuu', 'Melden', 'Report', 'Signaler'),
    ('Général', 'Menü', 'Menu', 'Menu'),
    ('Carduu / Pulsuu', 'Mexiko', 'Mexico', 'Mexique'),
    ('Général', 'Mii auswählen', 'Choose Mii', 'Choisir un Mii'),
    ('Général', 'Minze', 'Mint', 'Menthe'),
    ('Général', 'Mitmachen', 'Join', 'Participer'),
    ('Général', 'Mitteilungen', 'Notifications', 'Notifications'),
    ('Général', 'Mittwoch', 'Wednesday', 'Mercredi'),
    ('Général', 'Mivuu %s ist da!', 'Mivuu %s is here!', 'Mivuu %s est disponible !'),
    ('Général', 'Mivuu %s ist da: X > Einstellungen', 'Mivuu %s is here: X > Settings', 'Mivuu %s est là : X > Réglages'),
    ('Général', 'Mivuu beenden', 'Quit Mivuu', 'Quitter Mivuu'),
    ('Général', 'Mivuu starten', 'Start Mivuu', 'Démarrer Mivuu'),
    ('Général', 'Mivuu startet beim Einschalten.', 'Mivuu starts when you turn on the 3DS.', "Mivuu démarre à l'allumage."),
    ('Général', 'Mivuu startet jetzt neu.', 'Mivuu will now restart.', 'Mivuu va redémarrer.'),
    ('Général', 'Mivuu.3dsx fehlt in 3ds/Mivuu', 'Mivuu.3dsx is missing in 3ds/Mivuu', 'Mivuu.3dsx absent de 3ds/Mivuu'),
    ('Général', 'Modul fehlt, siehe README', 'Module missing, see README', 'Module absent, voir README'),
    ('Général', 'Moment ...', 'One moment ...', 'Un instant ...'),
    ('Général', 'Moment, es werden gerade Bilder geladen', 'One moment, images are still loading', "Un instant, chargement d'images en cours"),
    ('Notuu', 'Moment, es wird noch gespeichert', 'One moment, still saving', 'Un instant, enregistrement en cours'),
    ('Général', 'Montag', 'Monday', 'Lundi'),
    ('Général', 'Musik', 'Music', 'Musique'),
    ('Général', 'März', 'March', 'Mars'),
    ('Général', 'Nach Name', 'By name', 'Par nom'),
    ('Général', 'Nach Spielzeit', 'By playtime', 'Par temps de jeu'),
    ('Général', 'Nach Updates suchen', 'Check for updates', 'Rechercher des mises à jour'),
    ('Général', 'Nachricht', 'Message', 'Message'),
    ('Général', 'Nachricht schreiben', 'Write a message', 'Écrire un message'),
    ('Textuu', 'Name der Datei', 'File name', 'Nom du fichier'),
    ('Général', 'Name vom Freund', "Friend's name", "Nom de l'ami"),
    ('Général', 'Name vom Kanal', 'Channel name', 'Nom du salon'),
    ('Général', 'Name vom Ordner', 'Folder name', 'Nom du dossier'),
    ('Général', 'Name: %s', 'Name: %s', 'Nom : %s'),
    ('Général', 'Nehmen', 'Use', 'Utiliser'),
    ('Général', 'Neu', 'New', 'Nouveau'),
    ('Général', 'Neu installiert: %s', 'Newly installed: %s', 'Nouvellement installé : %s'),
    ('Carduu / Pulsuu', 'Neue Carduu: %s aus %s', 'New Carduu: %s from %s', 'Nouvelle Carduu : %s de %s'),
    ('Carduu / Pulsuu', 'Neue Carduu: %s%s', 'New Carduu: %s%s', 'Nouvelle Carduu : %s%s'),
    ('Textuu', 'Neue Datei', 'New file', 'Nouveau'),
    ('Notuu', 'Neue Notiz', 'New note', 'Nouvelle note'),
    ('Général', 'Neue Suche', 'New search', 'Chercher'),
    ('Notuu', 'Neue Zeichnung', 'New drawing', 'Nouveau dessin'),
    ('Carduu / Pulsuu', 'Neue kommen von selbst, bis zu drei am Tag.', 'New ones arrive on their own, up to three a day.', "Elles arrivent seules, jusqu'à trois par jour."),
    ('Général', 'Neuer Freund', 'New friend', 'Nouvel ami'),
    ('Général', 'Neuer Ordner', 'New folder', 'Nouveau dossier'),
    ('Général', 'Neuer Ordner / Widget', 'New folder / widget', 'Nouveau dossier/widget'),
    ('Général', 'Neueste Version', 'Latest version', 'Dernière version'),
    ('Carduu / Pulsuu', 'Neuseeland', 'New Zealand', 'Nouvelle-Zélande'),
    ('Général', 'Nicht genug Speicher, 3DS neu starten', 'Not enough memory, restart the 3DS', 'Mémoire insuffisante, redémarre la 3DS'),
    ('Général', 'Nicht mehr mitmachen', 'Leave', 'Ne plus participer'),
    ('Textuu', 'Nicht speichern', "Don't save", 'Ne pas enregistrer'),
    ('Général', 'Nichts Animiertes gefunden', 'No animated images found', 'Aucune image animée trouvée'),
    ('Général', 'Nichts gefunden', 'Nothing found', 'Rien trouvé'),
    ('Général', 'Nichts gefunden. Y: anders suchen', 'Nothing found. Y: search again', 'Rien trouvé. Y : autre recherche'),
    ('Général', 'Nichts gespielt', 'Nothing played', 'Rien joué'),
    ('Carduu / Pulsuu', 'Niederlande', 'Netherlands', 'Pays-Bas'),
    ('Général', 'Nimm sie heraus und steck sie neu ein', 'Take it out and insert it again', 'Retire-la et insère-la de nouveau'),
    ('Général', 'Nintendo-Freunde', 'Nintendo friends', 'Amis Nintendo'),
    ('Général', 'Noch keine Freunde', 'No friends yet', "Pas encore d'amis"),
    ('Carduu / Pulsuu', 'Noch keine Karten.', 'No cards yet.', 'Pas encore de cartes.'),
    ('Général', 'Noch keine Nachrichten', 'No messages yet', 'Pas encore de messages'),
    ('Général', 'Noch keiner gewählt', 'None selected yet', 'Aucun choisi'),
    ('Général', 'Noch nicht gespielt', 'Not played yet', 'Jamais joué'),
    ('Général', 'Noch nichts', 'Nothing yet', 'Rien encore'),
    ('Général', 'Noch nichts gespielt', 'Nothing played yet', 'Rien joué'),
    ('Général', 'Noch nichts los', 'Nothing here yet', "Rien pour l'instant"),
    ('Général', 'Nochmal versuchen', 'Try again', 'Réessayer'),
    ('Carduu / Pulsuu', 'Norwegen', 'Norway', 'Norvège'),
    ('Général', 'Notizen dazu', 'Notes about it', 'Notes associées'),
    ('Notuu', 'Notizen und Zeichnungen, auch als Kachel', 'Notes and drawings, also as tiles', 'Notes et dessins, aussi en tuiles'),
    ('Juxt', 'Nur mit Anmeldung', 'Sign-in required', 'Connexion requise'),
    ('Général', 'Offline', 'Offline', 'Hors ligne'),
    ('Général', 'Oktober', 'October', 'Octobre'),
    ('Général', 'Online', 'Online', 'En ligne'),
    ('Général', 'Ordner', 'Folder', 'Dossier'),
    ('Général', 'Ordner auflösen', 'Delete folder', 'Dissoudre le dossier'),
    ('Général', 'Ordner leer', 'Folder empty', 'Dossier vide'),
    ('Général', 'Original', 'Original', 'Appli 3DS'),
    ('Carduu / Pulsuu', 'Panama', 'Panama', 'Panama'),
    ('Général', 'Per Link, am besten am PC oder Handy', 'By link, easiest on a PC or phone', 'Par lien, plus simple sur PC ou téléphone'),
    ('Général', 'Perle', 'Pearl', 'Perle'),
    ('Carduu / Pulsuu', 'Peru', 'Peru', 'Pérou'),
    ('Général', 'Platz %d', 'No. %d', 'N° %d'),
    ('Carduu / Pulsuu', 'Polen', 'Poland', 'Pologne'),
    ('Carduu / Pulsuu', 'Portugal', 'Portugal', 'Portugal'),
    ('Général', 'Posts werden geladen ...', 'Loading posts ...', 'Chargement des posts ...'),
    ('Général', 'Pretendo-Freunde', 'Pretendo friends', 'Amis Pretendo'),
    ('Général', 'Rechtsklick auf den Kanal in Discord,', 'Right-click the channel in Discord,', 'Clic droit sur le salon dans Discord,'),
    ('Carduu / Pulsuu', 'Rumänien', 'Romania', 'Roumanie'),
    ('Carduu / Pulsuu', 'Russland', 'Russia', 'Russie'),
    ('Textuu', 'Rückgängig', 'Undo', 'Annuler'),
    ('Textuu', 'SD-Karte', 'SD card', 'Carte SD'),
    ('Général', 'SD-Karte voll?', 'SD card full?', 'Carte SD pleine ?'),
    ('Général', 'SELECT: Bildart', 'SELECT: Type', 'SELECT : type'),
    ('Textuu', 'SELECT: Umbenennen', 'SELECT: Rename', 'SELECT : renommer'),
    ('Général', 'Sammle Karten von 3DS-Spielern aus aller Welt', 'Collect players from around the world', 'Collectionne des joueurs du monde entier'),
    ('Général', 'Samstag', 'Saturday', 'Samedi'),
    ('Carduu / Pulsuu', 'Saudi-Arabien', 'Saudi Arabia', 'Arabie saoudite'),
    ('Textuu', 'Schneiden', 'Cut', 'Couper'),
    ('Général', 'Schnellmenü', 'Quick menu', 'Menu rapide'),
    ('Général', 'Schreiben', 'Write', 'Écrire'),
    ('Textuu', 'Schriftgröße', 'Text size', 'Taille du texte'),
    ('Général', 'Schritte', 'Steps', 'Pas'),
    ('Général', 'Schritte insgesamt', 'total steps', 'pas au total'),
    ('Carduu / Pulsuu', 'Schweden', 'Sweden', 'Suède'),
    ('Carduu / Pulsuu', 'Schweiz', 'Switzerland', 'Suisse'),
    ('Général', 'Schön, dass du da bist.', 'Nice to have you here.', 'Ravi de te voir ici.'),
    ('Général', 'Selbst eingetragen', 'Added by you', 'Ajouté par toi'),
    ('Général', 'Sende ...', 'Sending ...', 'Envoi ...'),
    ('Carduu / Pulsuu', 'Server nicht erreichbar', 'Server not reachable', 'Serveur injoignable'),
    ('Général', 'Sichere Verbindung', 'Secure connection', 'Connexion sécurisée'),
    ('Général', 'Sichere Verbindung klappt nicht', 'Secure connection failed', 'Échec de la connexion sécurisée'),
    ('Carduu / Pulsuu', 'Sieh, was gerade auf echten 3DS gespielt wird', 'See what the 3DS world is playing', 'À quoi jouent les 3DS du monde entier'),
    ('Carduu / Pulsuu', 'Singapur', 'Singapore', 'Singapour'),
    ('Carduu / Pulsuu', 'Slowakei', 'Slovakia', 'Slovaquie'),
    ('Carduu / Pulsuu', 'Slowenien', 'Slovenia', 'Slovénie'),
    ('Général', 'Sonnenuntergang', 'Sunset', 'Coucher de soleil'),
    ('Général', 'Sonntag', 'Sunday', 'Dimanche'),
    ('Général', 'Sortieren', 'Sort', 'Trier'),
    ('Général', 'Sortieren und suchen', 'Sort and search', 'Trier et rechercher'),
    ('Général', 'Sortiert', 'Sorted', 'Trié'),
    ('Carduu / Pulsuu', 'Spanien', 'Spain', 'Espagne'),
    ('Textuu', 'Speichern', 'Save', 'Enregistrer'),
    ('Textuu', 'Speichern als ...', 'Save as ...', 'Enregistrer sous ...'),
    ('Général', 'Speichern hat nicht geklappt', 'Could not save', "Échec de l'enregistrement"),
    ('Général', 'Speichern klappt nicht, SD-Karte voll?', 'Could not save, SD card full?', "Échec de l'enregistrement, SD pleine ?"),
    ('Général', 'Spiel des Jahres', 'Game of the year', "Jeu de l'année"),
    ('Général', 'Spiel suchen', 'Search for a game', 'Rechercher un jeu'),
    ('Général', 'Spieler', 'Player', 'Joueur'),
    ('Général', 'Spielkarte', 'Game card', 'Carte de jeu'),
    ('Général', 'Spielt %.80s', 'Playing %.80s', 'Joue à %.80s'),
    ('Général', 'Spielzeit und Erfolge. Pulsuu zählt nur,', 'playtime, achievements. Pulsuu only counts', 'temps de jeu et succès. Pulsuu ne compte'),
    ('Général', 'Sprache', 'Language', 'Langue'),
    ('Général', 'Später', 'Later', 'Plus tard'),
    ('Général', 'Starte Netzwerk', 'Starting network', 'Démarrage du réseau'),
    ('Général', 'Statisch', 'Static', 'Fixes'),
    ('Général', 'SteamGridDB antwortet nicht', 'SteamGridDB is not responding', 'SteamGridDB ne répond pas'),
    ('Général', 'SteamGridDB-Bild (breit)', 'SteamGridDB image (wide)', 'SteamGridDB (large)'),
    ('Général', 'SteamGridDB-Bild (klein)', 'SteamGridDB image (small)', 'SteamGridDB (petite)'),
    ('Général', 'SteamGridDB-Key', 'SteamGridDB key', 'Clé SteamGridDB'),
    ('Général', 'SteamGridDB: %d / %d Spiele', 'SteamGridDB: %d / %d games', 'SteamGridDB : %d / %d jeux'),
    ('Accueil', 'Steck einfach ein Spiel ein', 'Just insert a game', 'Insère simplement un jeu'),
    ('Général', 'Steck erst eine Spielkarte ein', 'Insert a game card first', "Insère d'abord une carte de jeu"),
    ('Général', 'Stern', 'Star', 'Étoile'),
    ('Général', 'Stunde', 'hour', 'heure'),
    ('Général', 'Stunden', 'hours', 'heures'),
    ('Général', 'Such dir was aus!', 'Pick something!', 'Choisis un jeu !'),
    ('Général', 'Suche', 'Search', 'Recherche'),
    ('Général', 'Suche ...', 'Searching ...', 'Recherche ...'),
    ('Général', 'Suche Server', 'Finding server', 'Recherche du serveur'),
    ('Général', 'Suche nach Updates ...', 'Checking for updates ...', 'Recherche de mises à jour ...'),
    ('Général', 'Suchen', 'Search', 'Chercher'),
    ('Textuu', 'Suchen ...', 'Find ...', 'Rechercher ...'),
    ('Général', 'Symbol wählen', 'Choose icon', 'Choisir une icône'),
    ('Accueil', 'System', 'System', 'Système'),
    ('Carduu / Pulsuu', 'Südafrika', 'South Africa', 'Afrique du Sud'),
    ('Carduu / Pulsuu', 'Südkorea', 'South Korea', 'Corée du Sud'),
    ('Général', 'Tag', 'day', 'jour'),
    ('Général', 'Tagen', 'days', 'jours'),
    ('Carduu / Pulsuu', 'Taiwan', 'Taiwan', 'Taïwan'),
    ('Général', 'Textdateien auf der SD-Karte bearbeiten', 'Edit text files on the SD card', 'Modifier les textes de la carte SD'),
    ('Général', 'Theme', 'Theme', 'Thème'),
    ('Général', 'Theme geändert', 'Theme changed', 'Thème modifié'),
    ('Général', 'Theme suchen ...', 'Search for a theme ...', 'Rechercher un thème ...'),
    ('Général', 'Themes', 'Themes', 'Thèmes'),
    ('Carduu / Pulsuu', 'Tippen zum Mitmachen', 'Tap to join', 'Toucher : participer'),
    ('Carduu / Pulsuu', 'Tschechien', 'Czechia', 'Tchéquie'),
    ('Carduu / Pulsuu', 'Türkei', 'Turkey', 'Turquie'),
    ('Carduu / Pulsuu', 'USA', 'USA', 'États-Unis'),
    ('Général', 'Uhr und Datum', 'Clock and date', 'Heure et date'),
    ('Carduu / Pulsuu', 'Ukraine', 'Ukraine', 'Ukraine'),
    ('Général', 'Umbenennen', 'Rename', 'Renommer'),
    ('Carduu / Pulsuu', 'Umdrehen', 'Flip', 'Retourner'),
    ('Général', 'Unerwartete Antwort', 'Unexpected reply', 'Réponse inattendue'),
    ('Carduu / Pulsuu', 'Ungarn', 'Hungary', 'Hongrie'),
    ('Général', 'Update', 'Update', 'Mise à jour'),
    ('Général', 'Update kommt beim nächsten Spielstart', 'Update arrives with the next game launch', "Mise à jour au prochain lancement d'un jeu"),
    ('Carduu / Pulsuu', 'Uruguay', 'Uruguay', 'Uruguay'),
    ('Carduu / Pulsuu', 'Venezuela', 'Venezuela', 'Venezuela'),
    ('Général', 'Verbinde', 'Connecting', 'Connexion'),
    ('Carduu / Pulsuu', 'Verbinde ...', 'Connecting ...', 'Connexion ...'),
    ('Général', 'Verbinden', 'Connect', 'Connexion'),
    ('Général', 'Verschieben', 'Move', 'Déplacer'),
    ('Général', 'Verschoben', 'Moved', 'Déplacé'),
    ('Notuu', 'Vom Homescreen genommen', 'Removed from your HOME screen', "Retiré de l'écran d'accueil"),
    ('Général', 'Von Discord abmelden', 'Sign out of Discord', 'Se déconnecter de Discord'),
    ('Général', 'Vorher im Spiel speichern!', 'Save in your game first!', "Enregistre d'abord ta partie !"),
    ('Général', 'Vorschau der Spiele', 'Preview of the games', 'Aperçu des jeux'),
    ('Général', 'WLAN', 'Wi-Fi', 'Wi-Fi'),
    ('Carduu / Pulsuu', 'WLAN ist aus', 'Wi-Fi is off', 'Le Wi-Fi est désactivé'),
    ('Général', 'WLAN lässt sich hier nicht umschalten', 'Wi-Fi cannot be switched here', 'Le Wi-Fi ne peut pas être changé ici'),
    ('Général', 'WLAN wird ausgeschaltet', 'Turning Wi-Fi off', 'Désactivation du Wi-Fi'),
    ('Général', 'WLAN wird eingeschaltet', 'Turning Wi-Fi on', 'Activation du Wi-Fi'),
    ('Général', 'Warte auf Antwort', 'Waiting for reply', 'En attente de réponse'),
    ('Général', 'Warte auf Eingabe', 'Waiting for input', 'En attente de saisie'),
    ('Général', "Was gibt's Neues?", "What's new?", 'Quoi de neuf ?'),
    ('Notuu', 'Was willst du dir merken?', 'What do you want to remember?', 'Que veux-tu retenir ?'),
    ('Général', 'Weiter', 'Continue', 'Continuer'),
    ('Général', 'Weiterspielen', 'Continue', 'Reprendre'),
    ('Textuu', 'Weitersuchen', 'Find next', 'Résultat suivant'),
    ('Général', 'Welches Mii bist du?', 'Which Mii are you?', 'Quel Mii es-tu ?'),
    ('Général', 'Welches Spiel suchst du?', 'Which game are you looking for?', 'Quel jeu cherches-tu ?'),
    ('Général', 'Welches Spiel?', 'Which game?', 'Quel jeu ?'),
    ('Général', 'Widget entfernen', 'Remove widget', 'Retirer le widget'),
    ('Général', 'Widgets und Ordner bleiben, wo sie sind.', 'Widgets and folders stay where they are.', 'Widgets et dossiers restent en place.'),
    ('Général', 'Wie vor dem Sortieren', 'As before sorting', 'Comme avant le tri'),
    ('Général', 'Wieder wie im Original', 'Back to the original', "Retour à l'original"),
    ('Textuu', 'Wiederholen', 'Redo', 'Rétablir'),
    ('Général', 'Willkommen', 'Welcome', 'Bienvenue'),
    ('Général', 'Wir richten Mivuu kurz ein.', "Let's quickly set up Mivuu.", 'Configurons rapidement Mivuu.'),
    ('Général', 'Wird angezeigt', 'Shown', 'Affiché'),
    ('Général', 'Wird geladen ...', 'Loading ...', 'Chargement ...'),
    ('Général', 'Wird geprüft und ausgepackt ...', 'Checking and unpacking ...', 'Vérification et extraction ...'),
    ('Général', 'Wird gesucht ...', 'Searching ...', 'Recherche ...'),
    ('Textuu', 'Wirklich?', 'Really?', 'Vraiment ?'),
    ('Général', 'X: Anpassen     START: Schnellmenü', 'X: Customize     START: Quick menu', 'X : options     START : menu rapide'),
    ('Notuu', 'Zeichnen', 'Draw', 'Dessiner'),
    ('Général', 'Zeigen', 'Show', 'Afficher'),
    ('Textuu', 'Zeile', 'Line', 'Ligne'),
    ('Textuu', 'Zeile %d, Spalte %d', 'Line %d, column %d', 'Ligne %d, col. %d'),
    ('Général', 'Zitrone', 'Lemon', 'Citron'),
    ('Notuu', 'Zu %s', 'About %s', 'À propos de %s'),
    ('Textuu', 'Zu Zeile ...', 'Go to line ...', 'Aller à la ligne ...'),
    ('Général', 'Zu viele Anfragen, kurz warten', 'Too many requests, wait a moment', 'Trop de requêtes, patiente un peu'),
    ('Textuu', 'Zu wenig Speicher', 'Not enough memory', 'Mémoire insuffisante'),
    ('Juxt', 'Zugriff blockiert', 'Access blocked', 'Accès bloqué'),
    ('Général', 'Zuletzt gespielt', 'Recently played', 'Joué récemment'),
    ('Général', 'Zum HOME-Menü', 'To the HOME Menu', 'Vers le menu HOME'),
    ('Général', 'Zurück', 'Back', 'Retour'),
    ('Carduu / Pulsuu', 'Zypern', 'Cyprus', 'Chypre'),
    ('Général', 'an %d %s', 'on %d %s', 'sur %d %s'),
    ('Général', 'boot.3dsx nicht wiederhergestellt', 'boot.3dsx was not restored', 'boot.3dsx non restauré'),
    ('Général', 'etwa ', 'about ', 'environ '),
    ('Carduu / Pulsuu', 'gerade online, %d heute', 'online now, %d today', "en ligne, %d aujourd'hui"),
    ('Général', 'gespielt an %d %s', 'played on %d %s', 'joué sur %d %s'),
    ('Juxt', 'hat einen Screenshot gepostet', 'posted a screenshot', "a publié une capture d'écran"),
    ('Juxt', 'hat etwas gezeichnet', 'drew something', 'a fait un dessin'),
    ('Général', 'laden', 'loading', 'chargement'),
    ('Général', 'lehnt ab', 'refuses', 'refuse'),
    ('Général', 'online', 'online', 'en ligne'),
    ('Général', 'sonst starten keine Spiele.', 'otherwise no games will launch.', 'sinon aucun jeu ne se lancera.'),
    ('Général', 'umwandeln', 'converting', 'conversion'),
    ('Général', 'was gespielt wird. Kein echter Name!', "what is played. Don't use your real name!", 'que les jeux lancés. Pas ton vrai nom !'),
    ('Textuu', 'Änderungen speichern?', 'Save changes?', 'Enregistrer les modifications ?'),
    ('Général', 'Öffnen', 'Open', 'Ouvrir'),
    ('Carduu / Pulsuu', 'Österreich', 'Austria', 'Autriche'),
    ('Textuu', 'Übergeordneter Ordner', 'Parent folder', 'Dossier parent'),
    ('Général', 'Überspringen', 'Skip', 'Passer'),
]
WIDTHS = {c: n for n, chars in {
    0: '̣̀́̃̄̈̉\u200b',
    3: '\u2009⁄',
    4: "'′",
    5: ' !,.:;Iij|\xa0¡¦·ÌÍÎÏìíîïı‘’‚‹›',
    6: '/J\\lªºʼ',
    7: '()[]`frt{}°²³´¸¹',
    8: '"*-?cz\xad¿ç˚“”„″',
    9: '_svy¨«¯»ýÿʻˆ–•',
    10: '#$+0123456789<=>EFL^aehknoux~¢£¤¥§¬±µÈÉÊË×àáâãäåèéêëðñòóôõö÷øùúûü˜€−∕',
    11: 'STYZbdgpq¶Ýþ',
    12: 'BCKPRXÇÞß',
    13: '&ADGNUVÀÁÂÃÄÅÐÑÙÚÛÜĂ',
    14: 'HOQ©®ÒÓÔÕÖØ…',
    15: 'Mmwæ',
    16: '¼¾œ',
    17: '%@½Æ—™',
    18: 'Œ',
    19: 'W',
}.items() for c in chars}


if __name__ == "__main__":
    window = tk.Tk()
    App(window)
    window.mainloop()
