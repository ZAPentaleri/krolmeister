# Part of the Krolmeister Project (2019-2026).
"""The repository's wording and naming rules, checked over every file git would track in the repository folder.

    python tools/rules_check.py                         every rule over every tracked file
    python tools/rules_check.py --rule british,era      only the rules named
    python tools/rules_check.py --program-strings DIR   also the "program-text" rule: every quoted text in the files
                                                        is looked up among the strings listed in DIR's strings.txt
                                                        files (one string a line, the string last, after a tab)
    python tools/rules_check.py --list                  the rules and what each one finds
    python tools/rules_check.py PATH ...                only the files given

The rules are data (RULES below): each has an id, what it stands for, a pattern searched in each line, the files it
covers, and the matches or files it leaves alone; findings looked at and kept on purpose are listed with the rule
("reviewed"), so that a rerun shows only what is new. Files of others (third_party) are never checked. Exit status 1
when anything is found.
"""
import argparse
import fnmatch
import os
import re
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(HERE, "..", ".."))  # the repository folder (krolmeister)

TEXT_EXTS = {".md", ".txt", ".py", ".cpp", ".h", ".c", ".inc", ".def", ".lua", ".kt", ".kts", ".js", ".mjs",
             ".html", ".css", ".sh", ".ps1", ".xml", ".in", ".json", ".toml", ".properties", ".yml", ".pro", ".rc",
             ".manifest", ".gradle", ".cmake", ""}
NEVER = ["*third_party*", "*/rules_check.py"]
CODE = ["*.py", "*.cpp", "*.h", "*.c", "*.inc", "*.def", "*.lua", "*.kt", "*.kts", "*.js", "*.mjs", "*.html", "*.css",
        "*.sh", "*.ps1", "*.xml", "*.in", "*.toml", "*.pro", "*.rc", "*.manifest", "*.gradle", "*CMakeLists.txt",
        "*.cmake"]
DOCS = ["*.md"]

# British form -> American form, whole words (parts of camelCase and snake_case names count as words).
BRITISH = {
    "colour": "color", "colours": "colors", "coloured": "colored", "colouring": "coloring", "colourful": "colorful",
    "behaviour": "behavior", "behaviours": "behaviors", "behavioural": "behavioral", "licence": "license",
    "licences": "licenses", "centre": "center", "centres": "centers", "centred": "centered", "centring": "centering",
    "grey": "gray", "greys": "grays", "greyed": "grayed", "greyish": "grayish", "greyscale": "grayscale", "greybox": "graybox",
    "nought": "zero", "noughts": "zeros", "whilst": "while", "amongst": "among", "learnt": "learned",
    "maths": "math", "metre": "meter", "metres": "meters", "tyre": "tire", "tyres": "tires", "favour": "favor",
    "favours": "favors", "favoured": "favored", "favourite": "favorite", "neighbour": "neighbor",
    "neighbours": "neighbors", "neighbouring": "neighboring", "honour": "honor", "travelled": "traveled",
    "travelling": "traveling", "cancelled": "canceled", "cancelling": "canceling", "modelling": "modeling",
    "modelled": "modeled", "labelled": "labeled", "labelling": "labeling", "dialled": "dialed", "dialling": "dialing",
    "signalled": "signaled", "signalling": "signaling", "levelled": "leveled", "levelling": "leveling",
    "totalled": "totaled", "fuelled": "fueled", "jewellery": "jewelry", "judgement": "judgment",
    "catalogue": "catalog", "catalogues": "catalogs", "programme": "program", "programmes": "programs",
    "defence": "defense", "analyse": "analyze", "analysed": "analyzed", "analysing": "analyzing", "fulfil": "fulfill",
    "enrol": "enroll", "kerb": "curb", "aluminium": "aluminum", "towards": "toward", "afterwards": "afterward",
    "spelt": "spelled", "burnt": "burned", "storey": "story", "practise": "practice", "artefact": "artifact",
    "artefacts": "artifacts", "manoeuvre": "maneuver", "sceptical": "skeptical", "mould": "mold", "cheque": "check",
    "draught": "draft", "pyjamas": "pajamas", "ageing": "aging", "acknowledgement": "acknowledgment",
    "fortnight": "two weeks", "armour": "armor", "harbour": "harbor", "humour": "humor", "rumour": "rumor",
    "vapour": "vapor", "odour": "odor", "parlour": "parlor", "flavour": "flavor", "savour": "savor",
    "theatre": "theater", "fibre": "fiber", "litre": "liter", "calibre": "caliber", "sombre": "somber",
    "plough": "plow", "cosy": "cozy",
    "connexion": "connection", "offence": "offense", "pretence": "pretense", "speciality": "specialty",
    "unravelled": "unraveled", "marvellous": "marvelous", "quarrelled": "quarreled",
    "worshipped": "worshiped", "fulfilment": "fulfillment", "enrolment": "enrollment", "instalment": "installment",
    "skilful": "skillful", "wilful": "willful", "tick box": "checkbox", "full stop": "period",
    "inverted commas": "quotation marks", "colourise": "colorize", "gaol": "jail",
}
# Verbs written with -ise in Britain: the stem as written there, before the endings below.
ISE_STEMS = ["initialis", "normalis", "serialis", "deserialis", "finalis", "optimis", "minimis", "maximis",
             "prioritis", "summaris", "visualis", "customis", "categoris", "synchronis", "apologis", "authoris",
             "utilis", "standardis", "memoris", "recognis", "organis", "realis", "capitalis", "specialis",
             "generalis", "localis", "centralis", "equalis", "stabilis", "materialis", "parametris", "tokenis",
             "randomis", "sanitis", "criticis", "characteris", "harmonis", "neutralis", "rationalis", "symbolis",
             "vectoris", "virtualis", "quantis", "digitis", "rasteris", "linearis", "uniformis", "emphasis",
             "colouris", "familiaris", "itemis"]
