# PeakEmi

[![CI](https://github.com/TVAVAE/peakemi/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/TVAVAE/peakemi/actions/workflows/ci.yml)
[![Release](https://github.com/TVAVAE/peakemi/actions/workflows/release.yml/badge.svg)](https://github.com/TVAVAE/peakemi/actions/workflows/release.yml)
[![Latest release](https://img.shields.io/github/v/release/TVAVAE/peakemi?include_prereleases&sort=semver)](https://github.com/TVAVAE/peakemi/releases)
[![Licence](https://img.shields.io/badge/licence-GPL--3.0--or--later-blue)](LICENSE)
[![C++23](https://img.shields.io/badge/C%2B%2B-23-00599C)](docs/architecture.md#23-permitted-c23-subset)
[![Qt 6.8+](https://img.shields.io/badge/Qt-6.8%2B-41CD52)](https://www.qt.io/)
[![Platforms](https://img.shields.io/badge/platforms-Windows%20%7C%20Linux%20%7C%20macOS-lightgrey)](#building)

Cross-platform, open-source **EMI pre-compliance measurement suite**. PeakEmi drives spectrum
analyzers over TCP/VXI-11, USBTMC or serial, automates the two-phase scan → detect → verify loop,
evaluates traces against CISPR/FCC limit lines and produces reproducible reports.

> **Pre-compliance only.** Results are indicative engineering data, not an accredited compliance
> measurement.

This PeakEmi is developed on its own from version 0.4.0. It started as a fork of
[PeakEmi by Bitcrush Testing](https://github.com/bitcrushtesting/peakemi) and adds the
Rohde & Schwarz FSL driver, a workspace built around the test set-up, set-ups drawn as block
diagrams, lab-style test campaigns, and analysis tools; see the [changelog](CHANGELOG.md).

| | |
|---|---|
| Status | In use for pre-compliance measurements; R&S FSL support in use on an FSL3, its verification checklist not yet complete |
| Language | C++23, Qt 6.8+ |
| Platforms | Windows 10/11, Linux (Ubuntu 22.04+), macOS 13+ |
| Guides | [Getting started](docs/getting-started.md) · [Test set-ups](docs/test-setups.md) · [Analysis tools](docs/analysis-tools.md) · [Test campaigns](docs/campaigns-design.md) · [R&S FSL](docs/instruments/rs-fsl.md) |
| Reference | [Changelog](CHANGELOG.md) · [Requirements](docs/requirements.md) · [Architecture](docs/architecture.md) · [Plugin API](docs/plugin-api.md) · [Contributing](CONTRIBUTING.md) |

## Why PeakEmi

* **Runs where you work.** One source tree, one feature set, on Windows, Linux and macOS.
* **Not tied to one instrument vendor.** The buses are the standard ones and the driver is
  chosen by scoring the instrument's `*IDN?` reply. A model nobody has written a driver for
  can be added as a single Python file rather than as a patch to the application. Supported
  models declare their own frequency range, point count and command dialect, so a sweep the
  instrument cannot make is refused with a reason rather than sent and rejected.
* **Nothing is hidden.** Every SCPI exchange is visible in the console and in the
  `--verbose` transcript. Limit lines and correction tables are documented CSV/JSON you can
  write by hand, and sessions are versioned JSON, so your measurements stay diffable,
  scriptable and readable without PeakEmi.
* **Nothing to plug in to start.** The simulated analyzer ships with the application, so the
  full loop, including the report, can be tried before any hardware is on the bench.
* **Results keep their provenance.** Every verified point carries the settings that produced
  it, and the session file is the record of the run rather than a screenshot of it.
* **No licence server, no dongle, no seat count.** GPL-3.0-or-later; build it yourself and
  run it offline.

The instrument list is short and the scope is deliberately narrow: pre-compliance
measurement, not lab automation. Turntables, masts and LISNs are switched through the
[commands sent around a run](#what-works-today), not driven by PeakEmi.

## A tour

Every image below is made by driving the real application against its simulated analyzer, so
none of them can drift from what PeakEmi looks like. [Getting started](docs/getting-started.md)
walks through the same steps on your own bench.

### One window, built around the bench

The bar at the top holds what a measurement is about: the test set-up, the analyzer, the limit
line, and the run controls. Choosing a set-up loads its corrections and run settings and
connects its analyzer. Below it the spectrum, and one strip for the results, reference traces
and the log that folds away with Ctrl+J.

![PeakEmi after a simulated CISPR 32 class B radiated run](docs/images/main-window.png)

The full run settings and the instrument list open from the bar when needed. Both have
**Save to set-up**, which is how a set-up learns its analyzer and its settings.

<table><tr>
<td width="50%"><img src="docs/images/run-settings.png" alt="Run settings"></td>
<td width="50%"><img src="docs/images/instruments.png" alt="Instruments"></td>
</tr></table>

### Test set-ups, drawn as the bench is built

A set-up is drawn as the block diagram of its measurement method: the equipment under test,
what couples it to the measurement chain, the supply side, and the chain to the analyzer.
Blocks are switched on or off; a click on one picks its device for its model, serial number,
calibration date and correction. The library can live on a shared drive.

![The set-up library: a conducted bench as its diagram and its devices](docs/images/test-setups.png)

Seven methods: AC mains LISN, DC LISNs, RF current probe, antenna, TEM cell, near-field probe
and a custom chain ([all of them](docs/images/setup-methods.png)). A new session asks which
bench it is measured on, and **Print sheet…** gives a one-page record to keep with the bench.

<table><tr>
<td width="50%"><img src="docs/images/new-session.png" alt="Choosing the bench for a new session"></td>
<td width="50%"><img src="docs/images/report-setup-sheet.png" alt="The set-up sheet"></td>
</tr></table>

See [Test set-ups](docs/test-setups.md).

### Measuring

The spectrum is drawn as an EMI receiver shows it: logarithmic frequency, the limit with its
margin band, the flagged peaks and the verified points, and the verdict on the plot. Drag a box
to zoom into a region, double-click to see all of it again.

![Spectrum plot with limit overlay and flagged peaks](docs/images/spectrum-plot.png)

Every verified point keeps its provenance (detector, bandwidth, dwell, limit, margin, time),
and the log keeps the run narrative beside the raw SCPI transcript.

![Phase 2 result table](docs/images/results-table.png)

![Application log and SCPI console](docs/images/log-console.png)

### Analysis on the bench

A reference kept before a fix drawn under the new measurement, up to six markers in a table
with their level, margin and a note -- on the measurement or on a trace measured before --
analyzer-style peak keys, the harmonics of a peak, and single peaks measured again without a new scan. *Tools ▸ EMC
calculator* does the sums of the bench: units, distance, antenna factor, probe. Limit lines and correction tables are
written in an editor with a live preview.

![Measurement against a reference trace, with markers and their notes in the Markers tab](docs/images/analysis.png)

![The limit line editor](docs/images/limit-editor.png)

See [Analysis tools](docs/analysis-tools.md).

### Test campaigns

A test plan for one equipment under test, started from a standard: each test with its
measurement, an ambient scan, a verdict overridden only with a reason, comments, equipment,
photos and signatures. It sits beside the spectrum while it is worked through, and gives one
report.

![The test plan beside the spectrum](docs/images/test-plan-window.png)

### Reports

The session report and the campaign report: the set-up's diagram and devices with their
calibration on the day of the measurement, the spectrum with its markers, and every verified
point with its verdict. Moments kept in Live with F9 and a comment -- *cable moved*, *ferrite on*
-- are shown with their graph under Live observations, with a timeline of what was done when.

<table><tr>
<td width="50%"><img src="docs/images/report-session.png" alt="A page of the session report"></td>
<td width="50%"><img src="docs/images/report-campaign.png" alt="A page of the campaign report"></td>
</tr></table>

### Light and dark

PeakEmi follows the Windows colour scheme, with colours chosen for each, or is set to light or
dark in *View ▸ Appearance*.

![The main window in dark mode](docs/images/main-window-dark.png)

### Making the images

```bash
cmake --preset relwithdebinfo -DPEAKEMI_BUILD_TOOLS=ON
cmake --build --preset relwithdebinfo --target peakemi_screenshots
QT_QPA_PLATFORM=offscreen ./build/relwithdebinfo/bin/peakemi_screenshots docs/images --report /tmp/peakemi/campaign-report.pdf
QT_QPA_PLATFORM=offscreen ./build/relwithdebinfo/bin/peakemi_screenshots docs/images --dark
python tools/screenshots/report_pages.py /tmp/peakemi docs/images
```

On Windows, also set `QT_QPA_FONTDIR=C:\Windows\Fonts`: the offscreen platform finds no fonts
there on its own. The last step renders pages of the sample reports and needs PyMuPDF.

## What works today

* **Bench workspace**: one window with the set-up, the analyzer, the limit line and the run
  controls in a bar at the top, the spectrum, and one folding strip for results, reference
  traces and the log. A set-up keeps its analyzer's connection and its run settings, so
  choosing it prepares the whole measurement; PeakEmi starts on the set-up used last. The
  test plan of a campaign is a column beside the spectrum, shown when switched on.
  Every command is found by typing a few letters (Ctrl+K); a command that cannot run says
  why and offers the way out.
* **Picking up where you left off**: the last analyzer connects at start-up, unsaved work
  survives a crash, *File ▸ Open recent*, Ctrl+Z for settings changes, Save naming a new
  session itself, and sessions (opened, or added to the view to compare), traces, limit lines
  and set-ups dropped on the window. A
  stuck analyzer is cleared on connect and found by the LAN scan, and can be reset to its
  defaults from PeakEmi.
* **Two-phase automated run**: fast peak scan, peak flagging against the active limit
  lines, then a dwell on every flagged peak with the CISPR-mandated RBW and every detector
  the limits ask for -- quasi-peak and average in the same run, each reading judged against
  its own limit. Pausable, resumable, abortable, with autosave after every verified point.
* **Sweep segments**: bands of the scan with their own bandwidth, sweep time, attenuation,
  preamplifier and detector, edited in Run settings or filled with the CISPR 16 bands.
* **Simulated analyzer**: ships with the app, needs no hardware, and produces a
  deterministic spectrum that fails CISPR 32 class B in a few places, so a new user can
  go from launch to a finished run and a PDF report in a minute.
* **Instruments**: raw SCPI over TCP, VXI-11, USBTMC and serial, `*IDN?`-scored driver
  selection, bounded and opt-in LAN sweep, live USB hotplug detection, serial port
  enumeration, an optional VISA path, and a raw SCPI console.
* **Supported analyzers**: Siglent SSA3021X/3032X/3075X and SVA1015X/1032X/1075X, Rigol
  DSA705/710 and DSA815/832/875, and the UNI-T UTS3032T+, each with its own frequency
  range, point count and command dialect. The UTS3032T+ is driven in its spectrum-analyzer
  mode, which has no quasi-peak detector and none of the CISPR 16-1-1 bandwidths, and the
  driver declares that: a run asking for either is refused with a reason rather than
  measured at whatever the instrument would have substituted. The instrument also has a
  separate EMI mode, driven by a second driver (`unitrend.uts3000t.emi`), which is the
  one chosen automatically: there the four CISPR 16-1-1 bandwidths (200 Hz, 9 kHz,
  120 kHz, 1 MHz) and the quasi-peak and CISPR-average detectors are available, and a
  Phase 2 dwell is measured by the instrument's fixed-tuned receiver. Ask for
  `--driver unitrend.uts3000t` to use the plain spectrum-analyzer mode instead, which
  scans faster but cannot make a CISPR measurement.

  A CISPR-conformant dwell needs the verification span set to 0 (`--verification-span 0`,
  or the Verification span field in the run configuration), which is what routes Phase 2
  to the receiver. Over a swept verification span the dwell is divided across its points
  instead of being spent at the frequency, which matters for impulsive emissions.

  The Rohde & Schwarz FSL3, FSL6 and FSL18 (`rohdeschwarz.fsl`) are driven in their
  spectrum-analyzer mode over VXI-11. The driver reads `*OPT?` to decide what to offer: the
  9 kHz, 120 kHz and 1 MHz EMI filters and the quasi-peak detector always, the 200 Hz EMI
  filter of CISPR band A only with the R&S FSL-B7 narrow filters, and the preamplifier
  only with R&S FSL-B22. It is written from the operating manual and in use on an FSL3,
  which showed what PeakEmi now sets on connect; its verification checklist is not complete
  yet. See [docs/instruments/rs-fsl.md](docs/instruments/rs-fsl.md).
* **Python driver plugins**: in a build configured with `PEAKEMI_WITH_PYTHON=ON`, a
  driver can be a single Python file loaded into the embedded interpreter, and the
  measurement engine cannot tell it from one written in C++. A plugin is
  imported only after you approve it, and the approval is recorded as a hash of the file's
  contents, so an edited plugin is untrusted again until you say otherwise. See the
  [plugin API](docs/plugin-api.md) and the worked
  [example driver](plugins/drivers/example_sweeper.py).
* **Commands around a run and each band**: a run can send operator-supplied commands when it
  starts and when it ends, and before and after each sweep segment, which is how a LISN, a
  relay box or a mast is switched. They go over the instrument's connection or to a serial
  port or TCP socket of their own. The closing commands are sent whether the run finished,
  was aborted or failed.
* **Limits and corrections**: a built-in catalogue of CISPR 32 / EN 55032, CISPR 11, CISPR 14-1,
  CISPR 15, EN 61000-6-3 and -6-4, FCC Part 15 B and MIL-STD-461G CE102 limits,
  CSV/JSON import of custom limits and of antenna/cable/gain correction tables
  (see [`resources/`](resources) for the documented file formats), and an editor with a
  live preview to write or adjust either and save it in the same formats. Choosing a limit in
  the top bar sets its band and its detector, and a measurement on screen is judged again
  against it: the verdict, the margins and the flagged peaks always belong to the limit shown.
* **Test campaigns**: a lab-style test plan for one equipment under test, started from a
  standard (CISPR 32 / EN 55032 or FCC Part 15 B, class A or B) with conducted tests on L1
  and N and radiated tests horizontal and vertical. Each test keeps its measurement, an
  ambient scan drawn under it, a verdict the operator can override only with a reason,
  comments, equipment with calibration due dates, setup photos and a signature; the
  campaign is signed off by tester and reviewer, can be locked, and produces one PDF
  report. The whole plan can be run in one go, test by test, with a prompt to prepare each. See [docs/campaigns-design.md](docs/campaigns-design.md).
* **Test set-ups**: a bench documented as a block diagram of its measurement method (AC or DC
  LISN, current probe, antenna, TEM cell, near-field probe) with each block switched on or
  off, and as its signal chain: every device's model, serial number, calibration due date,
  notes and correction (a fixed value or an imported table). Set-ups are saved in a library
  folder that can be shared, printed as a one-page sheet with the diagram, chosen when a new
  session starts, and applied to a campaign test or to the run configuration, which fills in
  the equipment and the corrections together. A set-up can also keep its analyzer's address
  and its run settings: choosing it in the main window's top bar connects the analyzer and
  loads the limit, span and detectors with the corrections. See [docs/test-setups.md](docs/test-setups.md).
* **Analysis on the bench**: reference traces from earlier sessions or exported CSV,
  overlaid in their own colours; trace math (worst case, minimum, average, difference);
  up to six markers in a Markers tab with their level, margin to the limit, a note and a colour, moved
  with analyzer-style peak keys; harmonic markers at 2f, 3f, ... of a peak; labels on the
  graph; radio bands shaded on the plot; live sweeping with max-hold, min-hold, average and a
  waterfall for debugging, a fast preview, and snapshots with a comment (F9) that the report
  shows as Live observations with a timeline; the analyzer's own screen in the report; a
  noise-floor check; an overload warning; a daily bench check against a reference source; a run
  history with each equipment's worst margin over time; an Excel export; cable and attenuator
  loss measured with the tracking generator; a near-field map over a photo of the board; a
  scripting interface for test sequencers; an
  ambient scan that marks the points it may explain; before/after and worst-case-of-positions
  comparisons; measurement uncertainty in the verdict as CISPR 16-4-2 brings it in; an EMC
  calculator
  for units, measurement distance, antenna factors and current probes; and re-measuring
  selected peaks with the verification detector, without a new scan. See
  [analysis tools](docs/analysis-tools.md).
* **Headless runs for CI**: `peakemi-cli` performs the same measurement from a build
  script, with no display and no window system, and reports the verdict as its exit code —
  0 within the limits, 1 outside them. It writes the session, the CSV and JSON result
  tables and the PDF report, and a `--summary json` block for whatever reads the job's
  output. A run can be configured entirely on the command line or taken from a session
  saved in the application.
* **Sessions and exports**: versioned JSON session container written atomically, CSV and
  JSON export of traces and results, and a PDF report carrying the mandatory
  pre-compliance disclaimer. Company, address, logo and the free-text sections come from
  a report template that can be edited in the app, shared as a file and kept as the
  default.

* **Packages**: tagged versions are built for Windows, Linux and macOS on the
  [releases page](https://github.com/TVAVAE/peakemi/releases), and
  `scripts\windows\build.ps1 -Package` makes the Windows zip locally. On Windows, take the
  installer (`PeakEmi-<version>-windows-x64-setup.exe`): it installs for your own user,
  without administrator rights, with a Start-menu entry and an uninstaller.
* **Updates**: *Help ▸ Check for updates* looks for a newer release on GitHub and shows what
  is new. On an installed Windows copy it downloads the installer, checks it against the
  release's published SHA-256, saves or discards the session as you choose, installs and
  starts PeakEmi again; elsewhere it opens the release page. At every start it looks
  quietly and shows a button in the status bar if there is one -- *Check for updates at
  start-up* switches that off. Only GitHub's public release list is read; nothing about you
  or your measurements is sent. See [docs/updates.md](docs/updates.md).

Not done yet: a notarised macOS disk image and signed Windows downloads, see
[tasklist.md](tasklist.md).

### Instrument buses

| Bus | Build option | Notes |
|---|---|---|
| Raw SCPI over TCP | always | Ports 5025/5555, the default for LAN instruments |
| VXI-11 | always | Finds its own port through the portmapper; use for instruments with no raw socket |
| Serial | always | Configurable baud rate, framing and terminator |
| USBTMC | `PEAKEMI_WITH_USBTMC=ON` | Needs libusb 1.0; instruments appear and disappear live |
| VISA | `PEAKEMI_WITH_VISA=ON` | Resolved at run time; absent runtime simply removes the option |

## Building

Requirements: CMake ≥ 3.24, Ninja, a C++23 compiler (MSVC 2022 / GCC 13+ / Clang 17+) and Qt 6.8+
with the `Widgets`, `Network`, `SerialPort`, `PrintSupport`, `Svg` and `Test` modules.

```bash
# Point CMake at your Qt installation if it is not in the default search path
export CMAKE_PREFIX_PATH="$HOME/Qt/6.10.2/macos"     # or C:/Qt/6.10.2/msvc2022_64, /usr/lib/qt6, ...

cmake --preset debug          # configure
cmake --build --preset debug  # build
ctest --preset debug          # run the tests
```

Available configure presets: `debug`, `release`, `relwithdebinfo`, `dev` (sanitizers + clang-tidy
+ warnings-as-errors) and `ci`. The whole CI flow is `cmake --workflow --preset ci`.

Both binaries land in `build/<preset>/bin/`: `peakemi`, the application, and `peakemi-cli`,
the headless runner.

### On Windows, in one command

From PowerShell in the source folder:

```powershell
scripts\windows\build.ps1
```

It finds Visual Studio's C++ compiler (2022 or its Build Tools), Qt (the newest
`C:\Qt\6.x.y\msvc2022_64`, or `-QtDir` / `CMAKE_PREFIX_PATH`), and CMake and Ninja (on
`PATH`, or installed with `py -m pip install --user cmake ninja`); configures the `release`
preset the first time; builds; copies the Qt libraries next to `peakemi.exe`; and starts it.
`-NoRun` only builds, `-Test` also runs the tests, `-Preset debug` picks another preset,
`-Restart` closes a PeakEmi running from that build first, and `-Package` also makes
`build\release\PeakEmi-<version>-windows-x64.zip` to hand out: unzipped anywhere, it runs
without a build. `Get-Help scripts\windows\build.ps1`
lists it all.

### Build options

| Option | Default | Effect |
|---|---|---|
| `PEAKEMI_BUILD_TESTS` | `ON` | Build the Qt Test suite |
| `PEAKEMI_BUILD_TOOLS` | `OFF` | Build the developer tools (README screenshot generator) |
| `PEAKEMI_WITH_PYTHON` | `OFF` | Embed CPython for Python driver plugins (pulls pybind11) |
| `PEAKEMI_WITH_USBTMC` | `OFF` | Build the USBTMC transport and USB hotplug discovery (needs libusb-1.0) |
| `PEAKEMI_WITH_VISA` | `OFF` | Enable the optional VISA transport |
| `PEAKEMI_WARNINGS_AS_ERRORS` | `OFF` | Promote compiler warnings to errors (CI turns this on) |
| `PEAKEMI_ENABLE_CLANG_TIDY` | `OFF` | Run clang-tidy during the build |
| `PEAKEMI_ENABLE_SANITIZERS` | `OFF` | ASan + UBSan |
| `PEAKEMI_ENABLE_COVERAGE` | `OFF` | Coverage instrumentation (GCC/Clang) |

## Running

```bash
./build/debug/bin/peakemi              # or open build/debug/bin/peakemi.app on macOS
./build/debug/bin/peakemi session.json # open a saved session
./build/debug/bin/peakemi --verbose    # log the full SCPI transcript
```

Connect **Simulated → Simulated Analyzer** in the instrument dock, tick a limit line in
the run configuration dock and press **Start run** (F5) to see the complete loop without
any hardware attached. Logs are written to the platform application data directory.

## Headless runs and CI

`peakemi-cli` is the same measurement suite without the window. It needs no display — it
asks Qt for the offscreen platform plugin unless you have chosen one — so it runs on a
build agent, in a container or over SSH.

```bash
peakemi-cli \
  --limit "CISPR 32 Class B radiated 10 m (QP)" \
  --correction resources/corrections/example-antenna-factor.csv \
  --start 30M --stop 1G --points 4001 --dwell 1s \
  --eut "Widget rev C" --operator "$USER" \
  --output-dir artefacts
```

That run uses the simulated analyzer, so it works on a machine with nothing attached. Point
it at real hardware with `--instrument`:

| Endpoint | Meaning |
|---|---|
| `sim` | The built-in simulated analyzer (the default) |
| `tcp:192.168.1.20` · `tcp:192.168.1.20:5555` | Raw SCPI over TCP, port 5025 unless given |
| `vxi11:10.0.0.5` | VXI-11, port found through the portmapper |
| `serial:/dev/ttyUSB0:115200` | Serial, baud rate optional |
| `usbtmc:RESOURCE` · `visa:RESOURCE` | USBTMC and VISA resource strings, taken verbatim |

The driver is chosen by scoring the instrument's `*IDN?` reply, or named outright with
`--driver`; `--list-drivers` and `--list-limits` print what this build has. `--help` lists
every option.

### Exit codes

The exit code is the point of the whole thing, so it distinguishes a result from a broken
job — an emission over the limit is not the same event as an instrument that stopped
answering, and a pipeline treats them differently.

| Code | Meaning |
|---|---|
| `0` | The run finished and the verdict is within what `--fail-on` allows |
| `1` | The run finished and the verdict is worse than that |
| `2` | The command line, a limit file or the requested span was wrong; nothing was measured |
| `3` | The run could not be completed: the instrument, the transport or an output file failed |
| `4` | The run was cancelled (SIGINT/SIGTERM); a run already under way still sent its stop commands |

`--fail-on marginal` also fails the job for points inside the marginal band, and
`--fail-on never` reduces the exit code to "did the run complete".

### Artefacts

`--output-dir` writes five files under fixed names — `session.peakemi.json`, `results.csv`,
`results.json`, `trace.csv` and `report.pdf` — so a job can archive the directory without
knowing the generated run id. Name them individually with `--out-session`,
`--out-results-csv`, `--out-results-json`, `--out-trace-csv` and `--out-report-pdf`. The
session is autosaved after every verified point, so a job killed mid-run still leaves the
points it had already verified.

### In a pipeline

```yaml
- name: EMI pre-compliance scan
  run: |
    peakemi-cli --quiet --summary json \
      --instrument tcp:192.168.1.20 \
      --limit "CISPR 32 Class B radiated 10 m (QP)" \
      --correction antenna-factor.csv \
      --start 30M --stop 1G --dwell 1s \
      --eut "$GITHUB_REPOSITORY" --run-id "$GITHUB_RUN_ID" \
      --output-dir emi-artefacts | tee emi-summary.json

- uses: actions/upload-artifact@v4
  if: always()
  with:
    name: emi-artefacts
    path: emi-artefacts/
```

A configuration worked out interactively can be reused instead of restated: save the
session in the application and pass it as `--session run.peakemi.json`. Any option given
alongside it amends what the file says, and options left out leave it alone.

Where to find `peakemi-cli` in a release: beside the application in the Windows archive,
inside `PeakEmi.app/Contents/MacOS/` in the macOS disk image, and at `usr/bin/peakemi-cli`
inside the Linux AppImage (`./PeakEmi.AppImage --appimage-extract`). Building from source
installs both binaries into `bin/`.

## Licence

GPL-3.0-or-later, the full text is in [LICENSE](LICENSE). PeakEmi was written by Bitcrush
Testing ([original repository](https://github.com/bitcrushtesting/peakemi)); this version is
modified and developed further by Thomas Van Aken, as the [changelog](CHANGELOG.md) records. The plugin API headers are
dual-licensed so that proprietary in-house drivers remain possible; see
[requirements.md §1.4](docs/requirements.md#14-technology-stack-con-3).
