# Part of the Krolmeister Project (2019-2026).

"""The supported games and how to recognize an installation of each.

An installation is identified from, in order:

1. the title line of its `*.cid` file (games up to Legend of the Crystal Skull),
2. the window title in `Ndtl.lua` (most Lua-era games),
3. the name of its main executable or settings file,
4. a file only that game's installations have (its manual).

Titles are compared after normalizing: lower case, a leading "the" dropped,
and everything but letters and digits removed.
"""

import copy
import hashlib
import json
import os
import re


class Game:
    def __init__(self, ident, number, title, year, released, titles=(), stems=(), listed=True, loose=False,
                 fingerprints=(), sealed=(), canonical=None, files=()):
        self.id = ident
        self.number = number  # position in the main series, or None
        # The canonical number, for putting titles in order wherever they are listed: two figures for a game of
        # the main series ("11"), "D" and two figures for one of the second series, "V" and two figures for
        # the title that stands apart from both. Given outright for a game with no place in the main series.
        self.canonical = canonical if canonical is not None else ("%02d" % number if number is not None else None)
        self.title = title
        self.year = year
        self.released = released  # first Windows release, "YYYY-MM-DD", or None if not established
        self.titles = {normalize(t) for t in ((title,) if title else ()) + tuple(titles)}
        # SHA-256 of a normalized title line, for a title recognized without being named here.
        self.fingerprints = set(fingerprints)
        self.stems = {s.lower() for s in stems}
        # Names of files only this game's installations have (its manual), to know it by when nothing else names it.
        self.files = {f.lower() for f in files}
        self.listed = listed  # False for titles that work but are not advertised
        # True for the earliest form of the engine: everything is loose files, with no archive folder,
        # on the discs as in an installation.
        self.loose = loose
        # Names kept encoded, for a title not named here: pairs of (a file of the game, by its path in
        # lower case; the names sealed with that file's contents). See seal() and unseal().
        self.sealed = tuple(sealed)
        self.slug = None  # a name for the package file, once unsealed

    def named(self, line):
        """This game under the title found in the player's own files, if it has none of its own here."""
        if self.title:
            return self
        found = copy.copy(self)
        found.title = line.strip()
        return found

    def unsealed(self, read):
        """This game under its sealed names, if one of the files that open them can be read.

        read(path) gives a file's bytes by its path in lower case, or None. If no file opens the
        names the game is returned as it is (under the title found in the player's files).
        """
        for path, blob in self.sealed:
            data = read(path)
            names = unseal(blob, data) if data is not None else None
            if names:
                found = copy.copy(self)
                found.title = names.get("title") or self.title
                found.slug = names.get("slug")
                return found
        return self

    def __repr__(self):
        return "Game(%r)" % self.id


# -- sealed names --
#
# A set of names (a small table of text) is sealed with the contents of a file that only someone who has
# the game has. What is kept here is unreadable without that file: the key is a hash of the file, the names
# are mixed with a stream of bytes made from the key, and a short check value tells a right key from a
# wrong one. This is for keeping a name out of sight, not for keeping a secret from a determined reader.

def _stream(key, length):
    out = b""
    block = 0
    while len(out) < length:
        out += hashlib.sha256(key + block.to_bytes(4, "big")).digest()
        block += 1
    return out[:length]


def _key(file_bytes, salt):
    return hashlib.sha256(b"krolmeister sealed names\0" + salt + hashlib.sha256(file_bytes).digest()).digest()


def seal(names, file_bytes, salt=None):
    """Names (a dict of text) sealed with a file's contents, as a line of hexadecimal."""
    salt = os.urandom(8) if salt is None else salt
    plain = json.dumps(names, sort_keys=True, ensure_ascii=False).encode("utf-8")
    key = _key(file_bytes, salt)
    mixed = bytes(a ^ b for a, b in zip(plain, _stream(key, len(plain))))
    check = hashlib.sha256(key + plain).digest()[:8]
    return (salt + check + mixed).hex()


def unseal(blob, file_bytes):
    """The names sealed in blob, or None if this file is not the one that opens them."""
    try:
        raw = bytes.fromhex(blob)
    except ValueError:
        return None
    if len(raw) < 17:
        return None
    salt, check, mixed = raw[:8], raw[8:16], raw[16:]
    key = _key(file_bytes, salt)
    plain = bytes(a ^ b for a, b in zip(mixed, _stream(key, len(mixed))))
    if hashlib.sha256(key + plain).digest()[:8] != check:
        return None
    try:
        names = json.loads(plain.decode("utf-8"))
    except ValueError:
        return None
    return names if isinstance(names, dict) else None


