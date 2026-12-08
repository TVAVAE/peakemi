# Analysis tools

What you need on the bench between runs: comparing a measurement with an earlier one,
reading levels off the display, checking one peak again after a change, and writing a
limit line or a correction table without leaving the application.

![Measurement against a reference kept before a fix, with markers and their notes in the Markers tab](images/analysis.png)

## Reference traces

The **Traces** dock (tabbed next to the results; **View → Traces** brings it back) lists
the reference traces drawn under the measurement. Each has its own colour and legend entry,
and its tick box shows or hides it.

* **Keep current** keeps the measurement on screen as a reference. Keep one before a fix,
  apply the ferrite or the shield, run again, and both are on the display.
* **Keep max hold** keeps a separate copy of the accumulated maximum, while Live is running
  or after it stops. **Reset max hold** clears the accumulation without changing references
  or stopping Live. For an off/on comparison, enable **Max hold**, scan with the device off,
  click **Keep max hold**, then **Reset max hold** before turning the device on. Its new
  maximum is drawn against the saved off reference; **Keep max hold** can keep that too.
  These buttons become available after a complete max-hold sweep; minimum and average
  traces are not offered as max hold.
* **Load…** reads a PeakEmi session (its last trace) or a trace CSV, including the files
  **Export CSV…** writes. Several files can be loaded at once.
* **Math…** combines two traces into a new reference:

  | Operation            | Result at each frequency      | Typical use                        |
  |----------------------|-------------------------------|------------------------------------|
  | Worst case (maximum) | the higher of A and B         | L and N, or two antenna heights     |
  | Minimum              | the lower of A and B          | the floor common to two runs       |
  | Average              | (A + B) / 2 in dB             | smoothing two repeated scans       |
  | Difference A − B     | A − B in dB                   | how much a fix bought, per frequency |

  The result is computed on A's frequency points, with B interpolated between its own.
  Where B has no data the result has none either. Traces in different units are not
  combined.
* **Export CSV…** writes the selected reference in the same format as a measured trace.
* **Rename…**: double-click a reference, press F2, or right-click it, to give it a name that
  says what it is -- "DUT off", "With ferrite", "Shield closed". The name is used in the
  list, the legend and the CSV export. An empty name is refused.
* **Remove**, or the Delete key in the list, takes the selected references away.
* **Live − this reference** shows Live as its difference to the selected reference, sweep by
  sweep: above the dashed 0 dB line the spectrum is louder than the reference, below it
  quieter. Keep a reference before a fix, switch this on, and the effect of each change shows
  as it is made. The reference is marked (Δ) in the list. Meanwhile the limit lines and the
  other references are hidden -- a difference has no limit -- and the probe tone and the
  intermittent catcher go on with the measured levels. Click the button again, or remove that
  reference, for Live as measured.

A reference added to the display rescales it so the new trace and its legend entry fit.

Sessions and trace CSVs can also be dragged from the file manager onto the panel: each
becomes a reference, as with **Load…**. Dropped anywhere else in the window, a trace CSV
becomes a reference, and a session file asks what to do with what is on screen:

