#!/usr/bin/env python3
"""DOOR Command Line driver ??? persistent ROOM REPL.

Loaded by DOOR at startup (not meant to be run as __main__ alone).
Exposes ``room``, ``load``, ``define``, ``undefine``, ``get_path``, and Library Manager commands in the session namespace.
"""

from __future__ import annotations

import json
import os
import sys
import traceback

g = {"__name__": "__main__"}

try:
    import room

    g["room"] = room
except Exception as e:
    print("WARNING: import room failed: %s" % e, file=sys.stderr)


def load(path):
    """SKILL-style: run a whole file into the persistent Command Line namespace."""
    exec(open(path, encoding="utf-8-sig").read(), g)


def _emit(cmd, **payload):
    """Ask LibMan (parent process) to update project UI / .projects without reload dialog."""
    msg = {"cmd": cmd}
    msg.update(payload)
    # One line; LibMan strips these before showing Messages.
    sys.stdout.write("@@LIBMAN_JSON@@" + json.dumps(msg, ensure_ascii=False) + "\n")
    sys.stdout.flush()


def define(library, path):
    """
    Register an existing view file with the open LibMan project.

    Writes a define() into the current .projects (escaped) and updates the
    library/cell/view lists in-place ??? no reload prompt.
    """
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    _emit("define", library=str(library), path=abs_path)
    return abs_path


def undefine(library, path):
    """Remove a view registration from the open LibMan project (does not delete the file)."""
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    _emit("undefine", library=str(library), path=abs_path)
    return abs_path


def _lm_call(cmd, **payload):
    """Ask Door to run a Library Manager command and wait for OK / ERROR."""
    _emit(cmd, **payload)
    line = sys.stdin.readline()
    if not line:
        raise RuntimeError("%s: DOOR did not reply" % cmd)
    text = line.rstrip("\r\n")
    if text.startswith("ERROR:"):
        raise RuntimeError(text[6:].strip() or ("%s failed" % cmd))
    if text.startswith("OK:"):
        return text[3:]
    return None


def select(library, cell="", view=""):
    """Select a library, and optionally a cell and view, in the open project."""
    return _lm_call("select", library=str(library), cell=str(cell or ""), view=str(view or ""))


def copy_library(library):
    """Put a library on the Door copy buffer."""
    return _lm_call("copy_library", library=str(library))


def copy_cell(library, cell):
    """Put a cell on the Door copy buffer."""
    return _lm_call("copy_cell", library=str(library), cell=str(cell))


def copy_view(library, cell, view):
    """Put a view on the Door copy buffer."""
    return _lm_call("copy_view", library=str(library), cell=str(cell), view=str(view))


def paste_library(library, new_name=""):
    """Paste a copied library beside the source. Empty new_name picks a free name."""
    return _lm_call("paste_library", library=str(library), new_name=str(new_name or ""))


def paste_cell(cell, library, replace=False):
    """Paste the copied cell into library."""
    return _lm_call("paste_cell", cell=str(cell), dest_library=str(library), replace=bool(replace))


def paste_view(library, cell, replace=False):
    """Paste the copied view into library/cell."""
    return _lm_call("paste_view", library=str(library), cell=str(cell), replace=bool(replace))


def delete_library(library, delete_files=True):
    """Remove a library from the project. delete_files also removes the folder."""
    return _lm_call("delete_library", library=str(library), delete_files=bool(delete_files))


def delete_cell(library, cell, delete_files=True):
    """Remove a cell from the project. delete_files also removes the folder."""
    return _lm_call("delete_cell", library=str(library), cell=str(cell), delete_files=bool(delete_files))


def delete_view(library, cell, view, delete_files=True):
    """Remove a view from the project. delete_files also removes the file."""
    return _lm_call(
        "delete_view",
        library=str(library),
        cell=str(cell),
        view=str(view),
        delete_files=bool(delete_files),
    )


def rename_library(library, new_name):
    """Rename a library in the project, on disk when the folder name matches, and in .projects."""
    return _lm_call("rename_library", library=str(library), new_name=str(new_name))


def rename_cell(library, cell, new_name, update_instances=True):
    """Rename a cell. update_instances rewrites ROOM masters in this library."""
    return _lm_call(
        "rename_cell",
        library=str(library),
        cell=str(cell),
        new_name=str(new_name),
        update_instances=bool(update_instances),
    )


def rename_view(library, cell, view, new_name):
    """Rename a view file or emsetup folder and update its project registration."""
    return _lm_call(
        "rename_view",
        library=str(library),
        cell=str(cell),
        view=str(view),
        new_name=str(new_name),
    )


def create_library(library, path):
    """Create a library directory and register it in the open project."""
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    return _lm_call("create_library", library=str(library), path=abs_path)


def create_cell(library, cell):
    """Create a cell directory in library and show it in the cell list."""
    return _lm_call("create_cell", library=str(library), cell=str(cell))


def create_view(library, cell, view):
    """Create a view in library/cell. view is layout, schematic, symbol, gds, oas, lstr, spice, or emsetup."""
    return _lm_call("create_view", library=str(library), cell=str(cell), view=str(view))


def replay(path):
    """Replay command lines from a door.log file. Stops on the first error."""
    abs_path = os.path.abspath(os.path.expanduser(str(path)))
    return _lm_call("replay", path=abs_path)


def _lm_names(value):
    if value is None:
        return []
    if isinstance(value, str):
        return [part for part in value.replace(",", " ").split() if part]
    return [str(item) for item in value]


def category_create(library, name):
    """Create an empty category .group file in library."""
    return _lm_call("category_create", library=str(library), name=str(name))


