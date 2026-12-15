# Testing Build 29 / Revision 88

Use [BUILD.txt](../BUILD.txt) to build the x64 Release targets from a short path. Run these checks from the repository root in PowerShell.

```powershell
.\build\core\coop_tests.exe
python -X utf8 -B -m unittest discover -s tools -p "Test*.py"
python -X utf8 -B -m unittest discover -s server -p "test*.py"
python -B tools/NativeMenu.py
git diff --exit-code -- NativeMenu
python -B tools/PackageNexus.py build dist
python -B tools/CheckPlayerPackage.py dist build
```

The local pre-release checks covered 534 core tests, 89 tool tests and 14 relay tests. Additional checks used local direct and relay connections, SDK compatibility, the main and pause menus, 120 HUD layouts and 108 Team Link placements. These are local results. Two-PC gameplay acceptance remains open.

To reproduce the tablet preview on Windows, build tools/CheckFieldHud.cpp with C++23, /utf-8, /MT, core/include, SDK ImGui headers, imgui.lib, user32, imm32, gdi32, dwmapi and ws2_32. Supply eight BMP destinations for HUD, results, session, hold, danger, help, ready and selection, then append en for English signals. The fixture uses sample data.

## Live checks

- **Failed in play — Push near ledges.** A partner can still be pushed. Retest both roles near railings and windows. Check an NPC separately and with a partner nearby. Verify the actual action as well as the prompt.
- **Pending — Rescue.** Start another rescue after a successful revive. Check that the full 120 seconds return. Test timeout, colour, pointer visibility, F8, chat and exit.
- **Pending — Shared mission.** Start from the host menu, split up, complete a supported story step, then compare route, dialogue, access and inventory on both PCs. Repeat on another map.
- **Pending — Transitions.** Back up both players’ saves. Check restart, disconnect, return to menu and a compatible checkpoint. Confirm both players regain control.
- **Pending — Team Link.** Verify every direction, cancel, rebinding and HUD position in a two-PC run.

Do not upload local game files, raw logs, save data or crash dumps to a public issue.
