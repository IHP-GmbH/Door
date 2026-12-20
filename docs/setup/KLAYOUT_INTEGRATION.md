# KLayout integration

DOOR opens layout views (`gds`, `oas`, `lstr`, `layout` / `*.layout.room`) in [KLayout](https://www.klayout.de/) via a persistent **KLayout server** — a background KLayout instance that polls a JSON command file.

## Tool Manager setup

| Property | Typical value |
|----------|----------------|
| **Layout** tool | Path to `klayout` (or `klayout.exe`) |
| **LayoutViews** | `gds,oas,lstr,layout` (default includes `core` alias for layout ROOM) |

Schematic/symbol views use a separate tool (e.g. Xschem via WSL); see [Xschem integration](XSCHEM_INTEGRATION.md).

## Opening layouts

### Double-click on the layout view root

Double-click the **view node** itself (`gds`, `oas`, `lstr`, or `layout`) — not a cell inside the expanded hierarchy.

Double-click **opens KLayout** and does **not** expand or collapse the tree node (use the arrow/disclosure control or single-click expand for hierarchy browsing).

DOOR:

1. Resolves the file path sent to KLayout (GDS/OAS/LStream directly; `*.layout.room` natively when the [mroom](https://github.com/adatsuk/KLayout-roomdb) streamer is installed).
2. Picks a **root cell** to activate (see [Root cell selection](#root-cell-selection)).
3. Starts KLayout with the server script if needed, then sends an `open` command with the file and cell name.
4. On a later double-click on the same layout root while KLayout is already running, sends a `select` command (file is not reloaded).

### Double-click on a hierarchy cell

Double-click a **child cell** under the layout view. DOOR always opens/selects that exact cell name.

## Root cell selection

When you open the layout **view root**, DOOR chooses the KLayout cell as follows:

| Priority | Rule | Example |
|----------|------|---------|
| 1 | DOOR **group name** (selected cell in the groups list) if that name exists in the layout file | Group `sg13g2_io`, GDS contains `sg13g2_io` → opens `sg13g2_io` |
| 2 | **Single top cell** in the file hierarchy | One wrapper cell `TOP` with children shown in the tree → opens `TOP` |
| 3 | **First top cell** (sorted) when several top-level cells exist | `sg13g2_stdcell.layout.room` with 84 stdcells, group `sg13g2_stdcell` not in file → opens first cell alphabetically (e.g. `sg13g2_and2_1`) |
| 4 | No matching cell | File opens without an explicit cell selection (KLayout default) |

Hierarchy is taken from the in-memory cache when the tree was expanded; otherwise DOOR reads it synchronously from the file (GDS/OAS/LStream/ROOM parsers).

This matches the tree rules for ROOM layout: a single wrapper top cell is shown as its children in the UI, but KLayout still activates the real top cell when you open the layout root.

## KLayout server protocol

Commands are written as JSON to a temp file (`libman_klayout_cmd_<pid>.json`), polled every 250 ms by an embedded Python script started with `klayout -rr <script>`.

| Action | Fields | Behaviour |
|--------|--------|-----------|
| `open` | `file`, `cell` | Load layout into a view (same-view mode); select `cell` if non-empty; zoom fit |
| `select` | `file`, `cell` | Switch to an already open view; select `cell`; zoom fit |

An `.alive` sidecar file reports the server PID for health checks.

## ROOM layout files

`*.layout.room` files are passed **directly** to KLayout (no temporary GDS export) when the mroom plugin is available. Build it from [KLayout-roomdb](https://github.com/adatsuk/KLayout-roomdb) (or link `integrations/klayout/mroom` from CommonDB into your KLayout tree).

See also: [ROOM integration](ROOM_INTEGRATION.md).

## Layout XOR

Compare two layout views (`gds`, `oas`, `lstr`, `layout` / `*.layout.room`) from the views context menu — same two-step flow as copy/paste:

1. Right-click the **first** layout view (or a cell under it) → **XOR...**  
   DOOR remembers `library/cell/view` and logs:  
   `XOR: 'lib/group/view' selected for XOR. Choose a second layout...`
2. Right-click the **second** layout view → **XOR with &lt;first&gt;**  
   DOOR starts a separate KLayout batch process (`klayout -b -r &lt;script&gt;`), not the interactive server.
3. Per-layer XOR counts and the summary are streamed into the DOOR log (`textMessages`).
4. If differences exist, a clickable temp GDS link is logged. The file contains:
   - **master** cell tree (first operand)
   - **XOR_DIFF** — differing shapes only
   - **COMPARE** — both instanced together  

   Clicking the link opens cell **COMPARE** so master and differences are visible in one window.

**ROOM layouts:** operands may be `*.layout.room`. The batch KLayout must be the same build that has the **mroom** streamer (KLayout-roomdb). Otherwise the script prints a hint and exits with an error.

**Clear XOR selection** cancels a pending first operand. After a successful start, the pending selection is cleared.

Cell resolution matches open-layout rules (selected hierarchy cell, else preferred root cell for the group).

## Environment

Door starts KLayout with a **scrubbed** process environment (`buildKLayoutLaunchEnvironment` in `src/klayout_tools.cpp`): only an allowlist is copied from Door’s own process. That avoids inheriting Door’s `PYTHONPATH` / `LD_LIBRARY_PATH` (Door’s bundled Qt would otherwise break KLayout).

Forwarded for PDK / user config (Door#11 / #24):

| Variable | Source |
|----------|--------|
| `KLAYOUT_HOME` | Passthrough if set; otherwise Door defaults to `%USERPROFILE%\KLayout` / `~/.klayout` when a project PDK is bound |
| `PDK_ROOT` / `PDK` | **Project wins** when a technology PDK is added via **Projects → Add New…**. If the project has no PDK, Door passes through the shell values |
| `DOOR_PDK_LOCKED` | `1` when the project PDK is locked (default; missing `<pdk>.pdk.lock` next to `.projects`), `0` when unlocked. See [PDK lock](PDK_LOCK.md) |
| `KLAYOUT_PATH` | With a project PDK: `$KLAYOUT_HOME;$PDK_ROOT/$PDK/libs.tech/klayout` (+ `…/klayout/tech` when present — IHP DRC/LVS menu macros), then any **extra** folders from the shell's `KLAYOUT_PATH`. Without a project PDK: shell `KLAYOUT_PATH` as-is |

Add `ihp-sg13g2` (or the Open-PDK tech folder) to the project for a self-contained Layout launch. Or export `PDK_ROOT`/`PDK` (and optionally `KLAYOUT_PATH`) before starting Door when the project has no PDK.

## Troubleshooting

| Symptom | Check |
|---------|--------|
| KLayout does not start | **Layout** tool path in Tool Manager; executable exists |
| PDK scripts cannot find PDK | Add the tech folder via **Projects → Add New…**, or export `PDK_ROOT`/`PDK` before starting Door |
| No SG13_dev PCells | Bind Open-PDK tech; restart KLayout from Door (needs `libs.tech/klayout` on `KLAYOUT_PATH` + autorun bootstrap) |
| No **SG13G2 PDK** menu (DRC/LVS) | Per IHP docs: `KLAYOUT_PATH` must include both `libs.tech/klayout` and `libs.tech/klayout/tech` (Door sets both). Restart KLayout; check Tools→Technologies `sg13g2` base path is the project PDK, not a stale `%USERPROFILE%\KLayout` copy |
| Custom `~`-replacement / plugins missing | Export `KLAYOUT_HOME` (and optionally `KLAYOUT_PATH`) before starting Door |
| File opens but wrong/empty cell | Group name may not exist in file; expand layout tree once so hierarchy cache is warm |
| `*.layout.room` not recognized | mroom streamer not installed in KLayout |
| Second double-click does nothing | KLayout server died; close KLayout and double-click again to restart |
| Double-click expands tree instead of opening | Expected: only **child cells** expand; layout **root** opens KLayout. Use the disclosure arrow to expand |
| XOR menu missing | Select a layout view (`gds`/`oas`/`lstr`/`layout`) or a cell under it |
| XOR fails to start | Same Layout tool as open; `klayout -b` must be available |
| XOR on `*.layout.room` fails | mroom plugin required in the same KLayout used by the Layout tool |

More: [Troubleshooting](../reference/TROUBLESHOOTING.md).