ISE_ENDINGS = ("e", "ed", "es", "ing", "er", "ers", "ation", "ations", "able")

# Each rule: "id"; "what" it stands for; "pattern" (a regular expression searched in each line, any case) or a "kind"
# of its own; "files" it covers and "except_files" it leaves alone (globs; a glob without "*" is one path from the
# repository folder); "allow", a pattern for matches that only look like findings; and "reviewed", findings looked at
# and kept on purpose, as (glob, text the line holds) pairs, so that a rerun shows only what is new.
RULES = [
    {
        "id": "provenance",
        "what": "comments and docs describe the emulated behavior only, never reading, dumping or tracing the "
                "original programs",
        "pattern": r"disassembl|decompil|\bunluac\b|\bghidra\b|\bx64dbg\b|\bIDA ?Pro\b"
                   r"|\b(from|in) (the )?(program'?s? )?memory (read|dump|snapshot)|\bmemory (read|reads|snapshot|"
                   r"snapshots|dump|dumps)\b|\bdump(ed|s)? (of|from) (the )?(program|exe|game|original)"
                   r"|\bunwrap(ped|ping)? (the |its |a )?(program|exe|game)|\bprogs[\\/]|functions\.txt|-image\.bin"
                   r"|\b(nd|ND)\d\d(r|R)? images?\b|\bimages? of (games?|nd)\s*\d|\b(read|seen|found|settled|checked|"
                   r"confirmed) (in|from) (the )?(nd\d\d|game \d+'s|the game's|its|their) (program|exe|image|code|"
                   r"binary|library|dll)|\b(read|seen|found|settled|traced) (in|from) (the )?(original'?s? )?"
                   r"(program|exe|executable|binary|dll|image)s?\b|\bin the (exe|executable|binary|dll)\b"
                   r"|\bthe (program|original|exe|game)'s (own )?(code|routine|routines|function|functions|"
                   r"disassembly|source)\b|\bas read (in|from)\b|\bwe read\b|\bour reads?\b|\bthe images? on disk\b",
        "files": CODE + DOCS,
        # The packager and extractor read the player's own copy at package time: that is their function. NEO's
        # puzzles have a "memory dump" of their own.
        "except_files": ["krolmeister-package/*", "krolmeister-extract/*", "docs/packager.md", "docs/extractor.md",
                         "docs/spec/package-format.md", "krolmeister-neo/*", "*/neo/*", "*/neo-*",
                         "docs/spec/neo-*"],
        "reviewed": [
            # The engine runs the reply routines of the player's own packaged program; krolrun surveys them.
            ("*/core/tools/krolrun.cpp", "the program's routines"),
            # A program's code page (UTF-8), the Windows client's own.
            ("*/krolwin.manifest", "the program's own code page"),
        ],
    },
    {
        "id": "address",
        "what": "no addresses inside an original program (code or data of a game's executable or library)",
        # 0x4xxxxx-0x7xxxxx is where an original's executable lies; 0x1xxxxxxx where its libraries do.
        "pattern": r"\b0x0{0,2}[4-7][0-9a-f]{5}\b|\b0x1[0-9a-f]{7}\b|\bsub_[0-9a-f]{4,}\b|\bFUN_[0-9a-f]+\b"
                   r"|\bloc_[0-9a-f]{4,}\b|\b(address|addr|rva|va) [0-9a-f]{6,8}h?\b|\b[0-9a-f]{8}h\b"
                   r"|\b00[4-7][0-9a-f]{5}\b",
        "files": CODE + DOCS,
        # Flags, masks and magic numbers that only look like addresses.
        "allow": r"^(0x7f{7}|0x[0-9a-f]*0000|0x004e4942|0x4e4f534a|0x00cc0020|0x10ffff)$",
        # (SHA-256's own constants, FIPS 180-4.)
        "except_files": ["*/bink1_tables.h", "krolmeister-neo/editor/js/export.js", "*/base/sha256.cpp"],
    },
    {
        "id": "copied",
        "what": "Krolmeister emulates the originals: nothing may say their code was copied, ported or translated",
        "pattern": r"\b(copied|copy|copies|copying|translated|translation|ported|port|transcribed|lifted|taken|"
                   r"reproduced)\b[^.;]{0,30}\b(from|of) (the |each |a |game \d+'s |the game's )?"
                   r"(original'?s? )?(program|exe|executable|code|source|routine|disassembly|binary|dll|library)'?s?\b"
                   r"|\bthe original'?s? (own )?(code|source)\b|\b(port|translation|reimplementation) of the original\b"
                   r"|\bverbatim\b",
        "files": CODE + DOCS,
        "except_files": ["krolmeister-neo/*", "*/neo/*", "*/neo-*", "docs/spec/neo-*"],
        "reviewed": [
            # The player's own copy of a program, given to the packager.
            ("OPEN_QUESTIONS.md", "a copy of the program from an original disc"),
            # A puzzle's sources, which hand out things.
            ("*", "taken from a source"),
            # The packager takes text from the player's copy at package time: its function.
            ("docs/spec/package-format.md", "taken from the program's string table"),
            ("krolmeister-package/*", "taken from game 18's program"),
            ("*/chunk/exelogic.h", "copies the reply's text from the program into the record"),
            ("*/docs/puzzles.md", "copy of the program"),
        ],
    },
    {
        "id": "british",
        "what": "American English everywhere: identifiers, comments, docs and text shown",
        "kind": "british",
        "files": CODE + DOCS + ["*.json", "*.txt", "*.properties"],
        "allow": r"British spelling kept on purpose",
        # The words table lists the words not used.
        "reviewed": [("docs/spec/neo-design.md", "| Graybox (manifest key `graybox`) | Greybox |")],
    },
    {
        "id": "era",
        "what": "names say what a thing is, never its era or order (Early, Later, Old, New)",
        "kind": "identifiers",
        # A part of a name made of parts (camelCase, snake_case) that names an era or an order.
        # (Old and New are passed over: in names they mean what they say, a new piece, the old value; a form named
        # OldPhone or NewLayout is for a reader to catch.)
        "pattern": r"^(early|earlier|later|legacy|v\d+)$",
        "files": CODE,
        # The test aids' tests of a game's value by its number ("v32>=9").
        "reviewed": [("*/testaids/*", ">="), ("*/testaids/*", "v15 %g")],
        # Names the games' scripts and the systems' interfaces use (Matrix:New, JNI's NewStringUTF), the hidden
        # title's id, and names whose era words mean what they say (a time too early, a save from a newer version).
        "allow": r"^(V0\d|ThrowNew|\w*_NEW_\w*|New[A-Z]\w*|legacy\w*|\w*Legacy\w*|too_early|made_new|save_newer|base_new\w*|ask_new\w*"
                 r"|menu_(save_)?new\w*|menu_older|scenesLater|earlierPhase|landing_early|rerun_on_old_build"
                 r"|ph_old_\w+|[a-z]?v[0-9]|_V2_\w+|test_v\d|PerMonitorV2|is_new\w*|\w*_new_game\w*|new_game\w*"
                 r"|old_note|\w*[Nn]ew[A-Z]\w*|\w*[Oo]ld[A-Z]\w*|\w*_(old|new)(_\w+)?)$",
    },
    {
        "id": "era-number",
        "what": "no game or version numbers in names, unless the number is the thing itself (a channel, a size)",
        "kind": "identifiers",
        "pattern_names": r"[A-Za-z_](1[2-9]|2\d|3[0-2])(And\d+|To\d+)?$",
        "files": CODE,
        # Bit and byte widths, keys, game ids (nd20, V01, D02), and names whose number is the value itself.
        "allow": r"^(\w*(8|16|32|64)|[A-Za-z]\d|[a-z]\d\d|[FRLHJ]\d+|KEYCODE_\w+|_?[Ww][Ii][Nn]32|nd\d\d\w*|V0\d|D0\d"
                 r"|clock[Ff]ormat24|setClockFormat24|rowsOf24|hour12|kOneAnswer20|kAnswers\d+|sliderStep20"
                 r"|speechOnChannels24And25|devToggleSoundsOn23And24|noticePointer23|sceneSetsFlags\d+To\d+"
                 r"|Timer20|Meta_Award20|room\d+|suite\d+|kAnswers33|\w*[Mm]atrix\d+|m\d\d|scan16|rect16|word16"
                 r"|version_20|_INFO_TAIL_20|VERSION_17)$",
    },
    {
        "id": "name",
        "what": "the owner's name only in LICENSE and the README's credits",
        "pattern": r"\bZoe\b|Pentaleri",
        "files": ["*"],
        "except_files": ["LICENSE", "README.md"],
    },
    {
        "id": "process",
        "what": "no leftover notes of our own work: TODOs, helper names, dates of the work, sessions, the lead or "
                "the owner, unpublished notes",
        "pattern": r"\b(TODO|FIXME|XXX|HACK)\b|\b(helper|by|from|per|see|review) [a-z]\d{3}\b|\b[a-z]\d{3}'s\b"
                   r"|\b20(1\d|2[0-6])-(0\d|1[0-2])-[0-3]\d\b|\bHANDOFF\b|\bthe lead\b(?!-)"
                   r"|\b(the )?owner('s)? (decid|chose|asked|said|approv|want|rul|prefer|confirm|request)\w*"
                   r"|\bsession [a-f0-9]{8}\b|\bfound-[\w-]+\.md\b|\bBUILD-LIST\b|\bbatch \d+\b"
                   r"|\bDESIGN_DECISIONS\b|\bEASTER_EGGS\b|\bassumptions register\b|\bClaude\b(?! Code)"
                   r"|\bthe assistant\b|\bstage [12] (cleanup|review|loop)\b|\bcleanup[- ]log\b",
        "files": CODE + DOCS,
        "reviewed": [
            # Fixed dates that are data: a zip member's date, a test's release date, and the original games' years.
            ("krolmeister-neo/editor/js/zip.js", "2026-01-01"),
            ("krolmeister-neo/editor/tests/*", "2026-"),
            ("krolmeister-package/src/krolmeister_package/games.py", "-"),  # the games' release dates
            ("*/tools/certify.py", "neither nor so too"),  # a list of words to pass over
        ],
    },
    {
        "id": "dd-in-docs",
        "what": "no DD numbers in Markdown (source comments may cite them for design rulings only)",
        "pattern": r"\bDD-\d+\b",
        "files": DOCS,
    },
    {
        "id": "dd-in-code",
        "what": "DD numbers only for design rulings: never beside working rules (certify, load check, release "
                "folders, spelling, data folder, smoke floor)",
        "pattern": r"\bDD-\d+\b.{0,80}\b(certify|load check|release folder|spelling|American|data folder|smoke)"
                   r"|\b(certify|load check|release folder|spelling|American|data folder|smoke)\b.{0,80}\bDD-\d+\b",
        "files": CODE,
    },
    {
        "id": "header",
        "what": "every source file of the project's own starts with the project line",
        "kind": "header",
        "files": ["*.py", "*.cpp", "*.h", "*.c", "*.kt", "*.kts", "*.sh", "*.ps1", "*.toml", "*.xml",
                  "*CMakeLists.txt", "*.cmake", "*.lua", "*.js", "*.mjs", "*.css", "*.html", "*.inc", "*.def"],
        "except_files": ["*/tests/*", "*/samples/*", "*/demos/*", "*.in"],
    },
    {
        "id": "program-text",
        "what": "no text of an original program written in the repository: such text is read from the package",
        "kind": "program-text",
        "files": CODE + DOCS + ["*.json", "*.txt"],
        # The archives' signatures (a file format's marks, not text a player reads) and the games' titles.
        # Also allowed: the Lua library's own messages (free code the games' engines carry too), and names the games'
        # data uses for a silent sound.
        "allow": r"^cif (tree|file) \w+$|^avf \w+$|^interval is empty$|^wrong number of arguments$"
                 r"|^%s expected, got %s$|^calling '%s' on bad self \(%s\)$|^no sound play$",
        # The games' tables name the games.
        "except_files": ["krolmeister-package/src/krolmeister_package/games.py", "*/tools/certify.py",
                         "krolmeister-package/tests/*"],
    },
]

