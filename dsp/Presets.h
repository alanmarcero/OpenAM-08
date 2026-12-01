/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (FAKE5), AM-08 changes Alan Marcero */
// The factory data, from the JP-08 backup in patches/.
// The patches use slot names, "1-1" to "8-8", because the names in the files are stale.
#pragma once
#include "Params.h"

namespace am
{
extern const int NFACTORY;
extern const Program *const FACTORY;
extern const PatchPreset *const FACTORY_PRESETS;
extern const Pattern *const FACTORY_PATTERNS;
} // namespace am
