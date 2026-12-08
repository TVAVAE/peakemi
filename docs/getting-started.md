# Getting started

From a first run without hardware to a report from your own bench. Each step links to the
guide that covers it in full.

## 1. Install or build

- **From a package:** unzip `PeakEmi-<version>-windows-x64.zip` anywhere and start
  `peakemi.exe`. On a PC without the Visual C++ runtime, run the `vc_redist.x64.exe` in the
  same folder once. Packages are on the [releases page](https://github.com/TVAVAE/peakemi/releases),
  or made locally with `scripts\windows\build.ps1 -Package`.
- **From source on Windows:** `scripts\windows\build.ps1` builds and starts it; see
  [Building](../README.md#building) for Linux and macOS.

## 2. A first run, without hardware

PeakEmi comes with a simulated analyzer whose spectrum fails CISPR 32 class B in a few places.

1. Click the instrument button in the top bar (**Connect instrument…**), select
   **PeakEmi Simulated Analyzer** and **Connect**.
2. Pick **CISPR 32 Class B radiated 10 m (QP)** in the limit list next to it. A limit brings
   its band and its detector along: this one sets the span to 30 MHz – 1 GHz and the
   verification to quasi-peak; a conducted limit would set 150 kHz – 30 MHz.
3. Press **Start run** (F5).

![The main window after a simulated run](images/main-window.png)

Phase 1 scans the band with the peak detector, flags the peaks that come within the margin of
the limit, and Phase 2 measures each flagged peak again with the quasi-peak detector. The
results strip below the spectrum lists every verified point with its margin and verdict;
Ctrl+J folds it away.

## 3. Describe your bench once

**Analyzer ▸ Test set-ups…** opens the set-up library. **New** offers the measurement methods —
AC or DC LISN, RF current probe, antenna, TEM cell, near-field probe, or a custom chain — and
draws the method as a block diagram:

![The set-up library](images/test-setups.png)

- Switch on the blocks your bench has (a transient limiter, an attenuator, a preamplifier)
  and off the ones it does not.
- Click a block to fill in its device in the table: model, serial number, calibration due
  date, notes, and its correction — a fixed value, an imported table, or one written in the
  editor (**Correction ▸ Edit table…**).
- **Save**. **Print sheet…** gives a one-page PDF to keep with the bench.

See [Test set-ups](test-setups.md).

## 4. Let the set-up prepare the measurement

Choose the set-up in the box at the left of the top bar. Its corrections go into the run at
once. Then, the first time:

1. Connect the analyzer: *Analyzer ▸ Instruments…* (or the instrument button), pick it (or **Add address…**
   for a LAN instrument such as an R&S FSL at its VXI-11 address), **Connect**, and press
   **Save to set-up**.
2. Open *Analyzer ▸ Run settings…* (Ctrl+,) and set the span, bandwidths, detectors, peak search and dwell for this
   bench; press **Save to set-up**.

![Run settings](images/run-settings.png)

The row under the top bar holds the analyzer's settings -- start, stop, RBW, VBW, detector,
reference level, attenuation, preamplifier, sweep time and points -- offering what the connected
analyzer has. Beside each is what the analyzer actually set, marked where it differs from what
was asked.

From then on, choosing the set-up connects its analyzer and loads its settings, and PeakEmi
starts on the set-up used last. **File ▸ New session** asks which bench a new session is on;
the session keeps a copy of the set-up for its report.

## 5. Measure, compare, re-measure

- **Zooming:** drag a box over a region to zoom into it; double-click or Home to see all of
  it again. The mouse wheel zooms in frequency, Shift + drag moves along the band.
- **Markers:** right-click near a peak for marker 1 or 2, or press M for one on the next peak;
  the **Markers** tab lists up to six with their level, margin and a note of your own.
- **Before and after a fix:** in the **Traces** tab, **Keep current** before the change,
  measure again after it, and both are on screen. **Math…** gives the difference.
- **One peak again:** select rows in **Results** and **Re-measure selected**, or right-click
  the peak on the spectrum. Only those frequencies are measured, without a new scan.
- **Limits and corrections of your own:** *Analyzer ▸ Run settings…* ▸ limit lines and corrections
  ▸ **New…** or **Edit…** opens a table with a live preview.

![Reference trace and markers](images/analysis.png)

See [Analysis tools](analysis-tools.md).

## 6. Report

**Generate PDF report…** writes the session report: the EUT, the run settings, the set-up's
diagram and devices with their calibration on the day of the measurement, the spectrum and
every verified point. In Live, **F9** keeps a moment with a comment; the report shows each one
with its graph and markers, and a timeline of what was done when. **File ▸ Export ▸ Report template…** sets the company, logo and text sections.

![A page of the session report](images/report-session.png)

## 7. A full test plan

For a pre-compliance campaign — conducted on L1 and N, radiated horizontal and vertical —
**Campaign ▸ New campaign** starts from CISPR 32 / EN 55032 or FCC Part 15 B. **Test plan**
in the top bar shows it beside the spectrum: run each test, attach an ambient scan, override
a verdict with a reason, add comments, equipment and photos, sign it off and lock it.
**Generate campaign report…** writes one PDF for all of it. *Run ▸ Run the whole test plan…*
steps through the tests -- all, or those not yet measured -- showing each one's port and
procedure first, to measure, skip or stop, and files each measurement under its test.

![The test plan beside the spectrum](images/test-plan-window.png)

See [Test campaigns](campaigns-design.md).

## Finding a command

**Ctrl+K**, or the magnifier in the top bar, finds any command by a few letters of what you
want to do -- "noise", "export csv", "max hold" -- and Enter runs it. The menus keep the
everyday commands in view and group the rest:

- *File ▸ Export* -- results as CSV or JSON, the Excel workbook, the trace, the plot image and
  the report template; *File ▸ Compare* -- an earlier session, the worst case of several, a DUT
  off/on comparison.
- *Run* -- measuring: Live, a scan, a snapshot; *Run ▸ Trace mode* -- max hold, min hold,
  average or each sweep, also the one button next to Live; *Run ▸ Live options* -- follow the
  zoom, the probe tone, catching intermittent emissions; *Run ▸ Bench* -- checks of the bench
  itself: ambient, noise floor, bench check, cable or attenuator.
- *Analyzer* -- the instrument and how it sweeps: connecting it, the run settings (span,
  bandwidths, detectors, limits) and undoing a change to them, the analyzer's own settings,
  the test set-ups, its screenshot, resetting it, and the driver plugins.
- *Markers* -- the marker keys: peak search, next peak, adding and clearing markers.
- *View* -- how the graph and the window look: the frequency axis, auto scale, the radio
  bands, light or dark, and which panels are shown.
- *Tools* -- the near-field map, the EMC calculator, known emissions, the culprit clock, the
  live view on a tablet and the scripting interface.
- Pause and Stop appear while a run is going. A command that needs the analyzer while it is not
  free says why and offers the way out: connect it, or stop Live and go on.

## Picking up where you left off

- **The analyzer connects itself.** At start-up PeakEmi connects the analyzer it was connected
  to last time -- or the chosen set-up's -- and says so in the log. If it is not there, the
  log says why, without a dialog; connect it with the instrument button when it is ready.
  *Analyzer ▸ Connect the last analyzer at start-up* switches this off.
- **The status bar says what the bench is doing**: the analyzer, whether it is ready, in Live
  or measuring, and the span. A click on it does the next thing: connect, stop Live or the
  run, or open the analyzer's settings.
- **An overload comes with its fix.** When the signal reaches the reference level, a bar over
  the graph says where, with *Reference level +10 dB* and *Attenuation +10 dB*; Live uses the
  new setting from the next sweep.
- **Unsaved work survives a crash.** While there is unsaved work, PeakEmi keeps a copy aside
  every minute. After a crash it offers to restore it at the next start; a normal close or a
  save removes the copy.
- **Live is quick by default.** *Run ▸ Live options ▸ Fast preview* sweeps each band with the
  coarsest standard bandwidth that takes it in one sweep and the peak detector: 30 MHz to
  1 GHz in one sweep instead of nine. Zoom in for a finer look; a scan always uses the full
  settings.
- **Ctrl+Z undoes a settings change** -- reference level, attenuation, span, limits -- one
  step at a time.
- **Save names a new session itself**, after the EUT and the time, in *Documents/PeakEmi* or
  the folder set with *File ▸ Sessions folder…*; *Save as* chooses another name.
- **An empty graph says what to do next**: connect the analyzer, or start Live, with the
  button for it.
- **A stuck analyzer** -- one that takes the connection but answers nothing -- is cleared by
  *Connect*, and found by the LAN scan. *Analyzer ▸ Reset the analyzer…* puts every analyzer
  setting back to its defaults without switching it off and on.
- **Light or dark**: PeakEmi follows Windows' app mode, or *View ▸ Appearance* sets it to
  light or dark whatever Windows is; it switches at once and is kept for the next start.
- **Recent sessions** are under *File ▸ Open recent*. Files can be dropped on the window: a
  session is opened or added to the view as references -- PeakEmi asks which when something is
  on screen -- a trace CSV becomes a reference, a limit line (JSON, or a CSV naming it with
  `# name:`) is added and ticked, and a test set-up is added to the library and chosen.

## Headless

`peakemi-cli` makes the same measurement from a script or a build server and returns the
verdict as its exit code; see [Headless runs and CI](../README.md#headless-runs-and-ci).