* **Add to this view** keeps the session on screen and draws the dropped session's measurement
  (named after its file) and its references (with the file's name after theirs) over it, as
  references to compare.
* **Open** puts the dropped session in place of this one, asking first about unsaved changes.
  With several dropped, the first is opened and the others are added to it.

With nothing on screen the session simply opens; while a run or Live is going it is added.

Right-click a reference for **Rename…**, **Export CSV…**, **Live − this reference** and
**Remove**.

### Saved with the session

**File → Save** writes every reference into the session file with its name, source, colour
and tick, next to the measured traces and results, and **File → Open** brings them back as
they were. A Live max hold or Live trace that is still on the graph when you save is kept
as a reference first -- named after it, with the time -- so the file holds everything that
was on screen. Adding, renaming, hiding or removing a reference marks the session unsaved
(\* in the title), so closing asks before anything is lost.

### Trace CSV

One `frequency,amplitude` pair per line, frequency in hertz, ascending, comma separated.
Lines starting with `#` are metadata; `# trace:`, `# unit:`, `# detector:` and
`# corrections_applied:` are read. A header row such as `frequency_hz,amplitude_dBuV` is
skipped and also gives the unit when no `# unit:` line does. Without either, the unit is
dBµV.

```csv
# trace: Before ferrite
# unit: dBuV/m
frequency_hz,amplitude_dBuV/m
30000000,24.1
30121250,23.8
```

## Zooming

| To | Do |
|---|---|
| Zoom into a region | Drag a box over it: the box fills the display, frequency and level |
| Zoom in or out in frequency | Mouse wheel, or + and - |
| Zoom in or out in level | Ctrl + mouse wheel |
| Move along the band | Shift + drag, the middle mouse button, or the arrow keys |
| See all of it again | Double-click, Home, or **Auto scale plot** |

A drag shorter than a few pixels is a click, and Esc drops a box being drawn.

## Markers

Right-click the display near a peak:

* **Marker 1 / Marker 2 on this peak** puts a marker on the highest point of the
  measurement within a few pixels of the click, so it lands on the peak rather than its
  slope.
* **Add a marker on this peak** adds the next free one, up to six.
* **Remove marker N** removes the one under the mouse, **Colour of marker N…** chooses its
  colour; **Clear markers** removes them all.

A marker can be dragged along the trace. The markers' frequency and level, and with two markers
their difference in frequency and in level, are shown in a strip under the settings bar, where
they never cover the trace. Markers stay where they are when a new sweep arrives and read the new
level.

### The Markers tab

The **Markers** tab, next to Results, lists every marker with its frequency, level, the
difference to M1 and the margin to the strictest limit line there (red when over). Type a
frequency to move a marker there, or a note to say what it is -- *clock harmonic*, *gone with
the ferrite*.

* **Add at the next peak** (M) puts a new marker on the highest peak in view that has none.
* **Mark the highest peaks** (Shift+M) puts M1–M6 on the six highest peaks in view.
* **Peak**, **Next**, **◀** and **▶** move the marker selected in the table, as the keys below do.
* **Remove** (Delete) and **Clear** take them away.
* **Colour…**, or a double-click on a marker's name, chooses the colour it is drawn in; so
  does **Colour of marker N…** when right-clicking it on the graph. A marker keeps its colour
  as it moves, and the colour is saved with the session and shown in the report's table.
* **On trace**, or a double-click on a marker's trace, puts the selected marker on a trace
  measured before -- a reference, the max hold before a fix, a session added to the view --
  instead of the measurement. It stays at its frequency and reads that trace from then on; the
  peak keys search that trace too.

### Markers on an earlier trace

A marker is not tied to the live trace. **New markers go on**, above the table in the Markers
tab, says which trace **Add at the next peak**, **Mark the highest peaks** and the peak keys put
a new marker on: the measurement, or any reference shown, each in its colour. The graph's legend
marks that trace with a diamond. A session of references alone -- kept to compare power supplies,
say -- has no measurement, so its first reference shown is taken until another is chosen.

On the graph, right-click near a reference for **Add a marker on this peak of …**, or choose the
trace from **Add a marker on**; right-click a marker for **Marker N on trace**, to move it to
another trace or back to the measurement. The Trace column
of the Markers tab says which trace each one reads, and the readout above the graph names the
trace after the marker: *M2 (Before fix)*. A marker whose reference is hidden or removed reads
nothing until it is shown again. The trace is saved with the session, and the report's Markers
table has a Trace column.

In Live the levels and margins follow every sweep. The markers and their notes are saved with
the session, and the report lists them in a **Markers** table under the spectrum.

### Marker keys

The *Markers* menu works the way an analyzer's marker keys do, on the trace the marker reads
-- the measurement, unless it was put on an earlier one -- and on the marker selected in the Markers tab (marker 1 until another is chosen):
**Peak search** (P) puts it on the highest peak, **Next peak** (N) on the next lower one,
**Next peak left** and **right** (Ctrl+Left, Ctrl+Right) on the nearest peak either side, and
**Marker 2 to peak** (Shift+P) puts the second marker on the highest. A peak counts when it stands
3 dB above the lowest point between it and a higher one, so the noise's ripple is skipped.

### Display and frequency lines

Right-click the graph for **Display line at …** or **Frequency line at … MHz**: a line
across the graph at that level -- an internal limit 6 dB under the standard's, say -- or at that
frequency -- a clock at 48 MHz. Drag a line to move it; its right-click menu has **Name this
line…** and **Remove this line**, and Delete with the pointer on it removes it too. The lines are
saved with the session and drawn on the report's spectrum.

### Radio bands

*View ▸ Radio bands* (Ctrl+B) shades the bands where transmitters are -- LW, MW and short-wave
broadcast, FM, DAB, DVB-T, the mobile bands from TETRA and GSM to LTE and 5G, the 2 m amateur
band, the airband, and the ISM and short-range bands from 13.56 MHz to 5 GHz -- each named where
there is room and in the cursor readout. A peak inside a band on an unshielded bench is likely
someone else's. The edges are the European allocations; elsewhere some differ.

### Harmonics

**Harmonics of … MHz** in the same menu draws a dashed line at the peak (*f*) and at 2f, 3f, …
up to the end of the view, numbered at the top. A clock or a switching regulator shows as a
comb of peaks on those lines; a peak between them comes from somewhere else. **Clear
harmonics** takes them away.

### Labels

**Add a label here…** in the same menu writes a note on the graph -- "fan on", "DC-DC, 2nd
harmonic" -- pinned to the frequency and level clicked. Drag a label to move it; right-click it
for **Edit label…** and **Remove label**. Labels are saved with the session and printed on the
report's spectrum.

## Live mode

**Live** in the top bar, or F7, sweeps the span again and again until it is pressed again.
There is no peak selection and no Phase 2: it is for watching an emission change while a
near-field probe is moved over the board, a ferrite is clipped on or a cable is rerouted.

**Fast preview** (*Run ▸ Live options*, on unless switched off) sweeps each band with the
coarsest standard bandwidth that takes it in one sweep -- never finer than CISPR 16 asks --
with the peak detector and the analyzer's own sweep time: 30 MHz to 1 GHz is one sweep at 1 MHz
instead of nine at 120 kHz, so a change on the bench shows in seconds. The wider bandwidth reads
broadband noise higher than a scan does. Zoomed in, the bandwidth gets finer by itself. With
Fast preview off, Live uses the run settings and their sweep segments as a run does. A scan
always measures with the full settings.

The **Trace mode** button beside Live (also *Run ▸ Trace mode*) says what the live trace shows:
**Max hold**, the highest level of every sweep; **Min hold**, the lowest -- what is always
there; **Average**, the running average of the last 10 sweeps for a steadier trace; or each
sweep as it comes. One at a time.

**Keep current** captures the latest sweep while Live runs; **Keep max hold** captures the
accumulated maximum. Use **Reset max hold** to start a fresh accumulation for the next condition.

The sweeps themselves are not filed as a measurement. What is kept with the session from Live is
what you keep: references, snapshots with a comment (F9, see below), caught emissions, and the
markers. Saving while the Live trace or its max hold is still on the graph keeps it as a
reference first, so nothing on screen is lost.

An overload in Live shows a bar over the graph with *Reference level +10 dB* and *Attenuation
+10 dB*; the new setting is used from the next sweep.

### Following the zoom

A wide span takes a while: on an R&S FSL, 30 MHz to 1 GHz is nine segments of about 4.5 s each.
With **Run ▸ Live options ▸ Live follows the zoom** on (it is, unless switched off), zooming in on the graph
retunes the analyzer to the span in view, once the zooming has paused: the segment under way
is finished, and the next sweep is of the zoomed span only -- often one segment, a few seconds.
A blue banner over the graph says so, with the span swept and its segments, and **Sweep the
whole span** to go back. Zooming out to most of the span does the same. Max hold, Min hold and
Average start again on a new span.

While a sweep of several segments comes in, each segment is drawn as it arrives, over the
previous sweep in a faint line.

### Catching intermittent emissions

An emission that comes and goes -- a relay, a radio burst, a motor starting -- is easily missed
between two glances at the screen. With *Run ▸ Live options ▸ Catch intermittent emissions* on, Live learns
each frequency's usual level and how much it usually wobbles from the first sweeps, and then
keeps every sweep in which something

- goes over the limit where it is usually under it, or
- rises at least 6 dB above its usual level, and five times its usual wobble, so noise does
  not count.

Each catch is logged with its time, frequency, level, margin and rise, with a beep, and the
status bar counts them; *Run ▸ Live options ▸ Caught emissions…* lists them, and **Keep as a reference** puts a
caught sweep on the graph beside the live one. A level that stays up becomes the usual after a
while, and one that is over the limit all along is a failure to fix, not a catch. The catches
are kept with the session and listed in the report.

### Observations with a comment

**Snapshot with a comment…** (F9, also on the toolbar) keeps what the graph shows at that
moment -- the sweep, the markers with their levels, and the graph as a picture -- and asks for a
word on what was going on: *cable moved to the left*, *ferrite on*, *fan off*. The sweep and the
picture are taken at the key press; Live goes on while the comment is typed. Cancel keeps nothing.

*Run ▸ Live options ▸ Live observations…* lists them: type over a comment to change it,
**Keep as a reference** puts that moment's sweep on the graph beside the live one, and **Remove**
drops one. They are saved with the session.

The report shows each observation under **Live observations** with its time, comment, markers
(level and margin to the limit) and graph. A **Timeline** follows when there are two or more
observations, fixes or catches: everything with a time -- observations, fixes tried, catches,
scans, analyzer screens and the bench check -- in the order it happened.

### Live view on a tablet

*Tools ▸ Live view on a tablet* shares the spectrum as a web page on the lab network, for a
tablet or phone propped up beside the equipment while the PC stays at the analyzer. The status
bar shows the address -- `http://<this PC>:8765/` -- to open in the tablet's browser. The page
shows the graph of the PeakEmi window as it is on screen: the measurement or Live, max hold,
the references with their names and colours, maths results, limit lines, markers, labels and
the legend, zoomed as the window is zoomed. It is drawn for the tablet's own screen size and
resolution, refreshed every second, and says how old the last sweep is. It is read-only: nothing on the page can change the run or
the analyzer, and PeakEmi answers nothing but the page and its data. It stays off until switched
on, and off again at the next start. The first time, Windows asks whether PeakEmi may use the
network: allow it for private networks.

### Probe tone

*Run ▸ Live options ▸ Probe tone* (F8) makes Live audible: a tone whose pitch rises with the highest level on
the graph, from 220 Hz to 1760 Hz over the levels heard since the tone started. Move a
near-field probe over the board and listen; the tone climbs as the probe nears the source.
Zoom in on the emission being chased so that only it sets the pitch -- with *Live follows the
zoom* the sweeps get shorter too, and the tone answers faster. It sounds only while Live runs,
and needs a PeakEmi built with Qt Multimedia, as the released ones are.

### Waterfall

The **Waterfall** tab in the strip under the spectrum draws each live sweep as a row, the newest
at the top, coloured from the quietest level seen (dark blue) to the loudest (red). An emission
that is always there is a straight vertical line; one that comes and goes -- a burst every few
seconds, a regulator that only switches under load -- is a broken one, where a max-hold would
show only its peak. Hover over it for the frequency, level and how long ago. It keeps the last
400 sweeps and starts again with a new live run or another span.

## Overload warning

Every sweep is checked against its reference level. One that reaches it -- within half a dB --
is reported once a run: in the log, in the status bar, and as a red **OVLD** in the corner of the
plot, and the warning is kept with the session and printed in its report. A reading there may be
clipped, and a signal that strong may be more than the analyzer's input should take: raise the
reference level or the attenuation, or put an attenuator or limiter in front. With *Stop when a
sweep reaches the reference level* in Run settings, the run stops instead of going on.

## Bench check

*Run ▸ Bench ▸ Bench check…* checks the bench before measuring with a reference source -- a comb
generator connected in place of the equipment under test -- measured with the chosen set-up's
settings. The first time, the measurement becomes the set-up's reference, taken when the bench
is known to be right. After that, each line of the reference -- the strongest 100 that stand
6 dB above the trace around them -- is read again and held against it within 2 dB. PeakEmi says
whether the bench reads as it did, and where it is furthest off: a cable, attenuator or LISN gone
bad, or a setting changed, shows there. *New reference* in the same dialog measures it again.
The check is kept with the session and named in its report.

## Noise floor check

*Run ▸ Bench ▸ Noise floor check…* scans the span with the bench's own noise: the analyzer input
terminated with 50 Ω, or the bench as it measures with the equipment under test switched off
and unpowered. The scan is corrected with the set-up's antenna factor, LISN and cables, held
against the chosen limits, and drawn on the graph. PeakEmi says how far under the limit the
floor stays at worst and lists the bands where it comes within 6 dB: there a reading near the
limit is as much the analyzer's noise as the equipment's emission, and a pass says little.
Lowering the attenuation, switching the preamplifier on or narrowing the bandwidth in those
bands helps. The floor is kept with the session and named in its report.

## Before and after a fix

*File ▸ Compare ▸ Compare with an earlier session…* opens a session saved before the change and matches
each of its verified points with this run's: the same detector, within two resolution
bandwidths, so a peak that drifted a little is still the same peak. The table shows both
levels, the change in dB -- green where it went down, red where it went up -- and the margin and
verdict now. Peaks that are new, or gone, are listed on their own. The earlier points are kept
with the session, and the comparison is printed in its report as the record that the fix
worked. *Show the comparison* opens it again; *Stop comparing* removes it.

## The analyzer's own screen

*Analyzer ▸ Analyzer screenshot* asks the connected analyzer for its screen -- with its own markers,
settings and readouts -- shows it beside the spectrum, keeps it with the session and prints it
in the report. The R&S FSL makes a PNG hardcopy to a file in its user folder, which PeakEmi reads
back and deletes; this is written from the FSL operating manual and still to be tried on an
instrument. The simulated analyzer returns a small made-up screen; other analyzers say they
cannot yet.

## Known emissions

An emission found once need not be worked out again. Select its point in the results and press
**Name…**: give it a name, and choose whether it is that emission alone or a fundamental with
all its harmonics -- when the clock finder sees the point in a family, the dialog suggests the
family's fundamental. From then on every run names the points that are that emission in the
results' *Known as* column, and the report lists them under *Known emissions*; the name is
kept with each point, so a report says what was known when it was measured.

A peak counts as the emission within the run's frequency step (or the tolerance set for it in
*Tools ▸ Known emissions…*); a harmonic also within a clock's 100 ppm, up to the 100th harmonic,
never so wide that two harmonics overlap. The list is kept in `known-emissions.json` beside the
set-up library, so a team that shares that folder shares the names.

