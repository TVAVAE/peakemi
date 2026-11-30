# PeakEmi tasklist

## Next

* **M8** — a notarised macOS release (the disk image, its icon, the bundle layout and
  ad-hoc signing are done; a Developer ID identity and notarisation credentials are not
  something the build can supply for itself), and code signing for the Windows installer and
  zip (the installer itself is done; signing needs a code-signing certificate).

## Later, waiting on something

* **TEM-cell correlation (IEC 61000-4-20, three-orientation method)** -- the field over an
  open-area test site from three scans with the equipment turned to three orthogonal
  orientations in a TEM or GTEM cell. Waiting on the standard's annex: the formulas for the
  total radiated power P0 (with e0y and the cell impedance), E_max over the ground plane and
  g_max for horizontal and vertical polarisation, and their validity limits. Not to be built
  from memory or a reconstructed equation: a wrong constant shifts every result.
* **Conducted immunity** (EN 61000-4-6 with a CDN or a BCI clamp, ISO 11452-4) and **immunity
  with a tracking generator in a TEM cell** -- waiting on a signal generator or tracking
  generator and an amplifier on the bench, and a driver for them.
* **More analyzers** (R&S FPC and FPH, OWON, BK Precision, Teledyne LeCroy) -- waiting on each
  one's programming manual, so a driver sends the commands the instrument expects.
* **Real-time mode** and **RF coverage mapping with GPS** -- only when an analyzer or a use
  needs them; the FSL has no real-time mode.
* **Live: the sweep line moving** -- redraw a segment several times a second while the analyzer
  sweeps it, as its own screen does, behind a setting that is on by default. Waiting on a test
  on the FSL: does it answer `:TRACe:DATA?` mid-sweep (after `:INITiate` without `*OPC?`) with
  the trace as it stands? The probe is to read it every 0.4 s through one 6 s sweep and see the
  newest point move left to right. If it refuses, the setting stays off for that analyzer.
* **Dutch interface** -- PeakEmi and its report in Dutch as well as English, chosen in the settings; a few hundred texts to translate and read through. Chosen, then put off for later.
