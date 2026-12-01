/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (AM-08) */
/* The JP-08's backup files (.PRM). Text records "NAME(value);", CR LF between them, none after the last:
 *   JP08_PATCH<n>.PRM    the 43 values, each name padded to 16 columns ("LFO RATE        (46);"), then
 *                        PATCH_NAME(<16 characters>)
 *   JP08_PATPRE<n>.PRM   UPPER, LOWER (patch numbers, 64 none), KEYMODE, PATPRE_NAME(<32 characters>)
 *   BQ_PTN<n>.PRM        SCALE, LASTSTEP, SW1-16, NOTE1-16, VELOCITY1-16, GATETIME1-16, PTN_NAME(<32 characters>)
 * Read as the JP-08 reads them: a record it does not know is left out, a missing one or a value out of range gets the
 * default. Written in the JP-08's own order and layout, so a file read and written comes out byte for byte. */
#pragma once
#include "Params.h"
#include <cstddef>
#include <string>

namespace am
{
/* false: not one record of that kind of file in it (the name it is listed under is left as it was) */
bool patchParse(const char *text, size_t len, Program &p);
std::string patchWrite(const Program &p);
bool presetParse(const char *text, size_t len, PatchPreset &p);
std::string presetWrite(const PatchPreset &p);
bool patternParse(const char *text, size_t len, Pattern &p);
std::string patternWrite(const Pattern &p);
} // namespace am
