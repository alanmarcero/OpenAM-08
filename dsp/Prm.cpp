/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Alan Marcero (AM-08) */
#include "Prm.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <vector>

namespace am
{
namespace
{
struct Record {
    std::string key, value;
};

/* the records "KEY(VALUE);", CR LF and the key's padding left out */
std::vector<Record> records(const char *text, size_t len)
{
    std::vector<Record> out;
    std::string line;
    for (size_t i = 0; i < len; i++) {
        const char c = text[i];
        if (c != ';') {
            if (c >= 0x20 && c <= 0x7E)
                line += c;
            continue;
        }
        const size_t open = line.find('('), close = line.rfind(')');
        if (open != std::string::npos && close != std::string::npos && close > open) {
            const size_t end = line.find_last_not_of(' ', open == 0 ? 0 : open - 1);
            const std::string key = end == std::string::npos ? std::string() : line.substr(0, end + 1);
            out.push_back({key, line.substr(open + 1, close - open - 1)});
        }
        line.clear();
    }
    return out;
}

/* a number as the JP-08 reads it: '-' and digits only, else nothing */
bool number(const std::string &s, int &v)
{
    const size_t digits = s.find_first_not_of("0123456789", s.size() > 0 && s[0] == '-' ? 1 : 0);
    if (s.empty() || s == "-" || digits != std::string::npos)
        return false;
    v = std::atoi(s.c_str());
    return true;
}

/* the name's characters into a field of n, padded with spaces */
void nameInto(char *field, int n, const std::string &s)
{
    std::memset(field, ' ', (size_t)n);
    std::memcpy(field, s.data(), s.size() < (size_t)n ? s.size() : (size_t)n);
    field[n] = 0;
}

void put(std::string &out, const char *key, int v)
{
    char line[64];
    std::snprintf(line, sizeof line, "%s(%d);\r\n", key, v);
    out += line;
}

const char *const STEP_KEYS[4] = {"SW", "NOTE", "VELOCITY", "GATETIME"};
} // namespace

bool patchParse(const char *text, size_t len, Program &p)
{
    char keepName[NAME_LEN];
    std::memcpy(keepName, p.name, NAME_LEN);
    programInit(p);
    std::memcpy(p.name, keepName, NAME_LEN);
    int found = 0;
    for (const Record &r : records(text, len)) {
        if (r.key == "PATCH_NAME") {
            nameInto(p.stored, STORED_LEN, r.value);
            found++;
            continue;
        }
        for (int q = 0; q < NPATCH; q++) {
            int v;
            if (r.key != PATCH_PARAMS[q].prm || !number(r.value, v))
                continue;
            const bool inRange = v >= PATCH_PARAMS[q].lo && v <= PATCH_PARAMS[q].hi;
            p.p[q] = (int16_t)(inRange ? v : PATCH_PARAMS[q].def);
            found++;
            break;
        }
    }
    return found > 0;
}

std::string patchWrite(const Program &p)
{
    std::string out;
    char key[24];
    for (int q = 0; q < NPATCH; q++) {
        std::snprintf(key, sizeof key, "%-16s", PATCH_PARAMS[q].prm);
        put(out, key, p.p[q]);
    }
    out += "PATCH_NAME(";
    out.append(p.stored, STORED_LEN);
    out += ");";
    return out;
}

bool presetParse(const char *text, size_t len, PatchPreset &p)
{
    presetInit(p);
    struct Field {
        const char *key;
        int *value, hi;
    };
    const Field fields[3] = {{"UPPER", &p.upper, PRESET_NONE}, {"LOWER", &p.lower, PRESET_NONE}, {"KEYMODE", &p.keyMode, NKEYMODE - 1}};
    int found = 0;
    for (const Record &r : records(text, len)) {
        if (r.key == "PATPRE_NAME") {
            nameInto(p.name, PRESET_NAME_LEN, r.value);
            found++;
            continue;
        }
        int v = 0;
        const Field *f = std::find_if(fields, fields + 3, [&r](const Field &x) { return r.key == x.key; });
        if (f == fields + 3 || !number(r.value, v) || v < 0 || v > f->hi)
            continue;
        *f->value = v;
        found++;
    }
    return found > 0;
}

std::string presetWrite(const PatchPreset &p)
{
    std::string out;
    put(out, "UPPER", p.upper);
    put(out, "LOWER", p.lower);
    put(out, "KEYMODE", p.keyMode);
    out += "PATPRE_NAME(";
    out.append(p.name, PRESET_NAME_LEN);
    out += ");";
    return out;
}

bool patternParse(const char *text, size_t len, Pattern &p)
{
    patternInit(p);
    uint8_t *const fields[4] = {p.sw, p.note, p.velocity, p.gate};
    int found = 0;
    for (const Record &r : records(text, len)) {
        int v = 0;
        const bool isNumber = number(r.value, v) && v >= 0 && v <= 255;
        if (r.key == "PTN_NAME") {
            nameInto(p.name, PATTERN_NAME_LEN, r.value);
            found++;
            continue;
        }
        if (!isNumber)
            continue;
        if (r.key == "SCALE" || r.key == "LASTSTEP") {
            (r.key == "SCALE" ? p.scale : p.lastStep) = v;
            found++;
            continue;
        }
        for (int f = 0; f < 4; f++) {
            const size_t keyLen = std::strlen(STEP_KEYS[f]);
            const int step = std::atoi(r.key.c_str() + keyLen) - 1;
            if (r.key.compare(0, keyLen, STEP_KEYS[f]) != 0 || r.key.size() == keyLen || step < 0 || step >= SEQ_STEPS)
                continue;
            fields[f][step] = (uint8_t)v;
            found++;
            break;
        }
    }
    return found > 0;
}

std::string patternWrite(const Pattern &p)
{
    std::string out;
    const uint8_t *const fields[4] = {p.sw, p.note, p.velocity, p.gate};
    char key[24];
    put(out, "SCALE", p.scale);
    put(out, "LASTSTEP", p.lastStep);
    for (int f = 0; f < 4; f++)
        for (int s = 0; s < SEQ_STEPS; s++) {
            std::snprintf(key, sizeof key, "%s%d", STEP_KEYS[f], s + 1);
            put(out, key, fields[f][s]);
        }
    out += "PTN_NAME(";
    out.append(p.name, PATTERN_NAME_LEN);
    out += ");";
    return out;
}
} // namespace am
