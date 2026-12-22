# Part of the Krolmeister Project (2019-2026).

"""Each title's behavior switches, from the engine's game feature table (core/data/game-features.json) and a package's
own table laid over it (its manifest's "game_features"), resolved as the engine resolves them.

    python game_features.py TITLE              a title's features and layouts, from the engine's table
    python game_features.py PACKAGE.krolpkg    a package's game's, with the package's own table laid over it
"""

import json
import os
import sys
import zipfile

TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "core", "data", "game-features.json")


def bundled():
    """The engine's own table."""
    with open(TABLE, encoding="utf-8") as f:
        return json.load(f)


def resolve(table, title, override=None):
    """(sorted features, layouts) of `title`: the table's steps, then the override's, in order. A step with "from"
    starts from that title's switches, one without from its own title's (none for a title not yet met); it adds,
    drops and sets layouts (0, "" or None drops one). None when no step names the title."""
    out = {}
    for step in list(table.get("titles") or []) + list((override or {}).get("titles") or []):
        name = str(step["title"])
        if "from" in step:
            if str(step["from"]) not in out:
                raise ValueError("title %s builds on %s, which is not listed before it" % (name, step["from"]))
            features, layouts = out[str(step["from"])]
        else:
            features, layouts = out.get(name, (set(), {}))
        features = (set(features) | set(step.get("add") or ())) - set(step.get("drop") or ())
        layouts = dict(layouts)
        layouts.update(step.get("layouts") or {})
        out[name] = (features, layouts)
    if title not in out:
        return None
    features, layouts = out[title]
    return sorted(features), {k: v for k, v in sorted(layouts.items()) if v}


def of_manifest(manifest, table=None):
    """(features, layouts) of a package's game by its manifest: its canonical number looked up in the engine's table
    with the package's own table laid over it; ([], {}) for a game neither lists."""
    canonical = (manifest.get("game") or {}).get("canonical")
    if canonical is None:
        return [], {}
    found = resolve(table if table is not None else bundled(), str(canonical), manifest.get("game_features"))
    return found if found is not None else ([], {})


def of_package(path, table=None):
    with zipfile.ZipFile(path) as zf:
        return of_manifest(json.loads(zf.read("manifest.json").decode("utf-8")), table)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    if os.path.isfile(sys.argv[1]):
        found = of_package(sys.argv[1])
    else:
        found = resolve(bundled(), sys.argv[1]) or ([], {})
    print(json.dumps({"features": found[0], "layouts": found[1]}, indent=1))
