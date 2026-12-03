// Morph+Chord chord table: 64 unique chords of up to 4 voices (semitone offsets from the played pitch).
// Synthtech's actual table isn't published; this one is 16+ chord qualities x 4 voicings
// (root position, 1st inversion, 2nd inversion, open), de-duplicated, ordered so that in GridXY
// each row of the 8x8 grid holds two chord qualities.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace e352 {

struct Chord { int n; int note[4]; char name[24]; };

struct ChordTable {
    Chord c[64];
    int count = 0;

    ChordTable() {
        struct Q { const char* name; int n; int note[4]; };
        static const Q q[] = {
            { "Maj",   3, {0,4,7,0} },  { "Min",   3, {0,3,7,0} },  { "Sus2",  3, {0,2,7,0} },  { "Sus4",  3, {0,5,7,0} },
            { "Dim",   3, {0,3,6,0} },  { "Aug",   3, {0,4,8,0} },  { "5th",   3, {0,7,12,0} }, { "Oct",   3, {0,12,24,0} },
            { "Maj7",  4, {0,4,7,11} }, { "Min7",  4, {0,3,7,10} }, { "Dom7",  4, {0,4,7,10} }, { "m7b5",  4, {0,3,6,10} },
            { "Dim7",  4, {0,3,6,9} },  { "Maj6",  4, {0,4,7,9} },  { "Min6",  4, {0,3,7,9} },  { "Add9",  4, {0,4,7,14} },
            { "7sus4", 4, {0,5,7,10} }, { "m9",    4, {0,3,7,14} }, { "6/9",   4, {0,4,9,14} }, { "Quart", 4, {0,5,10,15} },
            { "mMaj7", 4, {0,3,7,11} }, { "Maj9",  4, {0,4,11,14} },
        };
        static const char* const vn[4] = { "", " inv1", " inv2", " open" };
        for (const Q& qq : q) {
            for (int v = 0; v < 4 && count < 64; ++v) {
                Chord ch; ch.n = qq.n;
                for (int i = 0; i < 4; ++i) ch.note[i] = qq.note[i];
                if (v == 1 || v == 2) for (int i = 0; i < v; ++i) ch.note[i] += 12;       // inversions
                if (v == 3 && ch.n >= 3) ch.note[1] += 12;                                // open voicing
                std::sort(ch.note, ch.note + ch.n);
                const int base = ch.note[0] >= 12 ? 12 : 0;                               // keep the bass near the played pitch
                for (int i = 0; i < ch.n; ++i) ch.note[i] -= base;
                bool dup = false;
                for (int k = 0; k < count && !dup; ++k)
                    dup = c[k].n == ch.n && std::equal(ch.note, ch.note + ch.n, c[k].note);
                if (dup) continue;
                std::snprintf(ch.name, sizeof ch.name, "%s%s", qq.name, vn[v]);
                c[count++] = ch;
            }
            if (count >= 64) break;
        }
    }
    static const ChordTable& get() { static ChordTable t; return t; }
};

} // namespace e352
