# Part of the Krolmeister Project (2019-2026).

"""What spec_layouts.py and spec_scripted.py share: the published form of a generated page, and writing it (or, with
--check, comparing it with the page on disk)."""

import os
import re
import sys


def published(text):
    """The text as a published page may hold it: the design decisions' numbers that source comments carry are left
    out (the decisions themselves are not published); prose is wrapped to the page's width."""
    text = re.sub(r" \(DD-\d+\)", "", text)
    text = re.sub(r"\(DD-\d+(?:, DD-\d+)*[;:,] ", "(", text)
    text = re.sub(r"(?:, | and |; )DD-\d+", "", text)
    text = re.sub(r" ?DD-\d+", "", text)
    return wrap_prose(text)


WIDTH = 120
LIST_ITEM = re.compile(r"^(- |\d+\. )")


def wrap_prose(text):
    """The text with every line of prose longer than WIDTH broken at spaces (a list item's further lines indented
    under its text); code blocks, tables and headings are left as they are, and no line is made to begin as a list
    item, a heading or a table row would."""
    out = []
    fenced = False
    for line in text.split("\n"):
        if line.startswith("```"):
            fenced = not fenced
        if fenced or line.startswith(("```", "|", "#")) or len(line) <= WIDTH:
            out.append(line)
            continue
        lead = line[:len(line) - len(line.lstrip(" "))]
        item = LIST_ITEM.match(line.lstrip(" "))
        indent = lead + (" " * len(item.group(0)) if item else "")
        current = lead
        for word in line.split():
            if current == lead:
                current += word
            elif len(current) + 1 + len(word) > WIDTH and not re.match(r"^(-|\+|\*|\d+\.|#+|\||>)$|^(\d+\.|#)", word):
                out.append(current)
                current = indent + word
            else:
                current += " " + word
        out.append(current)
    return "\n".join(out)


def write_page(out, text, tool):
    """Writes the page's published text to the file out; with --check given, writes nothing and exits with 1 if the
    file does not hold it (tool: the script to run to bring it up to date)."""
    text = published(text)
    if "--check" in sys.argv:
        try:
            with open(out, encoding="utf-8") as f:
                same = f.read() == text
        except OSError:
            same = False
        print("up to date" if same else "out of date: run " + tool)
        sys.exit(0 if same else 1)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    print("wrote %s (%d lines)" % (out, text.count("\n")))
