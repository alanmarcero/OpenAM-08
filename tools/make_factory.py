#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Copyright (C) 2026 Alan Marcero (AM-08)
# The factory data: the JP-08 backup in patches/ into dsp/FactoryData.inc. The 64 patches (JP08_PATCH1-64.PRM, listed
# by slot as the JP-08 shows them, "1-1" to "8-8"), the 8 patch presets (JP08_PATPRE1-8.PRM) and the 16 sequencer
# patterns (BQ_PTN1-16.PRM). The files go in as text and are read with the same parsers as an import, so the factory
# data and an imported file can never disagree.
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
