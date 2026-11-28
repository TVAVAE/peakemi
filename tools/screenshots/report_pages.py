"""Render pages of the sample PDF reports as images for the README.

The screenshot tool writes the sample reports with --report:

    peakemi_screenshots docs/images --report <folder>/campaign-report.pdf

which also leaves setup-sheet.pdf and session-report.pdf in <folder>. This
script turns the page of each that shows what the report is about into a PNG:

    python tools/screenshots/report_pages.py <folder> docs/images

It needs PyMuPDF (pip install pymupdf).
"""

import sys
from pathlib import Path

import pymupdf

# Report file, a text the wanted page contains, and the image it becomes.
PAGES = [
    ("session-report.pdf", "Test set-up:", "report-session.png"),
    ("setup-sheet.pdf", "Diagram", "report-setup-sheet.png"),
    ("campaign-report.pdf", "Radiated emissions", "report-campaign.png"),
]


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    target.mkdir(parents=True, exist_ok=True)
    for pdf, marker, image in PAGES:
        document = pymupdf.open(source / pdf)
        # The first page with the marker and a picture on it: the one that
        # shows a spectrum or a set-up rather than only text.
        page = next(
            (p for p in document if marker in p.get_text() and p.get_image_info()),
            document[0],
        )
        page.get_pixmap(dpi=96).save(target / image)
        print(f"wrote {target / image} (page {page.number + 1} of {pdf})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