# Scenes that are the face of a device (a computer's screen, a telephone's keys), by words in the names of
# their background art. What can be touched there is plain already, and the modern view marks nothing in them.
DEVICE_ART = {
    "nd11-curse-of-blackmoor-manor": ["LpTp", "PubMail", "WebResearch", "Telephone"],
}


def device_art(game_id):
    return {"art": list(DEVICE_ART.get(game_id, []))}


# Where each game keeps the player's money, for the modern view to show it always: the earlier engine's resource by
# number, or the later engine's variable of its table and the button that shows it; the money's name in the game (its
# own currency, which is often a play currency, not the country's); and which of
# the app's drawings stands for the game's own picture of it (its purse, wallet or coin). Games that keep no money
# are not listed.
MONEY = {
    "nd12-secret-of-the-old-clock": {"resource": 0, "currency": "dollars", "icon": "purse"},
    "nd14-danger-by-design": {"resource": 0, "currency": "euros", "icon": "purse"},
    "nd15-the-creature-of-kapu-cave": {"resource": 0, "currency": "Big Island Bucks", "icon": "bucks"},
    # (Its coin purse, a read-out of the interface's own panels shown only once the game shows it: the engine reports it
    # from the panels. Its money is the Euros the game's own tutorial names for the purse.)
    "nd18-the-phantom-of-venice": {"currency": "Euros", "icon": "purse"},
    # (Its coin purse, a read-out of the upper strip (ShowPurse) of the variable "tokens", hidden until the game shows
    # it: its money is the tokens the game's own texts name, to spend on hints and the inn's games. Not a button.)
    "nd19-the-haunting-of-castle-malloy": {"var": "tokens", "button": "ShowPurse", "currency": "tokens", "icon": "purse"},
    "nd22-trail-of-the-twister": {"var": "PENNY_Count_VT", "button": "ShowPennyButton", "currency": "Pa Pennies", "icon": "penny"},
    # (No currency is counted, only the pachinko parlor's balls: the readout the game writes on its balls item in the
    # inventory, held to 9,999, so shown while that item is carried (its interface's inventory script names it). It has
    # no button of its own.)
    "nd23-shadow-at-the-waters-edge": {"var": "INV_Ball_UI_Readout_VT", "button": "", "item": "INV_BALLS", "currency": "pachinko balls",
                                       "icon": "pachinko"},
    # (Its coin is a silver one with an eagle.)
    "nd24-the-captive-curse": {"var": "PENNY_Count_VT", "button": "ShowPennyButton", "currency": "euros", "icon": "eaglecoin"},
    # (Its money item, which the interface's inventory script writes the amount on and only displays: shown while the
    # item is carried. The game's name for it is the item's own, "Money"; no currency is named to the player.)
    "nd29-the-silent-spy": {"var": "UI_MONEY_Count_VT", "button": "", "item": "INV_MONEY", "currency": "Money", "icon": "money"},
}


# Games whose characters each have their own look on the modern view's controls: for each character, in the order the
# game lists its players, the name of the variant the app's icons take ("" for the shared ones). Game 15: Nancy, then
# the two Hardy brothers, who carry their own green nylon backpack and spiral notebook.
ICON_VARIANTS = {
    "nd15-the-creature-of-kapu-cave": ["", "hardy", "hardy"],
}


# The look of the modern view's controls for each character, where a game gives its characters their own, in the same
# order: the name of a look the app knows by itself ("" for the era's). Game 15's Hardy brothers have a wooden bar.
ICON_THEMES = {
    "nd15-the-creature-of-kapu-cave": ["", "wood", "wood"],
}


def icon_variants(game_id):
    return list(ICON_VARIANTS.get(game_id, []))


def icon_themes(game_id):
    return list(ICON_THEMES.get(game_id, []))


def money(game_id):
    return dict(MONEY.get(game_id, {}))


def normalize(title):
    text = re.sub(r"[^a-z0-9]", "", title.lower())
    return text[3:] if text.startswith("the") else text


