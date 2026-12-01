/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
#include "Presets.h"
#include "Prm.h"
#include <cstdio>
#include <cstring>
#include <vector>

namespace am
{
namespace
{
const char *const PATCH_TEXT[] = {
#define AM_FACTORY_PATCHES
#include "FactoryData.inc"
#undef AM_FACTORY_PATCHES
};
const char *const PRESET_TEXT[] = {
#define AM_FACTORY_PRESETS
#include "FactoryData.inc"
#undef AM_FACTORY_PRESETS
};
const char *const PATTERN_TEXT[] = {
#define AM_FACTORY_PATTERNS
#include "FactoryData.inc"
#undef AM_FACTORY_PATTERNS
};
static_assert(sizeof PATCH_TEXT / sizeof PATCH_TEXT[0] == 64, "eight banks of eight");
static_assert(sizeof PRESET_TEXT / sizeof PRESET_TEXT[0] == NPRESET, "eight patch presets");
static_assert(sizeof PATTERN_TEXT / sizeof PATTERN_TEXT[0] == NPATTERN, "sixteen patterns");

std::vector<Program> readPatches()
{
    std::vector<Program> all(64);
    for (int i = 0; i < 64; i++) {
        std::snprintf(all[(size_t)i].name, NAME_LEN, "%d-%d", i / 8 + 1, i % 8 + 1);
        patchParse(PATCH_TEXT[i], std::strlen(PATCH_TEXT[i]), all[(size_t)i]);
    }
    return all;
}
std::vector<PatchPreset> readPresets()
{
    std::vector<PatchPreset> all(NPRESET);
    for (int i = 0; i < NPRESET; i++)
        presetParse(PRESET_TEXT[i], std::strlen(PRESET_TEXT[i]), all[(size_t)i]);
    return all;
}
std::vector<Pattern> readPatterns()
{
    std::vector<Pattern> all(NPATTERN);
    for (int i = 0; i < NPATTERN; i++)
        patternParse(PATTERN_TEXT[i], std::strlen(PATTERN_TEXT[i]), all[(size_t)i]);
    return all;
}
const std::vector<Program> PATCHES = readPatches();
const std::vector<PatchPreset> PRESETS = readPresets();
const std::vector<Pattern> PATTERNS = readPatterns();
} // namespace

const int NFACTORY = 64;
const Program *const FACTORY = PATCHES.data();
const PatchPreset *const FACTORY_PRESETS = PRESETS.data();
const Pattern *const FACTORY_PATTERNS = PATTERNS.data();
} // namespace am