## How long a run will take

Next to **Start** stands how long the run would take with the settings as they are, worked out
again a moment after they change. With an analyzer connected and idle, PeakEmi sets each scan
segment up on it and asks the analyzer its sweep time -- with the CISPR filters an R&S FSL needs
seconds for what a Gaussian filter sweeps in milliseconds -- and adds the transfers and, for
Phase 2, the most peaks it may verify, each with every detector, at the dwell time. Without
one it uses a rule of thumb and says it is rough. The tooltip gives the scan and the
verification apart.

## Fix journal

*Run ▸ Fix journal…* keeps what was tried to make the equipment pass. Before the run that
measures a fix, **Log a fix…**: what it is, a note on how it was done, and a photo if one helps
the next person do it again. The worst margin of the measurement on screen is kept as its
*before*; the next run, or a re-measure of the peaks, fills in the *after*, and the log says how
many dB it gained. Fixes logged together, before the same run, share its result. The journal is
kept with the session -- and with the campaign test it belongs to -- and the report has a
*Fixes tried* table, green where a fix gained, red where it lost, with each fix's note and photo
under it.

## Finding the culprit clock

Most of the peaks of a failing scan come from a few sources -- a crystal, a clock line, a
switching converter -- each at many harmonics of its fundamental. *Tools ▸ Find the culprit
clock…* sorts the verified points and flagged peaks into such families: three or more peaks
that are harmonics of one fundamental, the most convincing first. Each row gives the
fundamental, how many of its harmonics between the first and the last are there, how many of
those fail or are marginal, and which harmonics they are; **Mark on the graph** draws the
family's harmonics as dashed lines. After every run, the log says so when the biggest family
holds two or more failing or marginal peaks.

