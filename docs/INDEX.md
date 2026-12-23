# 📚 DOOR Documentation Index

<p align="center">
  <img src="libman-logo.png" alt="DOOR logo" width="220">
</p>

Welcome! This is your central hub for all DOOR documentation. Use the sections below to find what you need.

DOOR integrates **[ROOM](https://github.com/IHP-GmbH/Room)** for cell views and converters — see [ROOM integration](setup/ROOM_INTEGRATION.md) and the [ROOM API docs](https://ihp-gmbh.github.io/Room/).

---

## 🚀 Quick Links (What Do You Want to Do?)

| Goal | Document |
|------|----------|
| **I'm new here** | [Quick Start](getting-started/QUICK_START.md) (5 min) |
| **I want to build** | [Build guide](BUILD.md) · [Dependencies](getting-started/DEPENDENCIES.md) |
| **Set up VS Code** | [VS Code Setup Guide](setup/VSCODE_SETUP.md) (10 min) |
| **Need help fast** | [Quick Reference](reference/QUICK_REFERENCE.md) (2 min) |
| **Customize tasks** | [Advanced Setup](reference/VSCODE_ADVANCED.md) (15 min) |
| **Troubleshoot** | [Troubleshooting Guide](reference/TROUBLESHOOTING.md) (5 min) |
| **Verify setup** | [Verification Checklist](getting-started/SETUP_VERIFICATION.md) (5 min) |
| **File organization** | [Directory Structure](setup/DIRECTORY_STRUCTURE.md) (3 min) |
| **Edit project file** | [Project Editor](setup/PROJECT_EDITOR.md) (5 min) |
| **Lock / unlock a PDK** | [PDK lock](setup/PDK_LOCK.md) (3 min) |
| **Import GDS/Xschem/Qucs/OAS** | [Import](setup/IMPORT.md) (5 min) |
| **Python Command Line (ROOM)** | [Python console](setup/PYTHON_CONSOLE.md) (3 min) |
| **Session log** | `door.log` next to the project — see [Python console](setup/PYTHON_CONSOLE.md) |
| **Schematic (Windows)** | [Xschem + WSL](setup/XSCHEM_INTEGRATION.md) · [Qucs-S](setup/QUCS_INTEGRATION.md) |

---

## 📂 Documentation by Category

### 🎯 Getting Started (Read First!)
Quick guides to get you up and running:

1. **[Quick Start](getting-started/QUICK_START.md)** - Start here if new
2. **[Build guide](BUILD.md)** - qmake vs CMake, Cap'n Proto, CI, Windows
3. **[Dependencies](getting-started/DEPENDENCIES.md)** - Install required libraries (⚠️ ZLIB needed)
4. **[Setup Verification](getting-started/SETUP_VERIFICATION.md)** - Verify your setup

### ⚙️ Setup & Configuration
Detailed setup and configuration information:

1. **[VS Code Setup](setup/VSCODE_SETUP.md)** - Complete VS Code configuration guide
2. **[Directory Structure](setup/DIRECTORY_STRUCTURE.md)** - Where everything is located
3. **[ROOM integration](setup/ROOM_INTEGRATION.md)** - [ROOM](https://github.com/IHP-GmbH/Room) fetch/build ([API docs](https://ihp-gmbh.github.io/Room/))
4. **[Python Command Line](setup/PYTHON_CONSOLE.md)** - Interactive `import room` under Messages
5. **[KLayout integration](setup/KLAYOUT_INTEGRATION.md)** - Layout views, server, root cell selection
6. **[Project Editor](setup/PROJECT_EDITOR.md)** - Edit `define(library, path)` entries (`Ctrl+E`)
7. **[PDK lock](setup/PDK_LOCK.md)** - PDK libraries locked by default; Unlock/Lock on the PDK node
8. **[Import](setup/IMPORT.md)** - Convert GDS, Xschem, Qucs, OAS into ROOM views (`File → Import...`)
9. **[Xschem integration](setup/XSCHEM_INTEGRATION.md)** - Schematic/symbol on Windows via WSL launchers
10. **[Qucs-S integration](setup/QUCS_INTEGRATION.md)** - Schematic/symbol in Qucs-S + ngspice on Windows

### 📖 Reference & Advanced
Detailed reference and customization guides:

1. **[Quick Reference Card](reference/QUICK_REFERENCE.md)** - Keyboard shortcuts & common tasks
2. **[Advanced Customization](reference/VSCODE_ADVANCED.md)** - How to customize build tasks
3. **[Troubleshooting](reference/TROUBLESHOOTING.md)** - Common issues and solutions

---

## 🎯 Getting Started (Steps)

### For New Users:

1. **Read**: [Quick Start](getting-started/QUICK_START.md) (5 minutes)
2. **Action**: [Install Dependencies](getting-started/DEPENDENCIES.md) (5-20 minutes)
3. **Build**: Follow build instructions
4. **Success**: Run the application

### After Setup:

1. **Reference**: [Quick Reference](reference/QUICK_REFERENCE.md) for shortcuts
2. **Customize**: [Advanced Guide](reference/VSCODE_ADVANCED.md) to customize tasks
3. **Troubleshoot**: See [Troubleshooting](reference/TROUBLESHOOTING.md) if issues arise

---

## ⚡ Quick Commands

```bash
# Build and run
Ctrl+Shift+B → Build & Run Debug

# Debug the app
F5 → Debug DOOR (GDB)

# Run tests
Ctrl+Shift+B → Tests: Run All Tests

# Quick help
Ctrl+Shift+P → "Tasks: Run Task"
```

---

## 📊 Documentation Statistics

- **Total Pages**: 12
- **Getting Started**: 3 pages
- **Setup**: 6 pages
- **Reference**: 3 pages
- **Total Read Time**: ~50 minutes (if reading all)
- **Quick Start Time**: ~5 minutes

---

## 🔗 External Resources

- [CMake Documentation](https://cmake.org/documentation/)
- [Qt 5.15 Docs](https://doc.qt.io/qt-5/)
- [MinGW Tools](http://www.mingw.org/)
- [ZLIB Official](https://zlib.net/)

---

## 💡 Tips

- **Bookmark this page** for quick navigation
- **Start with Quick Start** if you're new
- **Use Quick Reference** for keyboard shortcuts
- **Check Troubleshooting** if something breaks

---

## 📞 Quick Help

**Not finding what you need?**
- Check the [Quick Reference](reference/QUICK_REFERENCE.md)
- Look in [Troubleshooting](reference/TROUBLESHOOTING.md)
- Review [VS Code Setup](setup/VSCODE_SETUP.md)

---

**Last Updated**: June 2026

*For the main project README, see [README.md](../README.md)*