HEADER = "Part of the Krolmeister Project (2019-2026)."


def matches(rel, globs):
    rel = rel.replace("\\", "/")
    return any(fnmatch.fnmatch(rel, g) or ("*" in g and fnmatch.fnmatch(os.path.basename(rel), g)) if "*" in g
               else rel == g for g in globs)


def tracked_files(paths):
    """Every file git would track in the repository folder (committed or not ignored), as paths from it."""
    if paths:
        return [os.path.relpath(os.path.abspath(p), REPO).replace("\\", "/") for p in paths]
    try:
        out = subprocess.run(["git", "-C", REPO, "ls-files", "--cached", "--others", "--exclude-standard", "--full-name",
                              "--", "."], capture_output=True, text=True, check=True).stdout
        top = subprocess.run(["git", "-C", REPO, "rev-parse", "--show-toplevel"], capture_output=True, text=True,
                             check=True).stdout.strip()
        files = []
        for line in sorted(set(out.splitlines())):
            full = os.path.join(top, line)
            if os.path.isfile(full):
                files.append(os.path.relpath(full, REPO).replace("\\", "/"))
        return files
    except (OSError, subprocess.CalledProcessError):
        files = []
        for root, dirs, names in os.walk(REPO):
            dirs[:] = [d for d in dirs if d not in (".git", "__pycache__", "build", "dist", "node_modules")]
            files += [os.path.relpath(os.path.join(root, n), REPO).replace("\\", "/") for n in names]
        return files