The fundamental is fitted to all the family's peaks, so it is closer than any one of them. A
peak that is a harmonic of two clocks -- 100 MHz of both 25 and 33.33 MHz -- goes to the family
found first. Products of two clocks mixing are not looked for.

## Cable loss with the tracking generator

*Run ▸ Bench ▸ Measure a cable or attenuator…* measures a part of the chain with the analyzer's
tracking generator. Connect the generator output straight to the RF input -- with the adapters
the part will need -- and **Measure the through**; then put the part in between and **Measure
with the part**. The difference is what the part loses, averaged over log-spaced frequencies so
the sweep's noise does not end up in the table. It is shown as a curve, and becomes a correction
table of the kind chosen -- cable loss, attenuator or other -- to **Save as a file** or **Put on
the set-up's device**, which corrects every run on that set-up from then on. The analyzer's
reference level is set 10 dB above the generator's level for the sweeps.

On the R&S FSL this needs a model with the generator (.13, .16 or .28); the commands are from
the operating manual and still to be tried on an instrument.

## Near-field map

*Tools ▸ Near-field map…* maps where a board radiates. Load a photo of it, taken from straight
above, and set the band to the emission being chased (or the whole span). Start Live (F7), hold
the near-field probe over a spot for a sweep or two, and click that spot on the photo: the
highest level read in the band since the last spot is kept there. Spot by spot, the photo fills
with a colour map interpolated between them -- dark blue for the quietest, red for the loudest --
with each spot's level and a scale beside it. **Undo last spot** and **Clear spots** start
again. The map is kept with the session and printed in its report.

