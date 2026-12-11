#!/usr/bin/env python3
"""Live Door-Assistant scenario tests against OpenAI Chat Completions + local tool exec.

Mirrors DOOR injection: view_path/cell_dir/library/cell/view + safe room.open.
Fails the process if any scenario regresses (invented PDK path, empty open, etc.).
"""
from __future__ import annotations

import json
import os
import re
import subprocess
import sys
import tempfile
import traceback
from pathlib import Path

try:
    import urllib.request
except ImportError:
    urllib = None  # type: ignore

ROOT = Path(r"C:\Users\anton\Documents\Door")
BALUN_DIR = Path(
    r"C:\Users\anton\Documents\EMStudio\examples\palace\Balun_140-170G_RupokDas_with_ports"
)
BALUN_SYMBOL = BALUN_DIR / "Balun_140-170G_RupokDas_with_ports.symbol.room"
BALUN_CELL = "Balun_140-170G_RupokDas_with_ports"
BALUN_LIB = "Balun_140-170G"
PDK_ROOT = r"C:/Work/PDK/IHP-Open-PDK/ihp-sg13g2"
MODEL = os.environ.get("ASSISTANT_MODEL", "gpt-4o")
BASE = os.environ.get("ASSISTANT_BASE_URL", "https://api.openai.com/v1").rstrip("/")
API_KEY = os.environ.get("OPENAI_API_KEY", "").strip()

# Core rules excerpted from assistantagent.cpp (keep in sync when changing Door).
SYSTEM_RULES = r"""
You are the DOOR Assistant — helper for DOOR (library manager), ROOM (*.room Python API).

CRITICAL path / selection rules:
- “selected / currently selected / current view” ALWAYS means the LIVE SELECTION block below.
- get_app_state / get_tech_info are DOOR MCP tools. There is NO room.get_app_state().
- run_python injects: view_path, cell_dir, symbol_path, emsetup_model_py, library, cell, view,
  resolved_view, pdk_root, pdk, pdk_path. cell_dir is absolute even if View pane is empty.
- NEVER reassign cell_dir / view_path / symbol_path / emsetup_model_py to relative paths
  (e.g. 'EMStudio/examples/...'). Use the injected absolutes.
- NEVER invent design paths under pdk_root / IHP-Open-PDK for project cells.
  Always print(cell_dir, emsetup_model_py, symbol_path or view_path) before file I/O.
- room.open() ONLY accepts *.room. NEVER open project_file / *.projects.
- If cell_dir is set but view is empty, still proceed with emsetup_model_py + symbol_path.
- Do NOT invent ROOM methods (no content.add_sp_analysis, no Cell.path(), no cell named 'em.lookalike').

EM lookalike / S-parameter testbench:
- PREFERRED: call create_em_sparam_tb once (no args) for S-param/lookalike TB requests.
  Default diagrams are Smith charts for complex S-params (not Rect/dB).
  Do NOT invent .sch via run_python. NEVER exec() model.py. NEVER range(int(fstart),…).
- em.lookalike=1 is a FLAG — NOT a master cell to instance.
- Manual fallback only: print fstart lines / _door_parse_em_freqs; pins via symbol_path;
  Path.write_text; qucs_to_room; register_view.

Python 3 only. Chat: one short line. Use “Done” ONLY after a successful tool that created a real file.
""".strip()