def words_of(line):
    """Each word of a line, the parts of camelCase and snake_case names apart, with its column."""
    for m in re.finditer(r"[A-Za-z]+", line):
        for p in re.finditer(r"[A-Z]?[a-z]+|[A-Z]+(?![a-z])", m.group(0)):
            yield p.group(0), m.start() + p.start()


def british_of(word):
    low = word.lower()
    if low in BRITISH:
        return BRITISH[low]
    for stem in ISE_STEMS:
        if low.startswith(stem) and low[len(stem):] in ISE_ENDINGS:
            return stem[:-1] + "z" + low[len(stem):]
    return None


def british_hits(line):
    # The games' own names in capitals joined by underscores (a script named with "JUDGEMENT") are theirs.
    text = re.sub(r"\b[A-Z0-9]+(?:_[A-Z0-9]+)+\b", lambda m: " " * len(m.group(0)), line)
    for phrase in ("tick box", "full stop", "inverted commas"):
        for m in re.finditer(r"\b" + phrase + r"\b", text, re.I):
            yield m.group(0), BRITISH.get(phrase, "")
    for word, _col in words_of(text):
        american = british_of(word)
        if american:
            yield word, american


def identifier_hits(rule, line):
    parts = re.compile(rule["pattern"], re.I) if rule.get("pattern") else None
    names = re.compile(rule["pattern_names"]) if rule.get("pattern_names") else None
    for m in re.finditer(r"\b[A-Za-z_][A-Za-z0-9_]*\b", line):
        ident = m.group(0)
        if "_" not in ident and not re.search(r"[a-z][A-Z]|[A-Za-z]\d", ident):
            continue  # a plain word, not a name made of parts
        if names and names.search(ident):
            yield ident
            continue
        for word in re.split(r"_|(?<=[a-z0-9])(?=[A-Z])", ident) if parts else []:
            if word and parts.match(word):
                yield ident
                break