## Scripting

*Tools ▸ Scripting interface* lets a script or test sequencer drive PeakEmi; see
[scripting](scripting.md).

## Run history

*File ▸ Run history…* (Ctrl+H) reads every saved run: the autosaves, where every run is kept,
the folders sessions have been saved in, and folders added with **Add folder…**. It shows one
equipment under test at a time -- the one measured last first, or all of them -- with each run's
date, position, limits, verified points, worst margin and where, and verdict, newest at the top.
Above the table a chart draws the worst margin run by run against the limit at 0 dB, so a design
getting better, or worse, from one revision to the next shows at a glance. Double-click a run, or
**Open**, to open it.

## Excel export

*File ▸ Export ▸ Excel workbook…* writes the session as an .xlsx workbook: **Summary** (the equipment,
the limits, the verdict and worst margin, the uncertainty, the bench check, the warnings and the
pre-compliance notice), **Results** (every verified point with its level, limit, margin,
detector, verdict, ambient mark, position, bandwidth and dwell), **Compared** when the session is
compared with an earlier one, and **Trace** with the last scan. Numbers are numbers, so they sort,
filter and chart in Excel.

## Worst case of positions

For radiated tests measured in several positions -- antenna horizontal and vertical, the table
turned -- set *Run ▸ Position* before each run. Every verified point then carries where it was
measured, in the results table and the report. *File ▸ Compare ▸ Worst case of sessions…* takes several
saved sessions, and the one on screen, and keeps per frequency and detector the point with the
smallest margin, with its position, and the maximum of their traces, as one session to judge and
report.

