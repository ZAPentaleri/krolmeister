# Part of the Krolmeister Project (2019-2026).

"""Entry point for the bundled executables.

Two executables are built from this file:

* `krolmeister-package.exe` is a windowed program, so double-clicking it opens
  the GUI with no terminal window. Given arguments, it still works as a
  command-line tool by borrowing the terminal it was started from.
* `krolmeister-package-cli.exe` is an ordinary console program for scripts
  and interactive terminal use.
"""
import sys


def attach_parent_console():
    """Give a windowed process somewhere to print when run from a terminal.

    A windowed program starts with no standard output. If output was
    redirected to a file or pipe, Python already has it and nothing is done.
    Otherwise this attaches to the console of the process that started us.
    """
    if sys.stdout is not None and sys.stderr is not None:
        return
    try:
        import ctypes
        attached = ctypes.windll.kernel32.AttachConsole(-1)  # -1: the parent process
    except (ImportError, AttributeError, OSError):
        attached = 0
    for name in ("stdout", "stderr"):
        if getattr(sys, name) is None:
            try:
                stream = open("CONOUT$" if attached else "nul", "w", encoding="utf-8", errors="replace")
            except OSError:
                stream = open("nul", "w")
            setattr(sys, name, stream)
    if attached:
        print()  # start on a fresh line; the shell has already printed its prompt


if __name__ == "__main__":
    if len(sys.argv) > 1:
        attach_parent_console()
    from krolmeister_package.cli import main

    sys.exit(main())
