# PDK lock

Technology PDK libraries in a Door project are **locked by default**. Writes that would overwrite PDK symbols (and other PDK cell views) are refused until the PDK is explicitly unlocked.

Unlocking does **not** make the foundry tree safe to edit. Overwriting PDK symbols is **at your own responsibility**.

## Default: locked

The lock sidecar lives **next to the project file**, not inside the PDK tree:

```
<projectDir>/<pdkName>.pdk.lock
```

Example: `sg13g2.projects` + PDK `ihp-sg13g2` → `ihp-sg13g2.pdk.lock`.

| Sidecar | State |
|---------|--------|
| **Missing** | PDK is **locked** (this is the default; old projects stay protected) |
| **Present** | PDK is **unlocked** |

The file is a small text marker (`unlocked=true`). Door does not store the lock inside `.projects`.

## Unlock / Lock in the project tree

Right-click the **top-level PDK node** in Projects (the expandable PDK, not a child library):

| Current state | Menu item |
|---------------|-----------|
| Locked | **Unlock PDK…** |
| Unlocked | **Lock PDK** |

**Unlock PDK…** asks for confirmation:

> Unlock PDK '…'?  
> Overwriting PDK symbols is at your own responsibility.

If you confirm and the sidecar is missing, Door **creates** `<pdkName>.pdk.lock`.

**Lock PDK** removes that sidecar. The PDK is locked again. Overlay or edited files are not deleted; Door simply refuses further PDK writes.

**Info** on the PDK node shows `Lock: locked` or `Lock: unlocked`.

## What is blocked while locked

On a PDK member library (`sg13g2_pr`, stdcell libs, …) Door refuses:

- New cell / new view (schematic, symbol, layout, spice, emsetup, …)
- Paste cell or view into the PDK library
- Delete cell or view
- Import / Add Existing Cell into the PDK library
- Convert views that write into the PDK library

The message is:

> PDK '…' is locked.  
> Overwriting PDK symbols is at your own responsibility.  
> Unlock the PDK from the PDK menu in the project tree to allow writes.

Design libraries that are **not** PDK members are unchanged.

Delete / rename of a **PDK library itself** stays disabled even after unlock (that would rewrite the PDK layout on disk).

## Schematic tools

When Door launches Xschem / Qucs-S it sets:

| Variable | Value |
|----------|--------|
| `DOOR_PDK_LOCKED` | `1` if the active project PDK is locked, `0` if unlocked |

Xschem (`integrations/room.tcl`) refuses **Save** / **Save as** when the target path is under `$PDK_ROOT/$PDK` and the PDK is locked (same warning: PDK is locked, overwrite is at your responsibility, unlock from the Door PDK menu). Restart the schematic tool after changing the lock so it picks up the new env.

KLayout is also started with `DOOR_PDK_LOCKED`. Layout files under a locked PDK library are still protected on the **Door** side (new/paste/delete/import). An already-open KLayout session is not a substitute for the Door lock.

## Workflow

1. Add the PDK to the project as usual (**Projects → Add New…**). No sidecar → locked.
2. Open and inspect PDK symbols; netlist against `$PDK_ROOT`.
3. Only if you must change a PDK symbol: **Unlock PDK…**, accept the responsibility warning, edit, then **Lock PDK** again.

Do not commit a stray `.pdk.lock` unless the project is meant to stay unlocked. Missing file is the safe default.