def category_set_cells(library, category, cells):
    """Replace the cell list stored in a category .group file."""
    return _lm_call("category_set_cells", library=str(library), category=str(category), cells=_lm_names(cells))


def category_rename(library, category, new_name):
    """Rename a category .group file."""
    return _lm_call("category_rename", library=str(library), category=str(category), new_name=str(new_name))


def category_delete(library, category, delete_files=True):
    """Delete a category. delete_files removes the .group file."""
    return _lm_call(
        "category_delete",
        library=str(library),
        category=str(category),
        delete_files=bool(delete_files),
    )


def hierarchy_walk(library, cell, view="", skip_libraries=None):
    """Print reachable ROOM masters. PDK libraries and skip_libraries are listed separately."""
    return _lm_call(
        "hierarchy_walk",
        library=str(library),
        cell=str(cell),
        view=str(view or ""),
        skip_libraries=_lm_names(skip_libraries),
    )


def copy_wizard(
    mode,
    library,
    dest_library,
    cell="",
    view="",
    new_name="",
    views=None,
    skip_libraries=None,
    cell_filter="",
    view_filter="",
    update_instances="new_copies_only",
    replace=False,
):
    """Copy library objects. mode is simple, hierarchical, exact, or by_view."""
    return _lm_call(
        "copy_wizard",
        mode=str(mode),
        library=str(library),
        dest_library=str(dest_library),
        cell=str(cell or ""),
        view=str(view or ""),
        new_name=str(new_name or ""),
        views=_lm_names(views),
        skip_libraries=_lm_names(skip_libraries),
        cell_filter=str(cell_filter or ""),
        view_filter=str(view_filter or ""),
        update_instances=str(update_instances or "new_copies_only"),
        replace=bool(replace),
    )


def change_references(library, from_cell, to_cell):
    """Retarget ROOM instance masters in library from from_cell to to_cell."""
    return _lm_call(
        "change_references",
        library=str(library),
        from_cell=str(from_cell),
        to_cell=str(to_cell),
    )


def delete_by_view(library, cell_filter="", view_filter="", delete_files=True):
    """Delete views in library whose cell and view names match the filters."""
    return _lm_call(
        "delete_by_view",
        library=str(library),
        cell_filter=str(cell_filter or ""),
        view_filter=str(view_filter or ""),
        delete_files=bool(delete_files),
    )


def get_path():
    """
    Path of the current DOOR selection, with forward slashes.

    Selected view file, otherwise the cell's preferred view file, otherwise
    the library or PDK root. Safe to use as room.open(get_path()).
    """
    _emit("get_path")
    line = sys.stdin.readline()
    if not line:
        raise RuntimeError("get_path: DOOR did not reply")
    path = line.rstrip("\r\n")
    if not path:
        raise RuntimeError("get_path: select a project, cell, or view")
    return path


g["load"] = load
g["define"] = define
g["undefine"] = undefine
g["get_path"] = get_path
g["select"] = select
g["copy_library"] = copy_library
g["copy_cell"] = copy_cell
g["copy_view"] = copy_view
g["paste_library"] = paste_library
g["paste_cell"] = paste_cell
g["paste_view"] = paste_view
g["delete_library"] = delete_library
g["delete_cell"] = delete_cell
g["delete_view"] = delete_view
g["rename_library"] = rename_library
g["rename_cell"] = rename_cell
g["rename_view"] = rename_view
g["create_library"] = create_library
g["create_cell"] = create_cell
g["create_view"] = create_view
g["replay"] = replay
g["category_create"] = category_create
g["category_set_cells"] = category_set_cells
g["category_rename"] = category_rename
g["category_delete"] = category_delete
g["hierarchy_walk"] = hierarchy_walk
g["copy_wizard"] = copy_wizard
g["change_references"] = change_references
g["delete_by_view"] = delete_by_view

sys.stdout.flush()
sys.stderr.flush()

while True:
    header = sys.stdin.readline()
    if not header:
        break
    header = header.strip()
    if not header:
        continue
    try:
        nbytes = int(header)
    except ValueError:
        print("ERROR: bad command header: %r" % (header,), file=sys.stderr)
        print("@@LIBMAN_DONE@@")
        sys.stdout.flush()
        sys.stderr.flush()
        continue
    buf = sys.stdin.read(nbytes)
    if len(buf) < nbytes:
        break
    src = buf if isinstance(buf, str) else buf.decode("utf-8", "replace")
    # Silent attribute completion for the Command Line (no Messages echo).
    if src.startswith("@@COMPLETE@@"):
        expr = src[len("@@COMPLETE@@") :].strip()
        names = []
        type_name = ""
        try:
            if expr.isidentifier() and expr in g:
                obj = g[expr]
                type_name = type(obj).__name__
                names = [n for n in dir(obj) if isinstance(n, str) and not n.startswith("_")]
                names.sort()
        except BaseException:
            names = []
            type_name = ""
        _emit("completions", receiver=expr, type=type_name, names=names)
        print("@@LIBMAN_DONE@@")
        sys.stdout.flush()
        sys.stderr.flush()
        continue
    try:
        try:
            code = compile(src, "<libman>", "eval")
        except SyntaxError:
            code = None
        if code is not None:
            result = eval(code, g, g)
            if result is not None:
                print(repr(result))
        else:
            exec(compile(src, "<libman>", "exec"), g, g)
    except SystemExit:
        raise
    except BaseException:
        traceback.print_exc()
        print("@@LIBMAN_FAIL@@")
    print("@@LIBMAN_DONE@@")
    sys.stdout.flush()
    sys.stderr.flush()
