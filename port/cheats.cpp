/*
 * Ryu ga Gotoku Kenzan! cheats for the port's in-game menu (F2 -> Cheats).
 *
 * The cheats are CptPakundo's, from KenzanPatches (https://github.com/CptPakundo/KenzanPatches,
 * MIT): the RPCS3 patch file's "Gameplay cheats" entries. RPCS3 writes them into the game's code;
 * this port runs the code from a static lift, so the lift carries them instead, each behind a
 * switch (g_ppu_patch, include/ps3emu/ppu_hooks.h):
 *   tools/cheats/gen_cheats.py      the patch file -> tools/cheats/patches_<lang>.txt (the lift's
 *                                   PPU_PATCH_FILE) + tools/cheats/cheats_table.inc (this table)
 *   engine/tools/ppu_fastpath.py    a word -> its alternatives; a code cave -> its words in the
 *                                   function, behind the switch
 * Off = slot 0 = the game's own code. Without a cheats lift every cheat shows "needs the cheats
 * build" and nothing changes.
 *
 * A cheat with no value is a switch; one value, a choice whose first entry is Off; more values,
 * a switch and a choice per value. Values that RPCS3 lists for an entry are the choices.
 *
 * Tests: PS3_CHEATS="id=value,..." at start (ps3_cheats_env).
 */
#include "ps3emu/ps3_cheats.h"
#include "ps3emu/ppu_hooks.h"

#include <stdio.h>
#include <string.h>

namespace {

struct kz_cfg {
    const char* id;
    const char* name;
    int slot;
    int n;
    const char* const* choices;
    int def;
};
struct kz_cheat {
    const char* id;
    const char* group;
    const char* name;
    const char* help;
    int on_slot;
    int ncfg;
    const kz_cfg* cfg;
};

#include "../tools/cheats/cheats_table.inc"

constexpr int N = (int)(sizeof kz_cheats / sizeof kz_cheats[0]);
constexpr int MAX_CFG = 4;

/* one menu row: the cheat's switch (or its only choice) and the rows of its values */
ps3_cheat s_main[N];
ps3_cheat s_vals[N][MAX_CFG];
const char* s_off_choices[N][16];   /* "Off" + the value's choices, for a one-value cheat */
char s_names[N][MAX_CFG][96];

/* The slots from the rows' values: off = every slot 0 (the game's own code). */
int apply_cheat(int i)
{
    const kz_cheat& c = kz_cheats[i];
    int on;
    if (c.ncfg == 1) {
        const int k = (int)s_main[i].value;   /* 0 = Off, k = the value's choice k - 1 */
        on = k > 0;
        ppu_patch_set(c.cfg[0].slot, on ? k : 0);
    } else {
        on = s_main[i].value != 0.0;
        for (int v = 0; v < c.ncfg; v++)
            ppu_patch_set(c.cfg[v].slot, on ? (int)s_vals[i][v].value + 1 : 0);
    }
    ppu_patch_set(c.on_slot, on ? 1 : 0);
    return 1;
}

int index_of(const ps3_cheat* p)
{
    for (int i = 0; i < N; i++) {
        if (p == &s_main[i]) return i;
        for (int v = 0; v < MAX_CFG; v++)
            if (p == &s_vals[i][v]) return i;
    }
    return -1;
}

int apply_row(ps3_cheat* p)
{
    const int i = index_of(p);
    return i < 0 ? 0 : apply_cheat(i);
}

int lifted(const kz_cheat& c)
{
    if (ppu_patch_lifted(c.on_slot)) return 1;
    for (int v = 0; v < c.ncfg; v++)
        if (ppu_patch_lifted(c.cfg[v].slot)) return 1;
    return 0;
}

/* before the page is drawn: a lift without the cheats has none of the slots */
void refresh(void)
{
    static const char* const why = "needs the cheats build of the game (this one was built without them)";
    for (int i = 0; i < N; i++) {
        const char* u = lifted(kz_cheats[i]) ? nullptr : why;
        s_main[i].unavailable = u;
        for (int v = 0; v < kz_cheats[i].ncfg && kz_cheats[i].ncfg > 1; v++) s_vals[i][v].unavailable = u;
    }
}

unsigned flags_for(const char* group)
{
    /* money, items and growth end up in the save */
    return (!strcmp(group, "Money and items") || !strcmp(group, "Growth")) ? PS3_CHEAT_SAVES : 0u;
}

struct Register {
    Register()
    {
        for (int i = 0; i < N; i++) {
            const kz_cheat& c = kz_cheats[i];
            ps3_cheat& m = s_main[i];
            m.id = c.id; m.name = c.name; m.help = c.help; m.group = c.group;
            m.apply = apply_row; m.flags = flags_for(c.group);
            if (c.ncfg == 1) {
                const kz_cfg& f = c.cfg[0];
                int n = 0;
                s_off_choices[i][n++] = "Off";
                for (int k = 0; k < f.n && n < 16; k++) s_off_choices[i][n++] = f.choices[k];
                m.kind = PS3_CHEAT_CHOICE; m.choices = s_off_choices[i]; m.n_choices = n;
            } else {
                m.kind = PS3_CHEAT_TOGGLE;
            }
            ps3_cheat_register(&m);
            if (c.ncfg > 1) {
                for (int v = 0; v < c.ncfg && v < MAX_CFG; v++) {
                    const kz_cfg& f = c.cfg[v];
                    ps3_cheat& r = s_vals[i][v];
                    snprintf(s_names[i][v], sizeof s_names[i][v], "%s: %s", c.name, f.name);
                    r.id = f.id; r.name = s_names[i][v]; r.help = nullptr; r.group = c.group;
                    r.kind = PS3_CHEAT_CHOICE; r.choices = f.choices; r.n_choices = f.n;
                    r.value = f.def; r.apply = apply_row; r.flags = m.flags | PS3_CHEAT_NO_CASUAL;
                    ps3_cheat_register(&r);
                }
            }
        }
        ps3_cheats_set_note("Experimental cheats by CptPakundo (KenzanPatches). The game writes money, items "
                            "and experience gained with them into your save.");
        ps3_cheats_set_refresh(refresh);
        ps3_cheats_env();
        fprintf(stderr, "[cheats] %d KenzanPatches cheats registered (CptPakundo)\n", N);
    }
} s_register;

}  // namespace
