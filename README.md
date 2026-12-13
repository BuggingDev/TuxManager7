# TuxManager7

[![Türkçe](https://img.shields.io/badge/T%C3%BCrk%C3%A7e-c62828?style=for-the-badge)](README.tr.md)

The Windows 7 Task Manager for Linux. TuxManager7 is a fork of
[Tux Manager](https://github.com/benapetr/TuxManager) by Petr Bena that copies
the Windows 7 Task Manager: the same six tabs, menus, columns, buttons,
dialogs, green graphs and status bar, on real Linux data.

It was made for [Win7Nux](https://github.com/BuggingDev/Win7Nux), a Windows 7
desktop for KDE Plasma, and works on any Qt 6 desktop. On KDE Plasma it also
lists, switches, tiles and keeps windows on top through KWin.

It can also take the layout of the Windows 11 Task Manager in the same
Windows 7 look, and both layouts have a dark theme.

In the Windows 7 Processes tab, use **Ctrl+Shift+C** or **Copy process IDs**
to copy the selected process IDs as a space-separated list.

Every text, default and measurement it copies has a source:
[docs/windows7.md](docs/windows7.md).

## Screenshots

These are screenshots of TuxManager7 on Win7Nux.

| Applications | Processes | Services |
| --- | --- | --- |
| <img src="screenshots/win7/applications.png" alt="Applications tab" width="270"> | <img src="screenshots/win7/processes.png" alt="Processes tab" width="270"> | <img src="screenshots/win7/services.png" alt="Services tab" width="270"> |
| **Performance** | **Networking** | **Users** |
| <img src="screenshots/win7/performance.png" alt="Performance tab" width="270"> | <img src="screenshots/win7/networking.png" alt="Networking tab" width="270"> | <img src="screenshots/win7/users.png" alt="Users tab" width="270"> |

The Windows 11 layout, and the Windows 7 layout in the dark theme:

| Processes | Performance |
| --- | --- |
| <img src="screenshots/win11/processes-dark.png" alt="Processes page, Windows 11 layout, dark" width="410"> | <img src="screenshots/win11/performance-dark.png" alt="Performance page, Windows 11 layout, dark" width="410"> |
| **App history** | **Details** |
| <img src="screenshots/win11/app-history-dark.png" alt="App history page, Windows 11 layout, dark" width="410"> | <img src="screenshots/win11/details-light.png" alt="Details page, Windows 11 layout, light" width="410"> |

<img src="screenshots/win7/processes-dark.png" alt="Processes tab, Windows 7 layout, dark" width="270">

## What it does

- **Applications:** the open windows, with End Task, Switch To and New Task...
  and the Windows menu (tile, cascade, minimize, maximize, bring to front).
  Go To Process jumps to the window's process. Needs KWin (KDE Plasma 6).
- **Processes:** Image Name, User Name, CPU, Memory (Private Working Set) and
  Description, Select Columns..., End Process, End Process Tree, Set Priority,
  Set Affinity..., Open File Location, Properties and Go to Service(s).
- **Services:** the systemd services, with Go to Process; Services... opens
  the full service list.
- **Performance:** CPU and memory meters and history graphs, one graph per
  CPU, kernel times, and the Physical Memory, Kernel Memory and System
  figures. Resource Monitor... opens the full Tux Manager performance view
  (disks, network, GPU, swap).
- **Networking:** a graph and a row per network adapter.
- **Users:** the logged-in users and their sessions.
- **Options:** Always On Top, Minimize On Use, Hide When Minimized, and Update
  Speed High, Normal, Low or Paused. Ctrl+Shift+Esc opens it on Win7Nux.
- **Windows 11 layout** (View > Windows 11 Layout, or Ctrl+Shift+L): the pages
  of the Windows 11 Task Manager, placed as Windows 11 places them, with the
  search box, the navigation pane and the command bar. Processes groups apps
  and their processes with a heat map; Performance shows CPU, memory, every
  disk, adapter and GPU; Users lists the signed-in users with their
  processes; App history, Startup apps (the desktop's autostart entries),
  Details, Services and Settings follow.
- **Dark theme** (View > App Theme: Light, Dark or Use System Setting): for
  both layouts. Under Kvantum, the desktop's own Kvantum theme is turned dark
  on your machine the first time; nothing of it is shipped here.

## Installing

[Win7Nux](https://github.com/BuggingDev/Win7Nux) builds and installs it.

To build it yourself you need Qt 6 (base and tools) and a C++17 compiler:

```bash
# Arch Linux / CachyOS
sudo pacman -S --needed base-devel qt6-base qt6-tools
git clone https://github.com/BuggingDev/TuxManager7.git
cd TuxManager7
mkdir build && cd build
qmake6 ../src
make -j"$(nproc)"
./taskmgr
```

The program is called `taskmgr`. Its settings are kept in
`~/.config/TuxManager7`, apart from those of Tux Manager. The `packaging`,
`debian` and Nix files are Tux Manager's and have not been changed for
TuxManager7.

## Credits

TuxManager7 is based on [Tux Manager](https://github.com/benapetr/TuxManager)
by Petr Bena and its contributors, who wrote everything that reads the system:
processes, services, users, CPU, memory, disks, network and GPU. Please report
problems with the Windows 7 look here, and problems of Tux Manager itself
upstream.

## License

GPL-3.0-or-later, the same as Tux Manager. See [LICENSE](LICENSE).