# Release dates are the first Windows release as given by Wikipedia's "List of
# Nancy Drew video games".
GAMES = [
    Game("nd01-secrets-can-kill", 1, "Secrets Can Kill", 1998, "1998-11-05"),
    Game("nd02-stay-tuned-for-danger", 2, "Stay Tuned for Danger", 1999, "1999-11-13"),
    Game("nd03-message-in-a-haunted-mansion", 3, "Message in a Haunted Mansion", 2000, "2000-11-24",
         # (nd03 CID says "The Message In The Haunted Mansion"; canonical short-form differs.)
         titles=("The Message In The Haunted Mansion",), files=("MHMmanual.txt",)),
    Game("nd04-treasure-in-the-royal-tower", 4, "Treasure in the Royal Tower", 2001, "2001-08-01", files=("TRTManual.txt",)),
    Game("nd05-the-final-scene", 5, "The Final Scene", 2001, "2001-11-01", files=("FINManual.txt",)),
    Game("nd06-secret-of-the-scarlet-hand", 6, "Secret of the Scarlet Hand", 2002, "2002-08-12", files=("SSHManual.txt",)),
    Game("nd07-ghost-dogs-of-moon-lake", 7, "Ghost Dogs of Moon Lake", 2002, "2002-11-01", files=("DOGManual.txt",)),
    Game("nd08-the-haunted-carousel", 8, "The Haunted Carousel", 2003, "2003-08-22", files=("CARManual.txt",)),
    Game("nd09-danger-on-deception-island", 9, "Danger on Deception Island", 2003, "2003-10-03", files=("DDIManual.txt",)),
    Game("nd10-the-secret-of-shadow-ranch", 10, "The Secret of Shadow Ranch", 2004, "2004-08-30", files=("SHAManual.txt",)),
    # (Its installations from the CD have no identification file: the manual names it.)
    Game("nd11-curse-of-blackmoor-manor", 11, "Curse of Blackmoor Manor", 2004, "2004-10-05", files=("CURManual.txt",)),
    Game("nd12-secret-of-the-old-clock", 12, "Secret of the Old Clock", 2005, "2005-07-12"),
    Game("nd13-last-train-to-blue-moon-canyon", 13, "Last Train to Blue Moon Canyon", 2005, "2005-09-15"),
    Game("nd14-danger-by-design", 14, "Danger by Design", 2006, "2006-07-24"),
    Game("nd15-the-creature-of-kapu-cave", 15, "The Creature of Kapu Cave", 2006, "2006-10-01"),
    Game("nd16-the-white-wolf-of-icicle-creek", 16, "The White Wolf of Icicle Creek", 2007, "2007-06-07"),
    Game("nd17-legend-of-the-crystal-skull", 17, "Legend of the Crystal Skull", 2007, "2007-10-08"),
    Game("nd18-the-phantom-of-venice", 18, "The Phantom of Venice", 2008, "2008-07-11", stems=("PhantomOfVenice",)),
    Game("nd19-the-haunting-of-castle-malloy", 19, "The Haunting of Castle Malloy", 2008, "2008-10-16", stems=("CastleMalloy",)),
    Game("nd20-ransom-of-the-seven-ships", 20, "Ransom of the Seven Ships", 2009, "2009-07-14", stems=("Ransom",)),
    Game("nd21-warnings-at-waverly-academy", 21, "Warnings at Waverly Academy", 2009, "2009-10-13", stems=("Waverly",)),
    Game("nd22-trail-of-the-twister", 22, "Trail of the Twister", 2010, "2010-06-29", stems=("Twister",)),
    # (The remake is listed straight after the game it remakes.)
    Game("nd01r-secrets-can-kill-remastered", None, "Secrets Can Kill Remastered", 2010, "2010-08-24", stems=("Secrets",),
         canonical="01R"),
    Game("nd23-shadow-at-the-waters-edge", 23, "Shadow at the Water's Edge", 2010, "2010-10-19", stems=("Shadow",)),
    Game("nd24-the-captive-curse", 24, "The Captive Curse", 2011, "2011-06-28", stems=("Captive",)),
    Game("nd25-alibi-in-ashes", 25, "Alibi in Ashes", 2011, "2011-10-18", stems=("Alibi",)),
    Game("nd26-tomb-of-the-lost-queen", 26, "Tomb of the Lost Queen", 2012, "2012-05-08", stems=("Tomb",)),
    Game("nd27-the-deadly-device", 27, "The Deadly Device", 2012, "2012-10-23", stems=("DeadlyDevice",)),
    Game("nd28-ghost-of-thornton-hall", 28, "Ghost of Thornton Hall", 2013, "2013-05-14"),
    Game("nd29-the-silent-spy", 29, "The Silent Spy", 2013, "2013-10-22", stems=("Spy",)),
    Game("nd30-the-shattered-medallion", 30, "The Shattered Medallion", 2014, "2014-05-20"),
    Game("nd31-labyrinth-of-lies", 31, "Labyrinth of Lies", 2014, "2014-10-14", stems=("Labyrinth",)),
    Game("nd32-sea-of-darkness", 32, "Sea of Darkness", 2015, "2015-05-19"),
    Game("dossier1-lights-camera-curses", None, "Dossier: Lights, Camera, Curses!", 2008, "2008-11-11",
         titles=("Lights, Camera, Curses!",), stems=("Curses",), canonical="D01"),
    Game("dossier2-resorting-to-danger", None, "Dossier: Resorting to Danger", 2009, "2009-08-25",
         titles=("Resorting to Danger",), stems=("ResortingToDanger",), canonical="D02"),
    # A title that works but is not advertised, and is not named here: it is known by a fingerprint of
    # the title line in its own files. Its names are kept sealed and open only with the game's own files;
    # failing that it is shown under the title found in the player's files.
    Game("legacy-1996", None, None, 1996, None, listed=False, loose=True, canonical="V01",
         fingerprints=("184c302f4e3c7ca7f8243e2b6ffd3e29d3a5097257f2bdfc68249f4368bd34db",),
         # Its names, readable only with one of these files of the game itself.
         sealed=(
                 ("iff/boot.iff",
                  "9ff663623d4ede38d69e753f59dd7f4a320c5b7c05f0efca891a9cf7e6d4a689dc5e48399d500135c77744320e3ade6e65367390a12f6d430cc606c1aa690e0336641de5d30b56b2423257"),
                 ("game.exe",
                  "87115a32e80014dd9dc562db805a176e700a5aa52cfbc14942da177471bba1b9ce20afc9dfe57713bc7deeec0d099848055050bd1701c02770333cbbb0e6e5e6bdeea8e8824cb3d33f8de0"),
         )),
]