## Measurement uncertainty

*Lab uncertainty (k = 2)* in Run settings takes your bench's expanded measurement uncertainty.
CISPR 16-4-2 gives U_cispr, what a measurement may have: 3.8 dB conducted from 9 to 150 kHz and
3.4 dB from 150 kHz to 30 MHz (mains port), 6.3 dB radiated from 30 MHz to 1 GHz, 5.2 dB from 1 to
6 GHz and 5.5 dB from 6 to 18 GHz. Where yours is no larger, readings are judged as measured.
Where it is larger, every verified point is judged raised by the difference: its margin and
verdict include it, its level stays as measured, and the report says so. Check the values
against the edition of CISPR 16-4-2 you test to.

## Ambient scan

*Run ▸ Bench ▸ Ambient scan…* scans the span with the equipment under test switched off. The scan is
drawn in grey under the measurement and kept with the session. Every verified point the ambient
comes within 6 dB of -- at that frequency, within the point's bandwidth -- is marked
"ambient" in the results table and the report: with the two that close, the equipment's
emission cannot be told from the broadcast, mobile or other signal already there. The verdict
stays as measured; whether to exclude such a point is the operator's call, with a reason.

In a campaign, the button of the same name files the ambient under the selected test, and the
test's points are compared with it whenever the test is shown. *Run ▸ Bench ▸ Clear ambient* removes
it from the session.

