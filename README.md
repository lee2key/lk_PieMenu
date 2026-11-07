# PieMenu for Windows 11

A lightweight native C++ / Win32 radial menu with eight rounded text cards, a transparent background and a central cancel ring. Application and installer text is in English.

## Using the menu

- Run `PieMenu.exe`. The default trigger is Mouse 4 (Back). Keyboard keys, including the physical key below Esc, can be assigned in Settings.
- Hold the trigger for **100 ms**, move the mouse toward a card and release. Direction selects an item at any distance; you do not need to touch the card.
- Move back into the center to cancel. Esc, another key or switching windows also cancels the menu.
- A quick tap preserves the trigger's normal function. Ctrl/Alt/Win combinations pass through to the application.
- Near screen edges, the entire menu moves inside the monitor work area and the cursor moves to its center.

## Keyboard and mouse triggers

Click **PieMenu Button** in its own settings group, then press a keyboard key or a mouse side button. Supported side buttons are **Mouse 4 (Back / XBUTTON1)** and **Mouse 5 (Forward / XBUTTON2)**. Esc cancels recording; modifier keys cannot be assigned on their own.

Click **Save and close**, then test in another application. Holding the chosen side button opens the menu; a quick click retains its normal Back or Forward action. Recording consumes the click so it does not navigate away.

If your mouse software remaps a side button to a macro or another function, configure it as standard Back / Forward so Windows exposes it as a side button.

## Settings

Double-click the tray icon for the editor. Right-click for Settings, Pause and Exit. The menu is disabled while the editor is visible. **Save and close**, the window close button and Exit save settings without asking. Invalid settings or a write failure keep the editor open with an error.

Select an application from the dropdown in the Application group. Use Add and Delete at the bottom of the group to manage application rules. Click a card in the upper-right preview to edit its action in the Item group. Double-click a card to rename it directly in the preview; Enter or clicking elsewhere keeps the name, and Escape cancels the rename. Actions: Empty, Keyboard shortcut, Type text, Open File, Run App, Open URL. Text entry supports one line; launching accepts a path or URL without command-line arguments. Empty cards perform no action.

The editor uses a Blender-style gray theme with rounded panels, gray value fields, dark dropdowns and blue selection highlights. Parameter labels sit to the left of their fields and align to the right. **Application** contains the selector, matching rules and hint; **Item** contains the selected card's action, value and usage hints; **PieMenu Button** contains the trigger assignment; **General** contains appearance and startup settings. The three color swatches are background, text and accent, from left to right.

Rules match an executable name and/or a window title substring, without case sensitivity. When both fields are set, both must match. Title rules precede executable-only rules; equal-priority rules use list order. Disabled rules have highest priority. Add games as disabled rules manually. The **Global** profile supplies the menu whenever no application rule matches. Its eight items are configurable, and disabled application rules still suppress the menu. Existing settings and imports gain this profile automatically.

Adjust delay, radius (60-400 px), cancel radius, text size and colors. Radius sets the distance from the center to each card without changing card or text size. Text size changes the card dimensions. Cards may overlap at small radii or large text sizes; increase the radius if needed. The cancel radius is limited to stay inside the card centers. Item cards show full labels without an ellipsis; long cards may overlap. The entire menu scales down if necessary to fit a monitor.

Shortcut examples: `Ctrl+Shift+N`, `Alt+Up`, `Delete`, `F2`, `Win+E`. Supported: Ctrl, Shift, Alt, Win, A-Z, 0-9, F1-F24, arrows, Enter, Esc, Tab, Space, Backspace, Delete, Insert, Home, End, PageUp, PageDown. Action shortcut recording is not implemented.

New installations include Blender and Global profiles based on the supplied settings. Global launch paths are specific to the configured Windows user and installed application versions; edit them for another computer. Blender presets use standard shortcuts and depend on mode and the editor under the cursor. **Search / import** opens F3; choose an import operator there. Direct import of a particular file format is not configured.

Settings are stored in `%APPDATA%\PieMenu\settings.ini` as Unicode. Export and import to transfer settings, then click **Save and close**. Startup is enabled separately on each computer. Existing Russian preset names are translated automatically; custom labels, title rules, paths and action values are preserved. Uninstalling retains settings.

Windows restricts input sent to applications with higher privileges. To control an elevated application, start PieMenu as administrator using Windows Explorer. Windows displays UAC. Elevated startup, the UAC secure desktop and the sign-in screen are not supported.

## Building

Windows x64 is required. The compiler is a development dependency and is not distributed with PieMenu.

```powershell
.\bootstrap.ps1 -Installer
.\build.ps1 -Installer
```

The bootstrap downloads Zig 0.15.2 from the official site, verifies SHA-256, and optionally installs the signed Inno Setup compiler into `tools\inno`. The build checks geometry, shortcuts, application rules, Unicode persistence, mouse side-button recording, release suppression and trigger persistence, then creates `build\PieMenu-Setup.exe`.

Use `build.ps1 -Installer -Restart` to rebuild and restart the development executable. This stops the running build; close the editor first to save changes.

MSVC / CMake: `cmake -S . -B build`, then `cmake --build build --config Release`.

PieMenu does not use the network. Test physical hold / release with your mouse and applications, especially Blender and elevated windows.

References: [Windows shortcuts](https://support.microsoft.com/en-us/accessibility/windows/keyboard-shortcuts-in-windows), [Blender keymap](https://github.com/blender/blender/blob/main/scripts/presets/keyconfig/keymap_data/blender_default.py), [Windows side-button messages](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-msllhookstruct), [Inno Setup signatures](https://jrsoftware.org/isdl-verify.php).
