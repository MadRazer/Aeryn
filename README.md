<p align="center">
  <img src="banner.svg" width="100%" alt="Aeryn — A floating dock for Windows 11. Illustration of the mint theme." />
</p>

<p align="center">
  <a href="https://github.com/MadRazer/Aeryn/raw/refs/heads/main/downloads/Aeryn-1.1.2.zip"><strong>↓ Download Aeryn 1.1.2 for Windows x64</strong></a>
  &nbsp; · &nbsp; <a href="#quick-start">Quick start</a>
  &nbsp; · &nbsp; <a href="RELEASE.md">Release notes &amp; SHA-256</a>
</p>

<p align="center"><code>Preview</code> &nbsp; <code>Portable</code> &nbsp; <code>Native C</code> &nbsp; <code>English / German</code></p>

Aeryn groups open windows by app and brings the dock to whichever monitor you’re using. Move the pointer to the screen edge, hover over an app, then pick the window you want.

<table>
<tr>
<td width="33%" valign="top"><strong>Window previews</strong><br><br>Switch to a window or close it right from its thumbnail.</td>
<td width="33%" valign="top"><strong>Single-icon zoom</strong><br><br>Only the icon under your pointer grows. A longer bar marks the active app.</td>
<td width="33%" valign="top"><strong>Mint or violet</strong><br><br>Choose an accent, adjust the dock width and place it at the top or bottom.</td>
</tr>
</table>

## Quick start

1. **Extract the ZIP** to a folder you plan to keep. Quit any older version first.
2. **Run `Preview.cmd`** to try Aeryn alongside the Windows taskbar. Right-click the dock to change the language or appearance.
3. **Switch when ready.** Quit Aeryn from its menu, then run `Aeryn.exe` to hide the Windows taskbar for the session. Starting at sign-in is optional.

> [!TIP]
> Press <kbd>Ctrl</kbd> + <kbd>Alt</kbd> + <kbd>F10</kbd> to bring the taskbar back. If Aeryn stops responding, end it in Task Manager and run `restore.cmd` if needed.

This preview is unsigned. Keep Windows security protections enabled. The Windows build and simulated tests ran on Linux. Testing on Windows hardware is still pending.

## Everyday controls

| To do this | Use this gesture |
| --- | --- |
| Browse more apps | Scroll over the icons with two fingers or the mouse wheel |
| Pin an app | Drag a local EXE or a shortcut without arguments onto the dock |
| Rearrange pins | Drag a pinned icon to its new position |
| Adjust volume or toggle mute | Scroll over the speaker or middle-click it |
| Show or hide the Windows taskbar in replacement mode | Click the up arrow in the dock |
| Open Quick Settings | Click the network icon |
| Check battery life | Click the battery for an estimate when available |

<details>
<summary><strong>Preferences, updates and limits</strong></summary>

Aeryn uses German on German Windows installations and English elsewhere until you choose a language. Windows dialogs follow the system language. Right-click **Windows settings** for system shortcuts.

File Explorer stays pinned. You can add 24 other apps. Previews show windows, not individual tabs. The network icon reports adapter status. Internet access may still be unavailable.

Quit MintDock or an older Aeryn build before updating. Keep Aeryn in a permanent folder. Aeryn uses `%LOCALAPPDATA%\Aeryn.ini` and imports MintDock08.ini if its own file is missing. Check the startup entry after moving the folder. Updates are manual.

</details>

<details>
<summary><strong>Build from source with Zig 0.13.0</strong></summary>

```sh
zig cc -target x86_64-windows-gnu -Os -s -Wl,--subsystem,windows -Wall -o Aeryn.exe Aeryn.c -luser32 -lgdi32 -lshell32 -lcomdlg32 -ldwmapi -lmsimg32 -lcomctl32 -lole32 -luuid -lshlwapi -ladvapi32 -lpowrprof -liphlpapi -lwlanapi -Werror
```

</details>
