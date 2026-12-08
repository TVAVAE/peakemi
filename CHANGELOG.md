# Changelog

This PeakEmi ([TVAVAE/peakemi](https://github.com/TVAVAE/peakemi)) started as a fork of
[PeakEmi](https://github.com/bitcrushtesting/peakemi) by Bitcrush Testing, released under the
GPL-3.0, and is developed on its own from 0.4.0 on. The original is kept as a read-only
`upstream` remote, so a change there can still be taken over, but nothing waits on it.

Work happens on `main`, and each version is a tag on it (`v0.4.0`, `v0.5.0`, ...). The
`feature/*` and `integration` branches, and the `-fork.N` tags, are from the time the work was
kept ready to offer upstream; they stay for the history.

## [Unreleased]

## [0.17.0] – 2026-12-08

Markers can be put on traces measured before, not only the live one -- also in a session of
references alone -- and each gets a colour of its own. The menus are grouped by what they act
on, with a new Analyzer menu, and the interface can be set to light or dark.

### Added

- **View ▸ Appearance**: *As Windows is*, *Light* or *Dark*. The interface switches at once,
  and the choice is kept for the next start.
- **A colour for each marker**: *Colour…* in the Markers tab, a double-click on a marker's
  name, or *Colour of marker N…* on the graph. The marker keeps it as it moves; it is saved
  with the session and shown beside the marker in the report.
- **Markers on an earlier trace**: a marker can read a reference -- the max hold before a fix,
  a session added to the view -- instead of the measurement. *New markers go on* in the Markers
  tab chooses the trace for new markers, shown in its colour and marked with a diamond in the
  graph's legend; a session of references alone, without a measurement, takes its first
  reference. *On trace* moves a marker to another trace, and the graph's right-click menu has
  *Add a marker on* each trace shown; the peak keys search the marker's own trace. The trace
  is saved with the session and listed in the report's Markers table.

### Changed

- **The menus are grouped by what they act on.** A new *Analyzer* menu holds the instrument and
  how it sweeps: *Instruments…*, *Run settings…* (Ctrl+,; it was at the bottom of *View*),
  *Undo settings change*, *Analyzer settings…*, *Test set-ups…*, *Analyzer screenshot*,
  *Reset the analyzer…*, connecting at start-up and the driver plugins. The marker keys have a
  *Markers* menu of their own; *View* keeps how the graph and the window look; *Tools* keeps
  the tools.

## [0.16.1] – 2026-12-08

A session dropped on the window can be added to what is on screen to compare, instead of only
replacing it.

### Changed

- **A session dropped on the window asks what to do with what is on screen**: *Add to this
  view* draws its measurement and references over the session on screen as references, named
  after the file, to compare; *Open* puts it in place of this one. With nothing on screen it
  opens without asking; during a run or Live it is added. Several dropped at once: the first
  is opened and the others added, instead of only the first being taken.

## [0.16.0] – 2026-12-08

Markers you can work with -- up to six, in a tab of their own, with the analyzer's peak keys on
whichever is selected -- and Live you can report on: F9 keeps a moment with a comment, and the
report shows each one with its graph and markers, and a timeline of what was done when.

### Added

- **Up to six markers, in a Markers tab** next to Results: frequency, level, the difference to
  M1 and the margin to the limit, following Live sweep by sweep. Type a frequency to move one,
  or a note to say what it is. Markers are added on the next peak (M), on the six highest peaks
  at once (Shift+M), from the graph's right-click menu, and dragged along the trace.
- **The peak keys move the selected marker**: Peak, Next, ◀ and ▶ in the tab, or P, N and
  Ctrl+Left/Right, work on whichever marker is selected, not only M1.
- **Markers are saved with the session and listed in the report** with their notes, under the
  spectrum.
- **Snapshot with a comment (F9)**: keeps what Live shows -- the sweep, the markers and the graph
  -- with a word on what was going on. *Live options ▸ Live observations…* lists them to edit,
  remove or put back on the graph as a reference.
- **Live observations in the report**: each snapshot with its time, comment, markers and graph,
  followed by a **Timeline** of the observations, fixes, catches and scans in the order they
  happened.

## [0.15.0] – 2026-12-07

PeakEmi picks up where you left off -- the analyzer reconnects, unsaved work survives a crash --
and Live is fast: 30 MHz to 1 GHz in one sweep instead of nine. An overload comes with its fix,
Ctrl+Z undoes a settings change, and Save asks nothing for a new session.

### Added

- **The last analyzer connects at start-up** -- or the chosen set-up's. A failure is said in
  the log, not in a dialog. *Tools ▸ Connect the last analyzer at start-up* switches it off.
- **Unsaved work survives a crash**: kept aside every minute while there is any, offered back
  at the next start, removed on a normal close or a save.
- **File ▸ Open recent**: the last eight sessions opened or saved.
- **Limit lines and test set-ups can be dropped on the window**: a limit line is added and
  ticked, a set-up is added to the library and chosen.
- **Fast preview in Live** (*Run ▸ Live options*, on by default): each band is swept with the
  coarsest standard bandwidth that takes it in one sweep -- never finer than CISPR 16 asks --
  with the peak detector and the analyzer's own sweep time. 30 MHz to 1 GHz is one sweep at
  1 MHz instead of nine at 120 kHz, so a change on the bench shows in seconds; zoomed in, the
  bandwidth gets finer by itself. Scans always measure with the full settings.
- **Undo for run settings** (Ctrl+Z, *Run ▸ Undo settings change*): reference level,
  attenuation, span, limit lines and the rest, one step at a time; quick edits are one step.
- **An empty graph says what to do next**: connect the analyzer, or start Live, with the
  button for it, and that files can be dropped there.

### Changed

- **An overload comes with its fix**: a bar over the graph says where the signal reached the
  reference level, with *Reference level +10 dB* and *Attenuation +10 dB*. In Live the new
  setting is used from the next sweep, and an overload still there is said again.
- **The status bar's analyzer badge** says what is connected, whether it is ready, in Live or
  measuring, and the span; a click connects, stops, or opens the analyzer's settings.
- **Save asks nothing for a new session**: it is named after the EUT and the time
  (`PSU-rev-B_2026-12-07_2215.json`) in the sessions folder -- *Documents/PeakEmi* unless
  changed with *File ▸ Sessions folder…*. *Save as* still asks.
- **The results come into view when a scan has them**, as the waterfall does when Live starts.

## [0.14.0] – 2026-12-07

Every command is found by typing (Ctrl+K), the menus and the top bar are shorter, a command that
cannot run says why, and the analyzer can be reset -- or found by the LAN scan when it is stuck.

### Added

- **Find a command (Ctrl+K)**: type a few letters of what you want to do -- "noise",
  "export csv", "max hold" -- and Enter runs it. Every command of the menus, the top bar and
  its buttons, and the panels is there, with where it lives; what cannot run now is greyed.
  Also the magnifier in the top bar and *Help ▸ Find a command…*.
- **Reset the analyzer** (*Run ▸ Bench*): every analyzer setting back to its defaults,
  without switching it off and on -- front-panel settings, markers, an overload indication.

### Changed

- **Fewer entries in the menus.** *Run* goes from 25 entries to 10: max hold, min hold and
  average are under *Trace mode*; following the zoom, the probe tone and catching
  intermittent emissions under *Live options*; ambient, noise floor, bench check, cable or
  attenuator and the analyzer screenshot under *Bench*. *File* keeps its exports under
  *Export* and the comparisons under *Compare*. *Disconnect* is in the instrument button only,
  *Manage driver plugins…* moved to *Tools*.
- **A simpler top bar**: one *Trace mode* button instead of three hold buttons, saying which
  is on, and Pause and Stop only while a run is going. *Abort run* is now *Stop*.
- **A command that cannot run says why**, instead of being greyed out. The DUT off/on
  comparison, the whole test plan, the ambient scan, the noise floor and bench checks, the
  cable or attenuator measurement and the analyzer screenshot say what is missing and offer
  the way out: **Connect** when no analyzer is connected, **Stop Live and go on** while Live
  runs. In the command search, a greyed command shows why, and Enter on it says so.

### Fixed

- **The LAN scan finds a stuck analyzer.** An address that takes the connection but answers
  nothing gets the same VXI-11 device clear as *Connect*, and is asked again. Before, a
  stuck analyzer was simply missing from the list.

## [0.13.1] – 2026-12-07

The tablet shows the same graph as the window, session and trace files can be dropped onto it,
and a stuck analyzer is freed on *Connect*.

### Added

- **Drag and drop**: a session file (`.json`) dropped on the window opens, as *File ▸ Open*
  would -- asking first about unsaved changes, and not while a run is going. A trace CSV
  dropped on the window, or a session or CSV dropped on the Traces panel, is added as a
  reference.

### Changed

- **The tablet view shows the same graph as the PeakEmi window**: every trace on it -- Live,
  max hold, references with their names and colours, maths results -- with the limit lines,
  markers, labels, legend and the window's zoom. It is drawn for the tablet's screen size and
  resolution and refreshed every second. Before, the tablet drew only the latest trace and the
  limit lines.

### Fixed

- An analyzer whose remote interface was stuck could stay stuck through *Connect*. The
  device clear PeakEmi sends it over VXI-11 counted as done whenever the analyzer answered,
  even when the answer was that it could not, and it had three seconds to finish. It now
  counts only when the analyzer reports the clear done, has ten seconds for it, and is asked
  `*IDN?` twice afterwards. A connection made over VXI-11 is cleared too, not only a raw
  socket, and every step is in the log.

## [0.13.0] – 2026-12-07

Reference traces named for what they are, and kept in the session file with everything else
on screen.

### Added

- **Reference traces can be renamed** to say what they are ("DUT off, ferrite"): double-click
  one in the Traces panel, press F2, or right-click it and pick *Rename…*. The new name is used
  in the list, the legend and the CSV export. The right-click menu also has *Export CSV…*,
  *Live − this reference* and *Remove*.
- **Saving a session keeps every trace.** The session file now holds the reference traces
  too, with their names, where they came from, their colours and whether they are shown;
  opening the file brings them all back. A Live max hold or Live trace still on the graph
  when you save is kept as a reference first, so nothing on screen is lost. Adding,
  renaming, hiding or removing a reference marks the session as changed. Older session files
  still open, without references.

### Fixed

- A session whose trace had a frequency point without a level (saved as `null`) opened with
  that whole trace empty. The trace now comes back with only that point empty.

## [0.12.1] – 2026-12-03

### Fixed

- Windows installers and ZIPs now include the DUT off/on comparison script beside the
  executable, so the Run-menu template works after installation without a manual repair.
  Both release and local ZIP packaging retain the scripts folder, and installer builds
  reject a stage that is missing the comparison template.

## [0.12.0] – 2026-12-03

The DUT off and on compared in one guided run, its increases verified with the run's detectors;
and an analyzer reply that arrives late can no longer be drawn as a spectrum.

### Added

- **DUT off/on comparison** (Windows): *Run ▸ DUT off/on comparison…* opens a PowerShell template
  that takes a max hold of a set number of complete sweeps with the DUT off, asks for it to be
  switched on, waits the settling time and takes the same with it on. The largest increases are
  listed in a new *DUT comparison* tab in Results, with the off and on levels and the difference,
  and are verified with the run's detectors; the graph shows on minus off. Everything is saved in
  a timestamped folder under *Documents\PeakEmi comparisons* and in the session;
  *Run ▸ Open DUT comparison…* opens a saved one. The script takes `-SetDutOff` and `-SetDutOn`
  blocks, so a power supply or relay can switch the DUT instead of the operator.
- The scripting interface: `CAPTURE <N>`, `CAPTURE?`, `CAPTURE KEEP`, `CAPTURE CSV` for a max
  hold of exactly N complete sweeps, and `COMPARISON LOAD`, `CHECK` and `VERIFY`. See
  docs/scripting.md.

### Fixed

- A late sweep-complete reply ("1") from an analyzer was read as a one-point spectrum, and
  stitched into the scan as flat 1 dBuV spans and diagonal drops. The reply to `*OPC?` must now be
  1, a trace must have more than one point, and either failure clears the interface before the
  next sweep. Stopping Live no longer leaves the analyzer's next queries cancelled.

## [0.11.0] – 2026-12-02

Working against a reference: Live as a difference to a kept trace, the max hold kept and reset
without stopping, intermittent emissions caught; the analyzer's settings read back from it; and
an R&S FSL left in a front-panel state now measures what is connected.

### Fixed

- Removing a reference: the Delete key in the Traces list removes the selected references, as
  Remove does, and ticking a reference's box also selects it. A display or frequency line is
  removed with Delete while the pointer is on it, as well as from its right-click menu.

- An R&S FSL's tracking generator left on from its front panel held every sweep through
  544.5-545 MHz for good on an FSL3: the analyzer never answered *OPC?, so a scan or Live over
  30 MHz to 1 GHz timed out, and its self alignment stopped at the generator. PeakEmi now switches
  the generator off when it identifies an FSL that has one; a run that uses it switches it on
  itself. With it off the same FSL3 sweeps 30 MHz to 1 GHz in its 3.4 s.
- Trace math left on at an R&S FSL's front panel made every PeakEmi measurement one trace minus
  another: a flat line near 0 dB whatever was connected. PeakEmi now switches trace math off when
  it connects, as it already set the trace back to clear/write and the sweep count to 1. Found on
  an FSL3 with a 50 ohm termination: the floor stayed at -1.5 dBuV with 0, 10 and 20 dB
  attenuation, and moved 10 dB per 10 dB once math was off.
- The reference level never reached an R&S FSL: it takes the level in dBm whatever the display
  unit, refused "80.00" as 80 dBm, out of range, and kept its own -- an FSL3 stayed at
  29.6 dBuV, with the attenuation following it down to 0 dB. It is now sent in dBm with its
  unit, "-27.00DBM" for 80 dBuV, and read back as asked. Found with the analyzer settings'
  read-back.
- On an R&S FSL with a video bandwidth left far under the resolution one on its front panel,
  every sweep took four times what the analyzer said -- 19 s for 4.5 s -- and PeakEmi gave up
  after 15 s, three times, while the analyzer went on sweeping. A run that sets no video
  bandwidth now switches it to automatic, and PeakEmi waits five times the sweep time the
  analyzer gives, plus its usual margin, before calling it a timeout. Tried on an FSL3: a
  30 MHz to 1 GHz scan with three peaks verified in 33 s.

### Added

- **Keep max hold** in Traces captures the accumulated maximum as a reference during Live
  or after it stops. **Reset max hold** starts a fresh accumulation while preserving kept
  references, so device-off and device-on maxima can be compared without stopping Live.
- **The analyzer's settings**: a row under the top bar holds the scan's start and stop, RBW,
  VBW, detector, reference level, attenuation, preamplifier, sweep time and points, offering
  what the connected analyzer has, and shows beside each what the analyzer actually set, marked
  where it differs from what was asked. They are also the *Analyzer* tab of the Settings window.
- **Display and frequency lines**: a right-click on the graph puts a line at that level or that
  frequency; drag it to move it, name or remove it from its own menu. The lines are kept in the
  session file and drawn in the report's graph.
- **Live against a reference**: *Live − this reference* in the Traces tab shows each Live sweep
  as its difference to the selected reference, around a 0 dB line, to see what a fix does while
  it is made. Limits and the other references are hidden meanwhile; switching it off, or
  removing that reference, gives Live as measured.
- **Catch intermittent emissions**: in Live, *Run ▸ Catch intermittent emissions* keeps every
  sweep in which something goes over the limit where it usually is under it, or rises well
  above its usual level, with the time; *Run ▸ Caught emissions…* lists them and shows any on
  the graph, and the report lists them too.
- **Known emissions**: select a result and press *Name…* -- "USB 480 MHz", or a clock and all
  its harmonics, which the dialog offers when the clock finder sees a family -- and every run from
  then on names the points that are that emission, in a *Known as* column and in the report.
  The names are kept beside the set-up library, so a shared set-up folder shares them; *Tools ▸
  Known emissions…* changes or removes them.
- **How long a run will take**, next to *Start*: the analyzer's own sweep time for each
  segment when one is connected and idle (on the FSL, `:SENSe:SWEep:TIME?` with the run's
  settings), the peaks to verify with each detector, and an allowance for the transfers; a rule
  of thumb, said to be rough, without an analyzer. The tooltip breaks it down.

## [0.10.0] – 2026-11-30

Tools for finding and fixing what fails: the culprit clock named, a fix journal, a probe tone
to listen to, and the spectrum on a tablet; and a limit list that fits the set-up.

### Added

- **Find the culprit clock**: *Tools ▸ Find the culprit clock…* sorts the peaks into families of
  harmonics of one fundamental -- the crystal, clock line or switcher to look for on the board --
  with how many of each fail, and marks a family on the graph. After a run, the log names the
  fundamental when most of what fails is one family.
- **Fix journal**: *Run ▸ Fix journal…* logs each fix tried -- what, a note, a photo -- with the
  worst margin before it; the next run or re-measure records the margin after and what it
  gained. Kept with the session, and listed in the report under *Fixes tried*.
- **Live view on a tablet**: *Tools ▸ Live view on a tablet* shares the spectrum on screen as a
  web page on the lab network, refreshed every second, to watch on a tablet or phone beside the
  equipment. Read-only, off until switched on.
- **Probe tone**: *Run ▸ Probe tone* (F8) plays a tone in Live whose pitch rises with the highest
  level on the graph, so a near-field probe can be moved over the board by ear. Needs Qt
  Multimedia, which the release builds now include.

### Fixed

- Live started again right after it was stopped could be taken for stopped by the window: the
  first run's end, still on its way, switched the Live button off while the new run went on
  sweeping, and the button could then neither stop it nor start another -- with zooming and
  buttons pressed quickly, PeakEmi stopped answering. A run now counts as going until its end
  has reached the window.

### Changed

- The limit list in the top bar offers only the standards that fit the chosen set-up:
  conducted limits for a LISN or current-probe set-up, radiated ones for an antenna or TEM
  cell. A near-field probe or custom chain, or no set-up, offers them all. A limit of the
  other kind left from before says so, to be replaced. While Live runs every standard is offered,
  and one chosen is drawn over the sweep without moving its span. *No limit line* is always
  the first choice.
- PeakEmi looks for a newer version at every start, not once a day: a release is seen the
  first time PeakEmi is opened after it is out, as the button in the status bar.

## [0.9.1] – 2026-11-30

The first update installed from PeakEmi itself, and a fix found while trying it.

### Fixed

- After an update of a PeakEmi installed for all users, the installer started PeakEmi again
  with the administrator rights it had been given; it now starts it as the user who updated.

## [0.9.0] – 2026-11-30

Live follows the zoom, so a zoomed-in sweep takes seconds, and a Windows installer, after which
PeakEmi finds and installs its own updates.

### Added

- **Live follows the zoom**: in Live, zooming in on the graph retunes the analyzer to the span
  in view, so a sweep that took nine segments takes one. A banner over the graph names the span
  swept, with a button back to the whole span; *Run ▸ Live follows the zoom* switches it off.
- Live draws each segment of a sweep as it arrives, over the previous sweep in a faint line,
  instead of nothing until the whole span is in.
- **Windows installer**: `PeakEmi-<version>-windows-x64-setup.exe` beside the zip in every
  release. It installs for the current user without administrator rights, adds a Start-menu
  entry and an uninstaller, and installs a newer version over an older one. The Microsoft C++
  runtime is included, in the zip too, and peakemi.exe has its icon and version information.
- **Updates from PeakEmi**: *Help ▸ Check for updates* finds a newer release on GitHub and
  shows its notes; on an installed Windows copy it downloads the installer, checks it against
  the SHA256SUMS the release now publishes, offers to save the session, and installs and
  restarts. A quiet check once a day at start-up shows a button in the status bar when there
  is one; *Check for updates at start-up* switches it off.
  See [docs/updates.md](docs/updates.md), also for trying it against a release list of one's
  own (`PEAKEMI_UPDATE_URL`).

## [0.8.0] – 2026-11-30

Live sweeping with a waterfall for debugging, a check that the bench sees what it judges,
before/after and H/V comparisons, measurement uncertainty in the verdict, radio bands on the
plot, analyzer marker keys, the whole test plan in one go, the analyzer's own screen in the
report, an overload warning, a daily bench check, a run history, an Excel export, cable loss
measured with the tracking generator, a near-field map of the board, and a scripting interface.

### Added

- **Live mode**: *Live* in the top bar (F7) sweeps the span again and again until pressed
  again, with no peak selection and no Phase 2, to watch an emission change while a near-field
  probe is moved or a fix is tried. *Max hold* keeps the highest level of every sweep; switching
  it off and on starts it again. Nothing is filed in the session; the last sweep, or the
  max-hold, can be kept as a reference trace. The sweep segments and their commands apply.
- **Noise floor check**: *Run ▸ Noise floor check…* scans with the analyzer input terminated,
  or the bench as it measures with the equipment off and unpowered, and holds the scan against
  the chosen limits with the set-up's corrections. It says how far under the limit the floor
  stays at worst, and where it comes closer than 6 dB -- where a reading near the limit is as
  much noise as emission. The floor is drawn on the graph, kept with the session, and named in
  the report.
- **Waterfall**: a tab in the strip under the spectrum shows each live sweep as a row, the
  newest at the top, coloured from the quietest to the loudest level. An emission that comes and
  goes shows as a broken line; the cursor reads frequency, level and how long ago.
- **Before and after**: *File ▸ Compare with an earlier session…* matches each verified point
  with the earlier run's, of the same detector within two bandwidths, and shows both levels, the
  change in dB and the verdict now; new and gone peaks are listed too. The comparison is kept
  with the session and printed in its report.
- **Worst case of positions**: *Run ▸ Position* names where the next run is made from
  (horizontal, vertical, or any other), and every verified point carries it. *File ▸ Worst case
  of sessions…* keeps, per frequency and detector, the point with the smallest margin of several
  runs, with where it was measured, and the maximum of their traces.
- **Measurement uncertainty**: Run settings take the bench's expanded uncertainty (k = 2).
  Where it is larger than CISPR 16-4-2's U_cispr for the band (3.8 / 3.4 dB conducted, 6.3 /
  5.2 / 5.5 dB radiated), every verified point is judged raised by the difference, as the
  standard requires; the level stays as measured, and the report says which applied. Check the
  values against the edition you test to.
- **Radio bands**: *View ▸ Radio bands* (Ctrl+B) shades the broadcast, mobile, amateur, aviation
  and ISM bands -- European allocations -- each named where it fits and in the cursor readout, to
  tell an ambient carrier from the equipment's emission.
- **Marker keys**: *View ▸ Markers* -- Peak search (P), Next peak (N), Next peak left and right
  (Ctrl+Left/Right), Marker 2 to peak (Shift+P) -- on the measurement in view. Live mode has Min
  hold and Average (the last 10 sweeps) beside Max hold.
- **The whole test plan in one go**: *Run ▸ Run the whole test plan…* steps through the
  campaign's tests, all or only those not yet measured, and before each shows its name, port and
  procedure, to measure, skip or stop. Each measurement is filed under its test.
- **The analyzer's own screen**: *Run ▸ Analyzer screenshot* keeps the instrument's screen with
  the session, shows it, and prints it in the report. On the R&S FSL as a PNG hardcopy read back
  over the network -- written from the operating manual, to be tried on an instrument.
- **Overload warning**: a sweep that reaches its reference level is reported once -- in the
  log, the status bar and a red OVLD on the plot -- kept with the session and printed in the
  report: the reading there may be clipped, and the input may be taking more than it should. With
  *Stop when a sweep reaches the reference level* in Run settings the run stops instead.
- **Daily bench check**: *Run ▸ Bench check…* measures a reference source -- a comb generator in
  place of the equipment -- with the set-up's settings. The first time it becomes the set-up's
  reference; after that each of its lines is held against it within 2 dB, and PeakEmi says
  whether the bench reads as it did and where it is furthest off. The check is kept with the
  session and named in the report.
- **Run history**: *File ▸ Run history…* (Ctrl+H) lists every saved run -- the autosaves and the
  folders sessions are saved in -- per equipment under test, with its worst margin, above a chart
  of that margin run by run against the limit. Double-click opens a run.
- **Excel export**: *File ▸ Export to Excel…* writes an .xlsx with a sheet each for the summary,
  the verified points, the comparison with an earlier run and the last scan, numbers as numbers.
- **Cable loss with the tracking generator**: *Run ▸ Measure a cable or attenuator…* sweeps with
  the analyzer's tracking generator straight to the input, then with the part in between; what
  the part loses becomes a correction table, shown as a curve, saved as a file or put on a
  device of the set-up. On the R&S FSL models with the generator (.13, .16, .28), from the
  operating manual -- to be tried on an instrument.
- **Near-field map**: *Tools ▸ Near-field map…* takes a photo of the board; with Live running,
  click the photo where the probe is to keep the highest level read there in the chosen band.
  The spots are laid over the photo as a colour map, kept with the session and printed in the
  report.
- **Scripting interface**: *Tools ▸ Scripting interface* lets a script or test sequencer on this
  PC set the limit and span, start a run, and read the state, verdict, worst point and results,
  and save the session, report or workbook, one text command a line on 127.0.0.1:5026. See
  [docs/scripting.md](docs/scripting.md).

### Fixed

- Zoomed in on a long scan, the trace fell apart into scattered vertical bars and narrow peaks
  disappeared: the plot thinned it as if the whole scan were in view. It is now one line,
  thinned only when the points in view outnumber the display's columns.
- An analyzer whose remote interface was stuck -- it takes the connection but answers nothing,
  as an R&S FSL did after an earlier session was cut off -- left the connection waiting. PeakEmi
  now clears the instrument on connect (a VXI-11 device clear, also tried when connected over the
  raw socket), and if it still does not answer, says so and what to do.
- Choosing a set-up in the top bar could read it after the list of set-ups was reloaded, and
  crash on macOS.
- On an R&S FSL left with a sweep count above 1 or a fixed sweep time, every sweep timed out:
  one single sweep was many. PeakEmi now sets the sweep count to 1 and the trace to clear/write
  on connect, and the sweep time to automatic when the run sets none. Tried on an FSL3.
- Stopping a run cleared the analyzer connection from the window's thread while the measurement
  thread was using it; it is now cleared on the measurement thread, before its next command.

## [0.7.0] – 2026-11-29

More standards in the catalogue, labels on the graph, the ambient told apart, and commands
around each band.

### Added

- **Limit lines for more standards**: CISPR 11 / EN 55011 (group 1, class A and B, conducted and
  radiated at 10 m), CISPR 14-1 (household appliances, conducted), CISPR 15 (lighting, conducted
  from 9 kHz), EN 61000-6-3 and EN 61000-6-4 (conducted and radiated), MIL-STD-461G CE102 (28 V
  basic curve), the FCC Part 15B average limits, CISPR 32 at 3 m, and CISPR 32 above 1 GHz with
  its average and peak limits. Each names the table it comes from; check it against the edition
  you test to. Every quasi-peak limit with an average one is offered as a "(QP + AV)" pair.
- **Labels on the graph**: right-click, *Add a label here…*, for a note pinned to a frequency
  and level; drag it to move it, right-click it to edit or remove it. Labels are kept with the
  session and printed in its report.
- **Ambient scan on the bench**: *Run ▸ Ambient scan…* scans with the equipment switched off,
  with or without a campaign test. The scan is drawn in grey under the measurement and kept with
  the session, and every verified point the ambient comes within 6 dB of is marked "ambient" in
  the results and the report. The verdict stays as measured, for the operator to judge.
- **Commands around each band**: a sweep segment can carry a command for before its band and
  one for after, to switch a relay to the band's antenna or attenuator. They are sent around the
  scan of the band and around a Phase 2 dwell on a peak in it, never two bands at once.
- **Cable current to field strength**: the field a cable's common-mode current may radiate,
  taken as a short dipole seen broadside (E = 1.257e-6 x f x I x L / d, a cable longer than half
  a wavelength counted as half a wavelength, +6 dB over a ground plane). In the EMC calculator,
  and in the traces panel as *Current → field…*, which turns a current-probe trace in dBµA into
  a reference trace in dBµV/m to lay against a radiated limit. An estimate, not a measurement.
- **A command device of its own**: the run's commands -- start, end and per band -- can go to a
  serial port or a TCP socket, with its baud rate or port and line ending, instead of over the
  instrument's connection. In the app and the command-line runner.

## [0.6.1] – 2026-11-29

0.6.0 was withdrawn on the day it was published; this version replaces it.

Quasi-peak and average in one run, sweep segments, harmonic markers and an EMC calculator.

### Added

- **Quasi-peak and average in one run.** Phase 2 verifies each flagged peak with every detector
  the chosen limits ask for, and judges each reading only against the limits of its detector.
  The limit list in the top bar offers each CISPR quasi-peak limit with its average one,
  "(QP + AV)".
- **Sweep segments**: bands of the scan with their own resolution bandwidth, sweep time,
  attenuation, preamplifier and scan detector, as a receiver is set up for a standard. Run
  settings edit them in a table, or fill them with the CISPR 16 bands over the span. A peak is verified with its band's bandwidth,
  attenuation and preamplifier. Saved with sessions and set-ups.
- **Harmonic markers**: right-click a peak, *Harmonics of …*, for lines at 2f, 3f, … up to the
  end of the view.
- **EMC calculator** (*Tools ▸ EMC calculator*): a level in dBm, dBµV, dBµA, W, mW, V, mV and µV
  across any impedance; a field strength or a limit at another distance, at 20 dB a decade;
  a reading through an antenna factor as a field strength, or through a current probe's
  transfer impedance as a current.

### Fixed

- A quasi-peak reading is no longer judged against an average limit of the same band, which
  failed points that passed the limit they were measured for.

## [0.5.0] – 2026-11-29

Zooming with a box, and limit lines that stay right when switching between them.

### Added

- Zoom into a region of the spectrum by dragging a box over it, frequency and level together.
  Double-click or Home fits the display again; moving along the band is now Shift + drag or
  the middle mouse button, as a plain drag draws the box.

### Fixed

- Choosing a limit in the top bar moves the span to that limit's band when the span lies
  outside it, so switching between a conducted and a radiated limit no longer leaves a line
  with nothing to draw and a scan with nothing to judge. A narrower span inside the band is
  kept.
- Changing the limit after a run judges the measurement again against the new limit: the
  verdict on the plot, the margins and verdicts in the results, and the flagged peaks follow
  the limit chosen now instead of the one the run was made with. A run from the other band
  shows no verdict rather than a pass, and the display keeps to the band chosen. Every change
  of limits fits the display to the chosen span and the whole limit line, so a limit at
  another level in the same band is no longer drawn above or below the display.
- Choosing an average limit sets Phase 2 to the average detector, a quasi-peak limit to the
  quasi-peak detector.
- Only the chosen limit lines are drawn. A limit chosen before and then deselected stayed on
  the plot and in its legend, so lines from earlier choices piled up.

## [0.4.1] – 2026-11-29

The first published release of this line: `v0.4.0` was tagged, but its macOS package did not
build, so it was never published.

### Fixed

- Builds on macOS: trace files are read with Qt's number parser, as Apple's C++ library has no
  `std::from_chars` for floating-point numbers.
- The Windows packages carry Qt's offscreen platform plugin, without which `peakemi-cli`
  could not start on a PC that has no Qt.

### Changed

- The README is a tour of the application, with a screenshot of every screen and dialog and
  pages of the session, set-up and campaign reports; [Getting started](docs/getting-started.md)
  walks from a first simulated run to a report from your own bench.
- The screenshot tool opens on a saved bench and connects it from the top bar, as a user
  would, and `tools/screenshots/report_pages.py` turns the sample reports into images.

## [0.4.0] – 2026-11-28

Everything below in one line of its own: the fork's feature branches are merged into `main`.

### Changed

- Developed on its own: one `main` line instead of a branch per feature for upstream.
- `scripts\windows\build.ps1 -Package` makes a zip to hand PeakEmi to someone without a build:
  both programs, their Qt libraries, the Visual C++ runtime installer, the README, this
  changelog, the licence and the resources.
- The macOS jobs run on `macos-15`; GitHub no longer starts the `macos-14` configuration.

## [0.4.0-fork.2] – 2026-11-28

### Added

- **Bench workspace** (`feature/bench-workspace`). One window built around the set-up you
  measure on: a bar with the set-up, the analyzer, the limit line and the run controls, the
  spectrum, and one strip below it for results, reference traces and the log that folds away
  (Ctrl+J). The instrument list and the full run settings open as dialogs from the bar; the
  test plan of a campaign is a column beside the spectrum, shown when switched on. Choosing a
  set-up loads its run settings and corrections and connects its analyzer; a set-up learns
  both through **Save to set-up** in those dialogs. PeakEmi starts on the set-up used last.
  This branch builds on all the others and is not meant to go upstream on its own.
- **About** names this version as the fork, links to it and to this changelog.

### Fixed

- Loading a run configuration unticks the limit lines it does not list; before, limits piled
  up from one configuration to the next.
- Every feature branch builds and passes static analysis on Linux (GCC 13 with warnings as
  errors) and with clang-tidy, not only on Windows: float promotion in the set-up diagram,
  unchecked optional values in the campaign dock and the diagram view, rounding in the theme,
  and a handful of smaller findings.

## [0.4.0-fork.1] – 2026-11-28

Follows upstream PeakEmi 0.3.1: everything in it is included.

### Added

- **Rohde & Schwarz FSL** (`feature/rs-fsl-driver`, draft PR #1). A driver for the FSL3,
  FSL6 and FSL18 in spectrum-analyzer mode: the model's frequency range, the CISPR
  bandwidths on the EMI filters, the quasi-peak detector, and the options read from `*OPT?`
  (B7 for 200 Hz, B22 preamplifier). Written from the manual and not yet verified on an
  instrument. See [docs/instruments/rs-fsl.md](docs/instruments/rs-fsl.md).
- **Instrument look, light and dark** (`feature/instrument-theme`). A theme of PeakEmi's
  own that follows Windows between light and dark; the spectrum drawn like an analyzer
  display, with a settings bar, start/span/stop, boxed markers and legend; and later the
  EMI-receiver view: logarithmic frequency axis, a margin band under the limit, and the
  verdict on the plot.
- **Test campaigns** (`feature/test-campaigns`). A lab-style test plan for one equipment
  under test, started from CISPR 32 / EN 55032 or FCC Part 15 B class A or B: each test with
  its measurement, an ambient scan, a measured verdict that can only be overridden with a
  reason, comments, equipment with calibration due dates, set-up photos and signatures; a
  campaign signed off and locked, and one PDF report. See
  [docs/campaigns-design.md](docs/campaigns-design.md).
- **Test set-ups** (`feature/test-setups`). A bench documented as its devices from EUT to
  analyzer, each with model, serial number, calibration date, notes and correction, kept in a
  library folder that can be shared, printed as a one-page sheet, and applied to a campaign
  test or a session.
- **Set-up diagrams** (`feature/setup-diagram`). A set-up has a measurement method -- AC or
  DC LISN, RF current probe, antenna, TEM cell, near-field probe or a custom chain -- and is
  drawn and configured as that method's block diagram, each block switched on or off. The
  diagram is on the set-up sheet and in the session report; **File ▸ New session** asks which
  bench the session is on and keeps a copy of it. See [docs/test-setups.md](docs/test-setups.md).
- **Analysis on the bench** (`feature/analysis-tools`). Reference traces from sessions or
  CSV, overlaid in their own colours; trace math (worst case, minimum, average, difference);
  two markers and their delta; re-measuring selected peaks without a new scan; and an editor
  with a live preview for limit lines and correction tables. See
  [docs/analysis-tools.md](docs/analysis-tools.md).
- **One-command Windows build** (`feature/windows-build-script`).
  `scripts\windows\build.ps1` finds the compiler, Qt, CMake and Ninja, builds, deploys the Qt
  libraries and starts PeakEmi.
- Integration only: a re-measured peak is filed under the selected campaign test, a locked
  campaign refuses re-measuring, and the set-up library edits a device's correction table in
  the new editor.

### Fixed

- Images in the campaign report and the set-up sheet no longer run off the right edge of the
  page.
- The session report keeps a section heading on the same page as its image.
- Peak labels and markers are no longer hidden behind the plot legend when references are
  shown.
