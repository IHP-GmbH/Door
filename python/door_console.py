#!/usr/bin/env python3
"""DOOR Command Line driver ??? persistent ROOM REPL.

Loaded by DOOR at startup (not meant to be run as __main__ alone).
Exposes ``room``, ``load``, ``define``, ``undefine``, and ``get_path`` in the session namespace.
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
    print("@@LIBMAN_DONE@@")
    sys.stdout.flush()
    sys.stderr.flush()
