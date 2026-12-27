<p align="center">
  <img src="docs/release-0.8.2.png" alt="Star Term 0.8.2" width="100%">
</p>

# Star Term

A native C++/Qt6 SSH, RDP and WSL terminal for Windows, also packaged for Linux (RHEL, Rocky and AlmaLinux 9 and 10).

**[Download the latest release](https://github.com/uhlix-net/star-term/releases/latest)**

## Features

**Sessions**
- **SSH, RDP and WSL** in one tabbed window. RDP is embedded in the app and resizes with it; WSL distributions are detected automatically.
- **Multi-Exec grid** to run commands on several hosts at once. Tabs can be dragged into any order, and the grid follows it.
- **Saved sessions** in folders, with JSON export and import. SSH key passphrases are stored encrypted for your Windows account.

**Working in a session**
- **Remote Files** browser with drag-and-drop upload and download, for SSH and WSL.
- **Macros** for replaying frequent commands, and optional plain-text **session logging**.
- **Copy and paste your way:** select then Ctrl+C / Ctrl+V, or copy on selection and right-click to paste.
- 2,000-line scrollback.

**Appearance**
- **12 themes** that color both the window and the terminal: Uhlix, Dark, Light, Solarized Dark and Light, Dracula, Monokai, Nord, One Dark, Gruvbox Dark, Campbell and PowerShell.
- **Uhlix theme** with a rotating Star Term ship behind the text. Set its brightness, pause it or hide it on the Ship tab.

**Trust**
- The application, installer and uninstaller are **digitally signed**.
- Open source under **Apache 2.0**. No activation and no trial.

## Linux

See [linux/README.md](linux/README.md) for installing the RPMs and how the Linux version differs. The RPMs are not signed.

## Building

See [windows-cpp/README.md](windows-cpp/README.md) and [linux/README.md](linux/README.md).

## License

[Apache License, Version 2.0](LICENSE).