BY_ID = {g.id: g for g in GAMES}

_GENERIC_STEMS = {"game", "setup", "uninst", "unins000", "dxsetup"}


def _by_title(text):
    key = normalize(text)
    if not key:
        return None
    mark = hashlib.sha256(key.encode("utf-8")).hexdigest()
    for game in GAMES:
        if key in game.titles:
            return game
        if mark in game.fingerprints:
            return game.named(text)
    return None


def _read_in(folder, path):
    """A file's bytes by its path below a folder, whatever the case of its names; None if it is not there."""
    at = folder
    for part in path.split("/"):
        match = [n for n in _listing(at) if n.lower() == part]
        if not match:
            return None
        at = os.path.join(at, match[0])
    try:
        with open(at, "rb") as f:
            return f.read()
    except OSError:
        return None


def _listing(folder):
    try:
        return os.listdir(folder)
    except OSError:
        return []


def identify(folder):
    """Return (Game or None, evidence dict) for an installation folder."""
    names = _listing(folder)
    evidence = {}
    for name in names:
        if name.lower().endswith(".cid"):
            try:
                with open(os.path.join(folder, name), "r", encoding="latin-1") as f:
                    lines = [line.strip() for line in f.read().splitlines()]
            except OSError:
                continue
            evidence["cid"] = lines[:4]
            for line in lines[1:4]:
                game = _by_title(line)
                if game:
                    return game.unsealed(lambda path: _read_in(folder, path)), evidence
    for name in names:
        if name.lower() == "ndtl.lua":
            try:
                with open(os.path.join(folder, name), "r", encoding="latin-1") as f:
                    match = re.search(r'title\s*=\s*"([^"]*)"', f.read())
            except OSError:
                match = None
            if match:
                evidence["ndtl_title"] = match.group(1)
                game = _by_title(match.group(1)) or _by_title(match.group(1).replace("REMASTERED", "Remastered"))
                if game:
                    return game, evidence
    stems = {os.path.splitext(n)[0].lower() for n in names if n.lower().endswith((".exe", ".ini"))} - _GENERIC_STEMS
    evidence["stems"] = sorted(stems)
    for game in GAMES:
        if game.stems & stems:
            return game, evidence
    lower = {n.lower() for n in names}
    for game in GAMES:
        if game.files & lower:
            evidence["files"] = sorted(game.files & lower)
            return game, evidence
    return None, evidence


def canonical_of(ident):
    """The canonical number of the game with this id, or None if it has none or is not known."""
    for game in GAMES:
        if game.id == ident:
            return game.canonical
    return None
