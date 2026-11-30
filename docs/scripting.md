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