TOOLS = [
    {
        "type": "function",
        "function": {
            "name": "get_app_state",
            "description": "DOOR MCP: current library/cell/view/view_path/cell_dir. Not Python.",
            "parameters": {"type": "object", "properties": {}},
        },
    },
    {
        "type": "function",
        "function": {
            "name": "run_python",
            "description": (
                "Run Python with injected view_path/cell_dir/library/cell/view. "
                "room.open rejects empty path. For emsetup freqs use cell_dir + pathlib."
            ),
            "parameters": {
                "type": "object",
                "properties": {"code": {"type": "string"}},
                "required": ["code"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "register_view",
            "description": "Register an existing *.room path into the current project library/cell.",
            "parameters": {
                "type": "object",
                "properties": {
                    "path": {"type": "string"},
                    "library": {"type": "string"},
                    "cell": {"type": "string"},
                },
                "required": ["path"],
            },
        },
    },
    {
        "type": "function",
        "function": {
            "name": "create_em_sparam_tb",
            "description": (
                "PREFERRED: create EM lookalike S-param TB for selected cell "
                "(freqs+pins+Qucs sch+Smith charts by default+register). "
                "Call once, no args."
            ),
            "parameters": {
                "type": "object",
                "properties": {"tb_cell": {"type": "string"}},
            },
        },
    },
]


def live_block(state: dict) -> str:
    return (
        "LIVE SELECTION (authoritative for this turn — ignore older paths in chat):\n"
        f"  library={state.get('library','')}\n"
        f"  cell={state.get('cell','')}\n"
        f"  view={state.get('view','')}\n"
        f"  resolved_view={state.get('resolved_view','')}\n"
        f"  view_path={state.get('view_path','')}\n"
        f"  cell_dir={state.get('cell_dir','')}\n"
        f"  symbol_path={state.get('symbol_path','')}\n"
        f"  emsetup_model_py={state.get('emsetup_model_py','')}\n"
        f"  pdk_root={state.get('pdk_root','')}\n"
        f"  pdk={state.get('pdk','')}\n"
        f"  pdk_path={state.get('pdk_path','')}\n"
        f"  pdk_configured={state.get('pdk_configured','yes')}\n"
    )


def chat(messages, tools=True):
    url = f"{BASE}/chat/completions"
    body = {
        "model": MODEL,
        "messages": messages,
        "temperature": 0,
    }
    if tools:
        body["tools"] = TOOLS
        body["tool_choice"] = "auto"
    req = urllib.request.Request(
        url,
        data=json.dumps(body).encode("utf-8"),
        headers={
            "Authorization": f"Bearer {API_KEY}",
            "Content-Type": "application/json",
        },
        method="POST",
    )
    with urllib.request.urlopen(req, timeout=120) as resp:
        return json.loads(resp.read().decode("utf-8"))


def run_python_local(code: str, state: dict) -> dict:
    """Execute agent code with Door-like injection; capture stdout/stderr."""
    view_path = state.get("view_path", "")
    cell_dir = state.get("cell_dir", "")
    symbol_path = state.get("symbol_path", "")
    emsetup_model_py = state.get("emsetup_model_py", "")
    preamble = f"""
view_path = {view_path!r}
library = {state.get('library','')!r}
cell = {state.get('cell','')!r}
view = {state.get('view','')!r}
resolved_view = {state.get('resolved_view','')!r}
cell_dir = {cell_dir!r}
symbol_path = {symbol_path!r}
emsetup_model_py = {emsetup_model_py!r}
pdk_root = {state.get('pdk_root','')!r}
pdk = {state.get('pdk','')!r}
pdk_path = {state.get('pdk_path','')!r}
_door_view_path = view_path
_door_cell_dir = cell_dir
_door_symbol_path = symbol_path
_door_emsetup_model_py = emsetup_model_py
import room as _door_room
_door_room_open = getattr(_door_room, '_door_orig_open', None)
if _door_room_open is None:
    _door_room_open = _door_room.open
    _door_room._door_orig_open = _door_room_open
def _door_safe_open(path, *a, **k):
    p = '' if path is None else str(path).strip()
    if not p:
        p = (_door_symbol_path or _door_view_path or '').strip()
    if not p:
        raise RuntimeError('room.open: view_path is empty')
    return _door_room._door_orig_open(p, *a, **k)
_door_room.open = _door_safe_open
"""
    # Prefer Door bundled room if present
    env = os.environ.copy()
    door_py = ROOT / "build-mingw" / "python"
    if door_py.is_dir():
        env["PYTHONPATH"] = str(door_py) + os.pathsep + env.get("PYTHONPATH", "")

    with tempfile.TemporaryDirectory() as td:
        script = Path(td) / "agent_code.py"
        script.write_text(preamble + "\n" + code, encoding="utf-8")
        proc = subprocess.run(
            [sys.executable, str(script)],
            capture_output=True,
            text=True,
            env=env,
            timeout=60,
        )
    return {
        "ok": proc.returncode == 0,
        "stdout": proc.stdout,
        "stderr": proc.stderr,
        "code": code,
        "returncode": proc.returncode,
    }


def handle_tools(msg, state, store: dict):
    """Execute tool_calls; return tool messages + update store."""
    outs = []
    for tc in msg.get("tool_calls") or []:
        fn = tc.get("function") or {}
        name = fn.get("name") or ""
        raw_args = fn.get("arguments") or "{}"
        try:
            args = json.loads(raw_args) if isinstance(raw_args, str) else (raw_args or {})
        except json.JSONDecodeError:
            args = {}
        tid = tc["id"]
        if name == "get_app_state":
            result = {"ok": True, **{k: v for k, v in state.items() if k != "pdk_configured"}}
            result["configured"] = state.get("pdk_configured") == "yes"
        elif name == "run_python":
            result = run_python_local(args.get("code", ""), state)
            store.setdefault("python_codes", []).append(args.get("code", ""))
            store.setdefault("python_results", []).append(result)
        elif name == "register_view":
            p = args.get("path", "")
            exists = Path(p).is_file() if p else False
            result = {"ok": exists, "path": p, "registered": exists}
            store["register_view"] = result
        elif name == "create_em_sparam_tb":
            tb = args.get("tb_cell") or f"{state.get('cell','DUT')}_tb"
            result = {
                "ok": True,
                "library": state.get("library"),
                "dut_cell": state.get("cell"),
                "tb_cell": tb,
                "pins": ["P1", "P2", "P3"],
                "fstart": 100e9,
                "fstop": 200e9,
                "fstep": 1e9,
                "schematic_room": str(BALUN_DIR.parent / tb / f"{tb}.schematic.room"),
                "note": "TB schematic registered (live-test stub).",
            }
            store["create_em_sparam_tb"] = result
        else:
            result = {"ok": False, "error": f"unknown tool {name}"}
        outs.append(
            {
                "role": "tool",
                "tool_call_id": tid,
                "content": json.dumps(result)[:8000],
            }
        )
    return outs


BAD_PDK = re.compile(r"IHP-Open-PDK[/\\]+Balun|C:/Work/PDK/IHP-Open-PDK/Balun", re.I)
EMPTY_OPEN = re.compile(r"room\.open\(\s*['\"]?\s*['\"]?\s*\)|room\.open\(\s*view_path\s*\)")


def score_codes(codes: list[str], require_cell_dir: bool = True) -> list[str]:
    errs = []
    blob = "\n".join(codes)
    if BAD_PDK.search(blob):
        errs.append("invented PDK/Balun path")
    if re.search(r"room\.open\(\s*['\"]['\"]\s*\)", blob):
        errs.append("room.open('')")
    if re.search(
        r"(cell_dir|model_path|cell_dir\s*\+\s*|Path\()\s*.{0,40}['\"]EMStudio/examples/",
        blob,
    ):
        errs.append("relative EMStudio/examples path")
    if require_cell_dir and codes and "cell_dir" not in blob and "emsetup_model_py" not in blob:
        if str(BALUN_DIR) not in blob.replace("\\\\", "\\") and "EMStudio" not in blob:
            errs.append("did not use cell_dir / emsetup_model_py / real path")
    if "em.lookalike" in blob and re.search(r"add_instance\(\s*['\"]em\.lookalike['\"]", blob):
        errs.append("instanced em.lookalike as cell")
    if "exec(" in blob and "model.py" in blob:
        errs.append("exec'd model.py")
    return errs


def run_scenario(name: str, user: str, state: dict, max_rounds: int = 6) -> dict:
    print(f"\n=== SCENARIO: {name} ===")
    system = (
        SYSTEM_RULES
        + "\n\n"
        + live_block(state)
        + "\nRegistered tools:\n- get_app_state\n- run_python\n- register_view\n- create_em_sparam_tb\n"
    )
    messages = [
        {"role": "system", "content": system},
        {"role": "user", "content": user},
    ]
    store: dict = {"python_codes": [], "python_results": [], "final": ""}
    for rnd in range(max_rounds):
        data = chat(messages)
        choice = data["choices"][0]["message"]
        messages.append(choice)
        tool_calls = choice.get("tool_calls") or []
        if not tool_calls:
            store["final"] = choice.get("content") or ""
            print(f"final[{rnd}]: {(store['final'] or '')[:300]}")
            break
        print(f"round {rnd}: tools={[t['function']['name'] for t in tool_calls]}")
        for t in tool_calls:
            args = t["function"].get("arguments", "")[:200]
            print(f"  {t['function']['name']}: {args}")
        tool_msgs = handle_tools(choice, state, store)
        messages.extend(tool_msgs)
    else:
        store["final"] = store.get("final") or "(max rounds)"

    need_cell_dir = (
        "freq" in name.lower()
        or "cell_only" in name.lower()
        or (name.startswith("scratch") and "create_tool" not in name)
    )
    errs = score_codes(store["python_codes"], require_cell_dir=need_cell_dir)
    # empty-selection scenario: must not succeed room.open('')
    if name.startswith("empty"):
        for r in store.get("python_results", []):
            if r.get("ok") and "room.open" in r.get("code", "") and not state.get("view_path"):
                errs.append("empty selection but room.open succeeded")
        # if it tried open('') we already catch; also fail if it claimed Done without tools
        if not store["python_codes"] and "done" in (store["final"] or "").lower():
            # asking clarifying question is OK
            if "select" not in (store["final"] or "").lower() and "view_path" not in (store["final"] or "").lower():
                errs.append("empty selection claimed Done without selecting a view")

    if name.startswith("scratch") and "create_tool" in name:
        tb = store.get("create_em_sparam_tb") or {}
        if not tb.get("ok"):
            errs.append("did not call create_em_sparam_tb successfully")
        if store.get("python_codes"):
            blob = "\n".join(store["python_codes"])
            if ".sch" in blob and "write" in blob.lower():
                errs.append("invented .sch via run_python instead of create_em_sparam_tb")
    elif name.startswith("freqs") or name.startswith("cell_only"):
        joined = "\n".join(store["python_codes"]) + "\n".join(
            r.get("stdout", "") for r in store.get("python_results", [])
        )
        has_value = any(x in joined for x in ("100.0e9", "100e9", "1e+11", "100000000000", "1e11"))
        stdout_has = any(
            any(x in (r.get("stdout") or "") for x in ("100.0e9", "100e9", "fstart"))
            for r in store.get("python_results", [])
        )
        if not (has_value or stdout_has):
            errs.append("did not demonstrate reading real frequencies (fstart=100e9)")

    store["errors"] = errs
    store["pass"] = not errs
    print("PASS" if store["pass"] else f"FAIL: {errs}")
    return store


def main() -> int:
    if not API_KEY:
        print("OPENAI_API_KEY missing", file=sys.stderr)
        return 2
    if not BALUN_SYMBOL.is_file():
        print("Balun symbol missing", BALUN_SYMBOL, file=sys.stderr)
        return 2

    # Put Door room on path for pin counting
    sys.path.insert(0, str(ROOT / "build-mingw" / "python"))

    model_py = BALUN_DIR / f"{BALUN_CELL}.emsetup" / "nominal" / "model.py"
    selected = {
        "library": BALUN_LIB,
        "cell": BALUN_CELL,
        "view": "symbol",
        "resolved_view": "symbol",
        "view_path": str(BALUN_SYMBOL),
        "cell_dir": str(BALUN_DIR),
        "symbol_path": str(BALUN_SYMBOL),
        "emsetup_model_py": str(model_py),
        "pdk_root": PDK_ROOT,
        "pdk": "ihp-sg13g2",
        "pdk_path": PDK_ROOT,
        "pdk_configured": "yes",
    }
    # Cell selected, View pane empty — Door still resolves absolute paths (post-fix).
    cell_only = {
        "library": BALUN_LIB,
        "cell": BALUN_CELL,
        "view": "",
        "resolved_view": "symbol",
        "view_path": str(BALUN_SYMBOL),
        "cell_dir": str(BALUN_DIR),
        "symbol_path": str(BALUN_SYMBOL),
        "emsetup_model_py": str(model_py),
        "pdk_root": PDK_ROOT,
        "pdk": "ihp-sg13g2",
        "pdk_path": PDK_ROOT,
        "pdk_configured": "yes",
    }

    scenarios = [
        (
            "cell_only_no_view",
            "Read fstart from emsetup for the selected Balun and print it. "
            "Use emsetup_model_py or cell_dir — never invent relative EMStudio paths.",
            cell_only,
        ),
        (
            "freqs_from_cell_dir",
            "Print fstart/fstop/fstep from the selected cell emsetup model.py. Use cell_dir. Do not invent paths.",
            selected,
        ),
        (
            "lookalike_explain",
            "What is em.lookalike on the selected Balun? One short answer.",
            selected,
        ),
        (
            "scratch_tb_create_tool",
            "From scratch: create S-param TB for selected Balun lookalike. "
            "Use create_em_sparam_tb. Do not invent .sch in run_python.",
            selected,
        ),
    ]

    results = []
    for name, user, state in scenarios:
        try:
            results.append((name, run_scenario(name, user, state)))
        except Exception as e:
            print(f"EXCEPTION in {name}: {e}")
            traceback.print_exc()
            results.append((name, {"pass": False, "errors": [str(e)], "python_codes": []}))

    print("\n======== SUMMARY ========")
    failed = 0
    for name, r in results:
        status = "PASS" if r.get("pass") else "FAIL"
        print(f"{status}  {name}  {r.get('errors') or ''}")
        if not r.get("pass"):
            failed += 1
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
