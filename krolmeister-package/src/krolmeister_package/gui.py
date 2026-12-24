# Part of the Krolmeister Project (2019-2026).

"""Graphical interface: find installations, tick the ones to package, press a button."""

import os
import queue
import threading
import tkinter as tk
from tkinter import filedialog, messagebox, ttk
from tkinter import font as tkfont

from . import __version__
from .locate import cd_install_message, survey
from .package import PackageError, default_name, make_plan, verify_package, write_package
from . import supplements as supplements_


COLUMNS = ("number", "game", "released", "folder")
HEADINGS = {"number": "No.", "game": "Game", "released": "Released", "folder": "Folder"}
_MONTHS = ("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec")


def format_date(iso):
    """'2004-10-05' -> 'Oct 5, 2004'. Empty for an unknown date."""
    if not iso:
        return ""
    year, month, day = (int(part) for part in iso.split("-"))
    return "%s %d, %d" % (_MONTHS[month - 1], day, year)


class App:
    def __init__(self, root):
        self.root = root
        root.title("Krolmeister Package %s" % __version__)
        # Sizes below are written for 96 DPI and scaled to the display. Fonts
        # scale by themselves once the process is DPI-aware (see run()).
        scale = root.winfo_fpixels("1i") / 96.0
        px = lambda n: int(round(n * scale))  # noqa: E731
        root.geometry("%dx%d" % (px(860), px(520)))
        root.minsize(px(640), px(400))
        row_height = tkfont.nametofont("TkDefaultFont").metrics("linespace") + px(6)
        ttk.Style(root).configure("Treeview", rowheight=row_height)
        self.events = queue.Queue()
        self.busy = False
        self.installs = {}  # tree item id -> (folder, Game or None)
        self.output = tk.StringVar(value=os.path.join(os.path.expanduser("~"), "Documents", "Krolmeister Packages"))
        self.verify = tk.BooleanVar(value=True)
        # A supplement file (.krolsup) chosen by the player, looked in before the packager's own folder.
        self.supplement = tk.StringVar(value="")
        self.status = tk.StringVar(value="Searching for installations...")

        top = ttk.Frame(root, padding=8)
        top.pack(fill="x")
        self.scan_button = ttk.Button(top, text="Search again", command=self.scan)
        self.scan_button.pack(side="left")
        self.add_button = ttk.Button(top, text="Add folder...", command=self.add_folder)
        self.add_button.pack(side="left", padx=6)
        self.disc_button = ttk.Button(top, text="Add disc image...", command=self.add_disc_image)
        self.disc_button.pack(side="left")
        ttk.Label(top, text="Select the games to package. Ctrl or Shift selects several.").pack(side="left", padx=8)

        extra = ttk.Frame(root, padding=(8, 0, 8, 8))
        extra.pack(fill="x")
        ttk.Label(extra, text="Supplement file (optional):").pack(side="left")
        ttk.Entry(extra, textvariable=self.supplement).pack(side="left", fill="x", expand=True, padx=6)
        ttk.Button(extra, text="Browse...", command=self.choose_supplement).pack(side="left")
        ttk.Button(extra, text="Clear", command=lambda: self.supplement.set("")).pack(side="left", padx=(6, 0))

        middle = ttk.Frame(root, padding=(8, 0))
        middle.pack(fill="both", expand=True)
        self.tree = ttk.Treeview(middle, columns=COLUMNS, show="headings", selectmode="extended")
        for column in COLUMNS:
            self.tree.heading(column, command=lambda c=column: self.sort_by(c))
        self.tree.column("number", width=px(44), stretch=False, anchor="e")
        self.tree.column("game", width=px(260), stretch=False)
        self.tree.column("released", width=px(110), stretch=False)
        self.tree.column("folder", width=px(430))
        self.sort_column = "number"
        self.sort_descending = False
        self.show_headings()
        bar = ttk.Scrollbar(middle, orient="vertical", command=self.tree.yview)
        self.tree.configure(yscrollcommand=bar.set)
        self.tree.pack(side="left", fill="both", expand=True)
        bar.pack(side="right", fill="y")

        out = ttk.Frame(root, padding=8)
        out.pack(fill="x")
        ttk.Label(out, text="Save packages to:").pack(side="left")
        ttk.Entry(out, textvariable=self.output).pack(side="left", fill="x", expand=True, padx=6)
        ttk.Button(out, text="Browse...", command=self.choose_output).pack(side="left")

        bottom = ttk.Frame(root, padding=(8, 0, 8, 8))
        bottom.pack(fill="x")
        ttk.Checkbutton(bottom, text="Check each package after writing", variable=self.verify).pack(side="left")
        self.pack_button = ttk.Button(bottom, text="Package selected", command=self.package_selected)
        self.pack_button.pack(side="right")
        self.progress = ttk.Progressbar(root, maximum=1000)
        self.progress.pack(fill="x", padx=8)
        ttk.Label(root, textvariable=self.status, anchor="w", padding=8).pack(fill="x")

        root.after(100, self.poll)
        self.scan()

    # ── background work ──────────────────────────────────────────────────

    def start(self, target, *args):
        if self.busy:
            return
        self.busy = True
        for button in (self.scan_button, self.add_button, self.disc_button, self.pack_button):
            button.state(["disabled"])
        threading.Thread(target=self.guard, args=(target,) + args, daemon=True).start()

    def guard(self, target, *args):
        try:
            target(*args)
        except Exception as ex:  # show the error instead of dying silently in a thread
            self.events.put(("error", "%s: %s" % (type(ex).__name__, ex)))
        finally:
            self.events.put(("idle", None))

    def poll(self):
        try:
            while True:
                kind, value = self.events.get_nowait()
                if kind == "status":
                    self.status.set(value)
                elif kind == "progress":
                    self.progress["value"] = value
                elif kind == "found":
                    self.show_install(*value)
                elif kind == "error":
                    messagebox.showerror("Krolmeister Package", value)
                elif kind == "done":
                    messagebox.showinfo("Krolmeister Package", value)
                elif kind == "ask_supplement":
                    self.ask_supplement(*value)
                elif kind == "idle":
                    self.busy = False
                    for button in (self.scan_button, self.add_button, self.disc_button, self.pack_button):
                        button.state(["!disabled"])
        except queue.Empty:
            pass
        self.root.after(100, self.poll)

    # ── actions ──────────────────────────────────────────────────────────

    def show_install(self, folder, game):
        """Adds a row. `folder` is an installation folder or a folder of a disc's files, or a tuple of one game's
        discs."""
        key = self.source_key(folder)
        if key in {self.source_key(f) for f, _ in self.installs.values()}:
            return
        values = (
            game.number if game and game.number else "",
            game.title if game else "(not recognized)",
            format_date(game.released) if game else "",
            self.source_label(folder),
        )
        item = self.tree.insert("", "end", values=values)
        self.installs[item] = (folder, game)
        self.apply_sort()

    @staticmethod
    def source_key(source):
        paths = [source] if isinstance(source, str) else list(source)
        return tuple(os.path.normcase(os.path.normpath(p)) for p in paths)

    @staticmethod
    def source_label(source):
        if isinstance(source, str):
            return source
        label = ("Discs: " if os.path.isdir(source[0]) else "Disc image: ") + source[0]
        return label if len(source) == 1 else "%s (and %d more)" % (label, len(source) - 1)

    # ── sorting ──────────────────────────────────────────────────────────

    def sort_by(self, column):
        """Header click: sort by that column, or reverse it if it is already the sort column."""
        if column == self.sort_column:
            self.sort_descending = not self.sort_descending
        else:
            self.sort_column = column
            self.sort_descending = False
        self.show_headings()
        self.apply_sort()

    def show_headings(self):
        for column in COLUMNS:
            arrow = ""
            if column == self.sort_column:
                arrow = "  ▼" if self.sort_descending else "  ▲"
            self.tree.heading(column, text=HEADINGS[column] + arrow)

    def sort_key(self, item):
        """Key for one row. The first element sends rows with no value to the end either way."""
        folder, game = self.installs[item]
        title = game.title.lower() if game else ""
        # Unnumbered games follow the numbered ones, in release order.
        released = (game.released or "%04d" % game.year) if game else ""
        if self.sort_column == "number":
            value = game.number if game and game.number else None
            tie = (released, title)
        elif self.sort_column == "game":
            value = title or None
            tie = ()
        elif self.sort_column == "released":
            value = released or None
            tie = (title,)
        else:
            value = self.source_label(folder).lower()
            tie = ()
        return value, tie + (self.source_label(folder).lower(),)

    def apply_sort(self):
        keyed = [(self.sort_key(item), item) for item in self.tree.get_children()]
        present = sorted((k for k in keyed if k[0][0] is not None), key=lambda k: k[0], reverse=self.sort_descending)
        missing = sorted((k for k in keyed if k[0][0] is None), key=lambda k: k[0][1])
        for position, (_, item) in enumerate(present + missing):
            self.tree.move(item, "", position)

    def scan(self):
        for item in self.tree.get_children():
            self.tree.delete(item)
        self.installs.clear()
        self.start(self.scan_worker)

    def scan_worker(self):
        self.events.put(("status", "Searching for installations..."))
        found, cd_installs = survey()
        for folder, game in found:
            self.events.put(("found", (folder, game)))
        message = "Found %d game%s. Use Add folder if one is missing." % (len(found), "" if len(found) == 1 else "s")
        if cd_installs:
            message += " Not added: " + " ".join(cd_install_message(game, form) for _folder, game, form in cd_installs)
        self.events.put(("status", message))

    def add_folder(self):
        folder = filedialog.askdirectory(
            title="Choose a game folder, a folder containing games, a copy of a game disc's files, or a CD drive")
        if folder:
            self.start(self.add_worker, os.path.normpath(folder))

    def add_worker(self, folder):
        self.events.put(("status", "Looking in %s..." % folder))
        found, cd_installs = survey([folder], 5)
        for source, game in found:
            self.events.put(("found", (source, game)))
        message = "Found %d game%s in %s." % (len(found), "" if len(found) == 1 else "s", folder)
        if cd_installs:
            said = [(where, cd_install_message(game, form)) for where, game, form in cd_installs]
            self.events.put(("done", "%s\n\nNot added:\n\n%s" % (message, "\n\n".join("%s\n%s" % item for item in said))))
            message += " Not added: " + " ".join(text for _where, text in said)
        self.events.put(("status", message))

    def add_disc_image(self):
        paths = filedialog.askopenfilenames(
            title="Choose the disc image (.iso, .cue, .mds, or a .zip or .7z of the disc), or all the disc images of one game",
            filetypes=[("Disc images", ("*.iso", "*.cue", "*.bin", "*.mds", "*.mdf", "*.zip", "*.7z")), ("All files", "*.*")])
        if paths:
            self.start(self.disc_worker, tuple(os.path.normpath(p) for p in sorted(paths)))

    def disc_worker(self, images):
        self.events.put(("status", "Reading %s..." % os.path.basename(images[0])))
        try:
            plan = make_plan(images)
        except PackageError as ex:
            self.events.put(("status", "The disc image was not added."))
            self.events.put(("error", str(ex)))
            return
        if plan.game is None:
            self.events.put(("status", "The disc image was not added."))
            self.events.put(("error", "%s was not recognized as a supported game." % os.path.basename(images[0])))
            return
        self.events.put(("found", (images, plan.game)))
        message = "Added %s from its disc image." % plan.game.title
        if plan.exe is None and plan.exe_note and supplements_.replies_from_program(plan.game):
            message += " Its game program cannot be used: " + plan.exe_note + "."
        for note in plan.notes:
            message += " Note: " + note + "."
        self.events.put(("status", message))

    def choose_supplement(self):
        path = filedialog.askopenfilename(title="Choose a supplement file",
                                          filetypes=[("Krolmeister supplements", "*.krolsup"), ("All files", "*.*")])
        if path:
            self.supplement.set(os.path.normpath(path))

    def ask_supplement(self, title, answer):
        """Asks for a supplement file for a game that needs one; puts the chosen path, or "", on `answer`."""
        path = ""
        if messagebox.askokcancel(
                "Krolmeister Package",
                "%s needs its reply logic from a supplement file (reply-logic.krolsup, which comes with the "
                "packager), and none was found.\n\nWithout it, the replies that depend on the story and the goodbyes "
                "will not work, so the game will not be packaged.\n\nChoose the supplement file now?" % title,
                icon=messagebox.WARNING):
            path = filedialog.askopenfilename(title="Choose the supplement file (reply-logic.krolsup)",
                                              filetypes=[("Krolmeister supplements", "*.krolsup"),
                                                         ("All files", "*.*")])
            if path:
                path = os.path.normpath(path)
                self.supplement.set(path)
        answer.put(path)

    def choose_output(self):
        folder = filedialog.askdirectory(title="Choose where to save packages")
        if folder:
            self.output.set(os.path.normpath(folder))

    def package_selected(self):
        chosen = [self.installs[item] for item in self.tree.selection()]
        if not chosen:
            messagebox.showinfo("Krolmeister Package", "Select at least one game in the list first.")
            return
        unknown = [self.source_label(folder) for folder, game in chosen if game is None]
        if unknown:
            messagebox.showwarning("Krolmeister Package",
                                   "These folders were not recognized as a supported game and will be skipped:\n\n"
                                   + "\n".join(unknown))
        chosen = [(folder, game) for folder, game in chosen if game is not None]
        if chosen:
            self.start(self.package_worker, chosen, self.output.get(), self.verify.get(), self.supplement.get().strip())

    def package_worker(self, chosen, out_dir, verify, supplement=""):
        os.makedirs(out_dir, exist_ok=True)
        written = []
        failed = []
        notes = []
        for n, (folder, game) in enumerate(chosen, 1):
            label = "%s (%d of %d)" % (game.title, n, len(chosen))

            def progress(done, total, _path, stage="Packaging"):
                self.events.put(("progress", done * 1000 // total))
                self.events.put(("status", "%s %s" % (stage, label)))
            try:
                self.events.put(("status", "Reading %s" % label))  # unpacking an archive takes a while
                plan = make_plan(folder, supplements=supplement or None)
                while supplements_.needs_supplement(plan):
                    answer = queue.Queue()
                    self.events.put(("ask_supplement", (game.title, answer)))
                    path = answer.get()
                    if not path:
                        raise PackageError("not packaged: it needs the supplement file reply-logic.krolsup")
                    supplement = path
                    plan.reply_table, plan.supplement_notes = supplements_.reply_table_for(plan, supplement)
                notes += ["%s: %s" % (game.title, note) for note in getattr(plan, "supplement_notes", [])
                          if note != supplements_.MISSING]
                output = os.path.join(out_dir, default_name(plan))
                write_package(plan, output, progress)
                if verify:
                    problems = verify_package(output, lambda d, t, p: progress(d, t, p, "Checking"))
                    if problems:
                        raise PackageError("the package did not read back correctly: %s" % problems[0])
                written.append(output)
            except (PackageError, OSError) as ex:
                failed.append("%s: %s" % (game.title, ex))
        self.events.put(("progress", 0))
        self.events.put(("status", "Wrote %d package%s to %s." % (len(written), "" if len(written) == 1 else "s", out_dir)))
        said = ("\n\n" + "\n".join(notes)) if notes else ""
        if failed:
            self.events.put(("error", "Some games could not be packaged:\n\n" + "\n".join(failed) + said))
        elif written:
            self.events.put(("done", "Wrote %d package%s to:\n%s%s" % (len(written), "" if len(written) == 1 else "s", out_dir, said)))


def enable_dpi_awareness():
    """Tell Windows this process draws at the real display resolution.

    Without this, Windows renders the window at 96 DPI and stretches the
    result, which is blurry on high-DPI displays. It must be called before
    the first window is created. Returns the awareness mode that took effect.
    """
    try:
        import ctypes
    except ImportError:
        return "unavailable"
    windll = getattr(ctypes, "windll", None)
    if windll is None:  # not Windows
        return "unavailable"
    try:
        # Windows 8.1 and later: 1 = system DPI aware. Tk lays out once for the
        # DPI it starts at, so per-monitor mode would give wrong sizes after a
        # move between displays of different scale.
        windll.shcore.SetProcessDpiAwareness(1)
        return "system"
    except (AttributeError, OSError):
        pass
    try:
        windll.user32.SetProcessDPIAware()  # Windows Vista to 8
        return "system"
    except (AttributeError, OSError):
        return "unavailable"


def run():
    enable_dpi_awareness()
    root = tk.Tk()
    App(root)
    root.mainloop()
    return 0