def load_program_strings(folder):
    found = set()
    for root, _dirs, names in os.walk(folder):
        for n in names:
            if n != "strings.txt":
                continue
            with open(os.path.join(root, n), encoding="utf-8", errors="replace") as f:
                for line in f:
                    s = line.rstrip("\n").split("\t")[-1].strip()
                    # Only text a player could read: three words or more, letters mostly.
                    if len(s) >= 12 and s.count(" ") >= 2 and sum(c.isalpha() for c in s) > len(s) * 0.6:
                        found.add(s.lower())
    return found


def program_text_hits(line, strings):
    for m in re.finditer(r"\"([^\"\\]{12,})\"|'([^'\\]{12,})'|`([^`]{12,})`", line):
        s = (m.group(1) or m.group(2) or m.group(3)).strip().lower()
        if s in strings:
            yield s


def check(files, rules, program_strings):
    hits = []
    for rel in files:
        if matches(rel, NEVER) or os.path.splitext(rel)[1].lower() not in TEXT_EXTS:
            continue
        active = [r for r in rules if matches(rel, r["files"]) and not matches(rel, r.get("except_files", []))]
        if not active:
            continue
        try:
            with open(os.path.join(REPO, rel), encoding="utf-8") as f:
                lines = f.read().split("\n")
        except (OSError, UnicodeDecodeError):
            continue
        for rule in active:
            kind = rule.get("kind", "pattern")
            if kind == "header":
                head = "\n".join(lines[:3])
                if HEADER not in head:
                    hits.append((rel, 1, rule["id"], "no project line at the top"))
                continue
            if kind == "program-text" and program_strings is None:
                continue
            allow = re.compile(rule["allow"], re.I if kind == "pattern" else 0) if rule.get("allow") else None
            pattern = re.compile(rule["pattern"], 0 if rule["id"] == "process" else re.I) \
                if kind == "pattern" else None
            reviewed = [text for glob, text in rule.get("reviewed", []) if matches(rel, [glob])]
            for n, line in enumerate(lines, 1):
                if any(text in line for text in reviewed):
                    continue
                if kind == "pattern":
                    found = [m.group(0) for m in pattern.finditer(line)]
                    if allow:
                        found = [s for s in found if not allow.search(s)]
                elif kind == "british":
                    if allow and allow.search(line):
                        continue
                    found = ["%s (%s)" % (b, a) for b, a in british_hits(line)]
                elif kind == "identifiers":
                    found = [s for s in identifier_hits(rule, line) if not (allow and allow.search(s))]
                else:
                    found = [s for s in program_text_hits(line, program_strings) if not (allow and allow.search(s))]
                for s in dict.fromkeys(found):
                    hits.append((rel, n, rule["id"], s))
    return hits


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("paths", nargs="*")
    ap.add_argument("--rule", help="the rules to check, by id, joined by commas")
    ap.add_argument("--program-strings", help="a folder holding strings.txt files of the original programs")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--summary", action="store_true", help="the count of findings per rule only")
    a = ap.parse_args()
    if a.list:
        for r in RULES:
            print("%-14s %s" % (r["id"], r["what"]))
        return 0
    rules = RULES
    if a.rule:
        wanted = set(a.rule.split(","))
        rules = [r for r in RULES if r["id"] in wanted]
    strings = load_program_strings(a.program_strings) if a.program_strings else None
    hits = check(tracked_files(a.paths), rules, strings)
    counts = {}
    for rel, n, rule, s in hits:
        counts[rule] = counts.get(rule, 0) + 1
        if not a.summary:
            print("%s:%d: [%s] %s" % (rel, n, rule, s))
    for r in rules:
        print("%-14s %d" % (r["id"], counts.get(r["id"], 0)), file=sys.stderr)
    return 1 if hits else 0


if __name__ == "__main__":
    sys.exit(main())