## EMC calculator

*Tools ▸ EMC calculator* stays open beside the spectrum:

* **Level**: a value in dBm, dBµV, dBµA, W, mW, V, mV or µV, and what it is in all of them,
  across 50 Ω or any other impedance. 0 dBm into 50 Ω is 107 dBµV.
* **Measurement distance**: a field strength or a limit at another distance, falling off at
  20 dB a decade as CISPR takes it in the far field. A 10 m limit is 10.5 dB higher at 3 m.
* **Cable current to field strength**: the field a cable's common-mode current may radiate
  at a distance, the cable taken as a short dipole seen broadside:
  E = 1.257·10⁻⁶ · f · I · L / d (V/m, with f in Hz, I in A, L and d in m). A cable longer than
  half a wavelength radiates no more than one of half a wavelength, and is counted as that;
  over a ground plane the reflection adds up to 6 dB. **Current → field…** in the traces panel
  does the same for a whole current-probe trace in dBµA and keeps the result as a reference
  trace in dBµV/m, to see how close a cable comes to a radiated limit before the radiated test.
  It is an estimate for finding the cable that matters, not a radiated measurement.
* **Antenna or current probe**: an analyzer reading in dBµV with the antenna factor and the
  cable loss as a field strength in dBµV/m, and with a probe's transfer impedance in dBΩ as a
  current in dBµA.

## Quasi-peak and average in one run

When the chosen limits include an average limit beside a quasi-peak one -- *CISPR 32 Class B
conducted (QP + AV)* in the top bar, or both ticked in Run settings -- every flagged peak is
measured with both detectors. Each reading is judged only against the limit for its detector,
so a quasi-peak value is never failed against the lower average limit. The results table lists
both, with their detector.

## Sweep segments

Run settings, *Sweep segments*: bands of the scan with settings of their own, one row each --
start and stop in MHz, resolution bandwidth in kHz, sweep time in ms, attenuation in dB,
preamplifier and scan detector. An empty cell keeps the default: the CISPR 16 bandwidth of
the band, the instrument's sweep time, the run's attenuation. The scan steps through the bands
in order; a part of the span no band covers is scanned with the settings above the table. A
flagged peak is verified with the bandwidth, attenuation and preamplifier of its band.

**CISPR bands** fills the table with bands A to D over the span, each at its own bandwidth.

The **Before** and **After** columns take a command each: sent when the run enters and leaves
the band, to switch a relay to its antenna, attenuator or LISN line. Phase 2 sends them too
when it verifies a peak in a band other than the one switched on, so a peak is measured with the
relays it was scanned with, and the last band is left before the run's end commands. Where the
commands go is set under *Commands around the run*: over the instrument's connection, or to a
serial port or a TCP socket of their own, with its baud rate or port and line ending.

## Re-measuring peaks

To check one peak again after a change, without a new scan:

* select one or more rows in the results table and press **Re-measure selected**, or
* right-click the peak on the display and choose **Measure the peak at … MHz now**.

The selected frequencies are measured with the verification detector, dwell and bandwidth
of the current run configuration. Phase 1 is skipped. Each new point replaces the stored
point within half a verification span of it (within 10 kHz in zero span); a frequency with
no stored point is added. The verdict, margin and report follow the new values.

Re-measuring needs a connected instrument and no run in progress.

## Limit lines and correction tables

The run configuration has **New…** and **Edit…** next to **Import…** for limit lines and
correction tables; double-clicking a row also edits it.

![The limit line editor](images/limit-editor.png)

The editor is a table of points with a live preview. A limit line point takes a frequency in
MHz, a level, and how the line continues to the next point: log-frequency (the CISPR
interpolation), linear, or a step. A correction table point takes a frequency and a value in
dB. **Sort** orders the points by frequency; the editor refuses to close while the points
cannot be used, and says why.

**Use in run** puts the result in the run configuration. **Save as…** writes it as CSV or
JSON in the format **Import…** reads (see [`resources/`](../resources)), to keep it or share
it.

Editing a built-in limit line makes an edited copy, named "(edited)", and unticks the
original: the catalogue entry itself does not change.
