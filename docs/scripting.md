# Scripting interface

PeakEmi can be driven by a script or a test sequencer while it runs: set the limit and span,
start a run, wait for it, and read the verdict and the results.

Switch it on with *Tools ▸ Scripting interface*. It listens on **127.0.0.1, port 5026** -- on
this PC only, since whatever connects can start runs on the bench -- and stays off until it is
switched on. The setting is remembered.

## The protocol

One command a line, in plain text. Every line gets one line back: the answer to a query (a
command ending in `?`), `OK` for a command that was done, or `ERR` and the reason.

| Command | Answer |
|---|---|
| `*IDN?` | `PeakEmi,<version>` |
| `CONNECTED?` | `1` when an analyzer is connected, else `0` |
| `STATE?` | `IDLE`, `RUNNING` or `PAUSED` |
| `LIMITS?` | the built-in limit lines, separated by `;` |
| `LIMIT <name>[;<name>]` | choose one limit line, or a quasi-peak and an average one |
| `LIMIT?` | the limit lines chosen |
| `SPAN <start Hz>,<stop Hz>` | set the span |
| `SPAN?` | `<start Hz>,<stop Hz>` |
| `POSITION <text>` | where the next run is made from: `Horizontal`, `Vertical`, ... |
| `RUN` | start a run; it goes on after `OK` -- poll `STATE?` |
| `ABORT` | abort the run |
| `VERDICT?` | `PASS`, `MARGINAL`, `FAIL`, or `NONE` before there are results |
| `WORST?` | `<margin dB>,<frequency Hz>` of the worst point, or `NONE` |
| `RESULTS?` | the verified points as one line of JSON |
| `SAVE <path>` | save the session there |
| `REPORT <path.pdf>` | write the PDF report |
| `EXCEL <path.xlsx>` | write the Excel workbook |

The analyzer is connected in PeakEmi itself, or by choosing a set-up that keeps its connection.

## An example in Python

```python
import socket
import time

with socket.create_connection(("127.0.0.1", 5026)) as connection:
    lines = connection.makefile("rw", encoding="utf-8", newline="\n")

    def ask(command):
        lines.write(command + "\n")
        lines.flush()
        return lines.readline().strip()

    print(ask("*IDN?"))
    ask("LIMIT CISPR 32 Class B conducted (QP);CISPR 32 Class B conducted (AV)")
    ask("SPAN 150000,30000000")
    ask("POSITION L1")
    print(ask("RUN"))
    while ask("STATE?") != "IDLE":
        time.sleep(1)
    print("verdict:", ask("VERDICT?"), "worst:", ask("WORST?"))
    ask(r"REPORT C:\temp\l1.pdf")
```

## Guided DUT off/on debugging

Run `scripts/windows/compare-dut.ps1` from PowerShell while PeakEmi is open,
connected, idle, and **Tools > Scripting interface** is enabled:

```powershell
.\scripts\windows\compare-dut.ps1 -Sweeps 5 -StartMHz 30 -StopMHz 1000
```

The default range is **30 MHz–1 GHz**. The script prompts for DUT OFF, captures exactly N complete max-hold sweeps, saves
the baseline, prompts for DUT ON, waits 3 seconds, captures the same number of
sweeps, and reports the largest increases. Keep the cell, cables, and operating
mode consistent between captures. The remaining analyzer settings come from PeakEmi.
It saves raw captures, CSV traces, an aligned difference CSV, and a text summary
under a new timestamped folder in Documents/PeakEmi comparisons. Both max holds
are also kept in PeakEmi's Traces panel. This is debug data, not a compliance verdict.
Settings, units, instrument and frequency points must match; otherwise analysis stops.
Do not change settings or operate Live while the script owns the capture.

| Command | Answer |
|---|---|
| `CAPTURE <N>` | Start a fresh max hold of exactly N complete sweeps (1–10000); connected and idle; no limit required. |
| `CAPTURE?` | JSON: state (idle/capturing/complete/error), completed/target sweeps, error; complete results include frequency_hz, levels, unit, instrument and config. |
| `CAPTURE KEEP <label>` | Keep the completed capture as an independent reference. |
| `CAPTURE CSV <path>` | Export a completed capture with PeakEmi's trace metadata. |

Captures freeze the first N completed sweeps and stop Live. Partial sweeps do not
count. An interrupted, invalid, overloaded or changed-settings capture is not
exportable as a completed result. Zoom-follow is temporarily disabled and restored.
Use `ABORT` to cancel. A new capture clears the previous capture result, so save it first.

Later, replace the manual prompts using `-SetDutOff { ... } -SetDutOn { ... }`
script blocks which return after setting the desired DUT power state. No power
supply or relay commands are sent by default. Adjust `-SettleSeconds`,
`-TimeoutSeconds`, `-OutputDirectory`, `-ThresholdDb`, and `-PeakSeparationMHz` as needed.

## UI comparison template and detector verification

On Windows use **Run > DUT off/on comparison…** to select the range, complete
sweeps per state and settling time. It opens the packaged PowerShell template
in an interactive console and enables the local scripting interface. The script
returns its result automatically to **Results > DUT comparison** and saves
**comparison.session.json** beside the raw captures. Existing captures can be
opened with **Run > Open DUT comparison…**, choosing the folder containing
dut-off.json and dut-on.json. The protocol equivalent is
`COMPARISON LOAD <directory>`. Settings, units, instrument, sweep counts and
frequency grids must match before anything is added to the session.

The table separates max-hold off/on levels and relative ΔdB from verified
measurements. It includes spaced increases and absolute DUT-on peaks near
compatible selected limits. Selection count/spacing follow Settings > peak search.
Both raw traces are retained in the session and Traces; the graph initially shows
the DUT-on max hold minus the off reference in dB. Reopening the session restores
the comparison table. A new measurement still requires the DUT to be ON.

Select frequencies in the comparison tab and click **Measure selected peaks**.
PeakEmi uses its existing Phase 2 drift window, verification bandwidth, dwell and
detectors (including extra detectors required by selected limits). Unsupported
verification settings and mismatched measurement/limit units are refused instead
of silently substituting detectors. Results appear in **Verified measurements**,
with separate rows for quasi-peak and average at the same frequency. These are
absolute readings; difference curves and prescan increases are not compliance
verdicts. TEM-cell readings need suitable calibration/corrections and compatible
limits before a regulatory comparison is meaningful. Save the session again after
verification to retain the new detector readings.

## Automatic peak verification

The UI template and command-line script now verify candidate peaks automatically
after the DUT-on capture, with no third operator prompt. The only required physical
steps are DUT OFF and DUT ON. Verification settings are checked before the first
prompt: select supported detectors, bandwidths/dwell and compatible limits first.
The result table is refreshed for this comparison, and the final detector readings
are saved in comparison.session.json and verified-peaks.json. A scan checkpoint
is saved before verification; failed/cancelled verification preserves available
data but is not reported as complete. verification-status.json or
verification-error.txt records the outcome.

- `COMPARISON CHECK`: validate current verification settings without measuring.
- `COMPARISON VERIFY`: replace verified rows with a fresh measurement of all
  candidate frequencies in the comparison table, not just its selected rows.
- `COMPARISON VERIFY?`: JSON state (idle/running/complete/error/skipped),
  completed_points, target_points, detectors and error. Cancellation before all
  detector readings complete is an error; no candidate frequencies is skipped.

For scan-only debugging, uncheck **Automatically measure peaks and save results**
in the template dialog or pass `-SkipPeakVerification` on the command line.
