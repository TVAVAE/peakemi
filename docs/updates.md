# Installing and updating

## Installing on Windows

Take `PeakEmi-<version>-windows-x64-setup.exe` from the
[releases page](https://github.com/TVAVAE/peakemi/releases). It installs for your own user, in
`%LOCALAPPDATA%\Programs\PeakEmi`, without administrator rights; the first page offers an
install for all users instead. There is a Start-menu entry, an optional desktop icon, and an
uninstaller under *Settings ▸ Apps*. Your sessions, set-ups and settings are not in the
program folder, so they stay when PeakEmi is updated or removed.

The zip is still there for a copy without installing, on a USB stick for instance. It is not
updated from PeakEmi.

The downloads are not code-signed yet, so Windows SmartScreen warns the first time: *More info
▸ Run anyway*.

## Updating

*Help ▸ Check for updates* asks GitHub for the latest release. If it is newer than the one
running, its release notes are shown, with:

- **Download and install** (on Windows, in a copy put there by the installer): the installer
  is downloaded and checked against the SHA-256 the release lists in `SHA256SUMS`. One that
  does not match is deleted and not run. PeakEmi then offers to save the session, closes, and
  the installer puts the new version over the old one and starts it again. A run in progress
  has to be stopped first.
- **Open the release page**, on Linux and macOS, where the new AppImage or disk image is
  downloaded by hand.

At every start PeakEmi looks for a newer release by itself, a few seconds after the window
opens, without asking anything; when there is one, a *PeakEmi x.y is available* button appears
in the status bar. *Help ▸ Check for updates at start-up* switches that off.

Only GitHub's public list of releases is read. The request says it is PeakEmi and which
version; nothing about you, the bench or the measurements is sent.

## Trying the updater

`PEAKEMI_UPDATE_URL` points the check at a release list of one's own instead of GitHub's: a
JSON file in the shape of GitHub's
[latest release](https://docs.github.com/en/rest/releases/releases#get-the-latest-release)
answer, whose assets name an installer (`…-windows-x64-setup.exe`) and a `SHA256SUMS` beside
it. With the variable set, the log says where updates are looked for. The checksum is checked
as always.

```powershell
$env:PEAKEMI_UPDATE_URL = "http://127.0.0.1:18765/latest.json"
& "$env:LOCALAPPDATA\Programs\PeakEmi\peakemi.exe"
```
