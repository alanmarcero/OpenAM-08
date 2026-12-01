/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
/* AM-08's factory data, the JP-08 backup in patches/: 64 patches in eight banks of eight (listed by slot, "1-1" to
 * "8-8", as the JP-08 shows them: the names the files store are stale), 8 patch presets and 16 sequencer patterns */
#pragma once
#include "Params.h"

namespace am
{
extern const int NFACTORY;
extern const Program *const FACTORY;
extern const PatchPreset *const FACTORY_PRESETS;
extern const Pattern *const FACTORY_PATTERNS;
} // namespace am
