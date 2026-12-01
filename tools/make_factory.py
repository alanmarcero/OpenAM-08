#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Alan Marcero (AM-08)
# Writes the JP-08 backup in patches/ into dsp/FactoryData.inc, as text.
# The plugin reads it with the import parsers, so the factory data always matches an imported file.
#     python3 tools/make_factory.py
import pathlib

root = pathlib.Path(__file__).resolve().parent.parent
kinds = [("PATCHES", "JP08_PATCH%d.PRM", 64), ("PRESETS", "JP08_PATPRE%d.PRM", 8), ("PATTERNS", "BQ_PTN%d.PRM", 16)]


def c_string(data):
    text = data.decode("ascii")
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"').replace("\r", "\\r").replace("\n", "\\n") + '"'


lines = ["/* made by tools/make_factory.py from patches/: do not edit */"]
for name, pattern, count in kinds:
    lines.append("#ifdef AM_FACTORY_%s" % name)
    lines += [c_string((root / "patches" / (pattern % n)).read_bytes()) + "," for n in range(1, count + 1)]
    lines.append("#endif")
(root / "dsp" / "FactoryData.inc").write_text("\n".join(lines) + "\n")
print("64 patches, 8 presets, 16 patterns")
