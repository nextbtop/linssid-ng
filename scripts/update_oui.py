#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Generate a compact sorted OUI TSV lookup table from IEEE oui.txt or an existing TSV."""

from __future__ import annotations

import argparse
from pathlib import Path
import re
import sys
import urllib.request

IEEE_URL = "https://standards-oui.ieee.org/oui/oui.txt"
IEEE_BASE16_RE = re.compile(r"^([0-9A-Fa-f]{6})\s+\(base 16\)\s+(.+)$")
TSV_RE = re.compile(r"^([0-9A-Fa-f]{6})\t(.+)$")
WS_RE = re.compile(r"\s+")


def normalize_vendor(name: str) -> str:
    return WS_RE.sub(" ", name.replace("\t", " ").replace("\r", " ").replace("\n", " ")).strip()


def parse_entries(text: str) -> dict[str, str]:
    entries: dict[str, str] = {}
    for raw_line in text.splitlines():
        line = raw_line.strip()
        if not line:
            continue
        match = IEEE_BASE16_RE.match(raw_line)
        if match is None:
            match = TSV_RE.match(raw_line)
        if match is None:
            continue
        prefix = match.group(1).upper()
        vendor = normalize_vendor(match.group(2))
        if vendor:
            entries[prefix] = vendor
    return entries


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Build sorted AABBCC<TAB>Vendor table for LinSSID-NG."
    )
    parser.add_argument(
        "--input",
        type=Path,
        default=Path("/usr/share/hwdata/oui.txt"),
        help="Path to IEEE oui.txt or existing TSV (default: /usr/share/hwdata/oui.txt)",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("data/oui.tsv"),
        help="Destination TSV path (default: data/oui.tsv)",
    )
    parser.add_argument(
        "--fetch",
        action="store_true",
        help=f"Download IEEE OUI list directly from {IEEE_URL}",
    )
    args = parser.parse_args()

    if args.fetch:
        req = urllib.request.Request(
            IEEE_URL,
            headers={"User-Agent": "linssid-ng-update-oui/1.0"},
        )
        with urllib.request.urlopen(req, timeout=60) as resp:
            raw_text = resp.read().decode("utf-8", errors="replace")
    else:
        raw_text = args.input.read_text(encoding="utf-8", errors="replace")

    entries = parse_entries(raw_text)
    if not entries:
        print("Error: no valid OUI entries found.", file=sys.stderr)
        return 1

    args.output.parent.mkdir(parents=True, exist_ok=True)
    with args.output.open("w", encoding="utf-8", newline="\n") as out:
        for prefix in sorted(entries.keys()):
            out.write(f"{prefix}\t{entries[prefix]}\n")

    print(f"Wrote {len(entries)} unique OUI entries to {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
