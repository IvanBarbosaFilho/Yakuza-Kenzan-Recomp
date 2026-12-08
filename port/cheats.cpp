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

/* ---- (2026-12-07) QTE probe: KZ_QTE_PROBE=<hook list file> (one hex function address per line, the same
 * file the probe module was lifted with as PPU_HOOK_FILE). Every listed function logs its calls
 * ("[qp] <ms> f <addr> n <calls since its last line> r3..r7 f1"), at most one line per function every
 * 250 ms; the player's new presses log as "[qp] <ms> pad <mask>"; F7 marks a moment ("[qp] <ms> mark <n>").
 * The functions: the UI unit whose constant pool names pj_action_btn (0x0011C138..0x00121FE0), to find
 * which one shows a QTE's button and which button it asks for. */
#include "ppu_recomp.h"
#include "ps3emu/ps3_pad_turbo.h"
#include <atomic>
#include <chrono>
#include <thread>
#include <time.h>
#include <stdlib.h>
#include <utility>
#include <string>
#include <mutex>
#include <vector>
#include <string.h>
#include "ps3emu/ps3_module.h"

extern "C" uint8_t* vm_base;

namespace {

uint32_t qp_r32(uint32_t ea)
{
    const uint8_t* p = vm_base + ea;
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

constexpr int kQpMax = 128;
uint32_t s_qp_addr[kQpMax];
int s_qp_n;
std::atomic<uint32_t> s_qp_calls[kQpMax];
std::atomic<long long> s_qp_last[kQpMax];
/* per line of the hook file, after the address: "<interval ms>" (default 250; 0 = every call, also logs the
 * return r3, at most 20000 lines per function) and "dump:<off>:<len>" (hex: the words of [r3+off, +len)
 * that changed since this function's last call, as "[qp] <ms> d <addr> +<off>=<old>><new> ...") */
int s_qp_ival[kQpMax];
uint32_t s_qp_doff[kQpMax], s_qp_dlen[kQpMax];
std::atomic<uint32_t> s_qp_lines[kQpMax];
std::mutex s_qp_dmu;
std::vector<uint32_t> s_qp_dprev[kQpMax];

long long qp_ms()
{
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

template <int I>
void qp_hook(ppu_context* ctx, ppu_hook_body body)
{
    const uint32_t n = s_qp_calls[I].fetch_add(1, std::memory_order_relaxed) + 1;
    const long long now = qp_ms();
    if (s_qp_dlen[I] && (uint32_t)ctx->gpr[3] > 0x10000) {
        const uint32_t base = (uint32_t)ctx->gpr[3] + s_qp_doff[I], nw = s_qp_dlen[I] / 4;
        std::lock_guard<std::mutex> lk(s_qp_dmu);
        std::vector<uint32_t>& pv = s_qp_dprev[I];
        const bool first = pv.size() != nw;
        if (first) pv.assign(nw, 0);
        std::string out;
        char b[48];
        for (uint32_t k = 0; k < nw; k++) {
            const uint32_t v = qp_r32(base + 4 * k);
            if (first || v != pv[k]) {
                if (!first || v) { snprintf(b, sizeof b, " +%X=%X>%X", s_qp_doff[I] + 4 * k, pv[k], v); out += b; }
                pv[k] = v;
            }
        }
        if (!out.empty() && s_qp_lines[I].fetch_add(1) < 20000)
            fprintf(stderr, "[qp] %lld d %08X r3 %08X%s\n", now, s_qp_addr[I], (uint32_t)ctx->gpr[3], out.c_str());
    }
    if (s_qp_ival[I] == 0) {
        const uint32_t a3 = (uint32_t)ctx->gpr[3], a4 = (uint32_t)ctx->gpr[4], a5 = (uint32_t)ctx->gpr[5],
                       a6 = (uint32_t)ctx->gpr[6], a7 = (uint32_t)ctx->gpr[7];
        ppu_hook_call(ctx, body);
        if (s_qp_lines[I].fetch_add(1) < 20000)
            fprintf(stderr, "[qp] %lld c %08X r3 %08X r4 %08X r5 %08X r6 %08X r7 %08X -> %08X\n", now, s_qp_addr[I], a3, a4,
                    a5, a6, a7, (uint32_t)ctx->gpr[3]);
        return;
    }
    long long last = s_qp_last[I].load(std::memory_order_relaxed);
    if (now - last >= s_qp_ival[I] && s_qp_last[I].compare_exchange_strong(last, now)) {
        s_qp_calls[I].store(0, std::memory_order_relaxed);
        fprintf(stderr, "[qp] %lld f %08X n %u r3 %08X r4 %08X r5 %08X r6 %08X r7 %08X f1 %g\n", now, s_qp_addr[I], n,
                (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], (uint32_t)ctx->gpr[5], (uint32_t)ctx->gpr[6],
                (uint32_t)ctx->gpr[7], ctx->fpr[1]);
    }
    ppu_hook_call(ctx, body);
}

template <int... Is>
constexpr ppu_hook_fn qp_table_of(std::integer_sequence<int, Is...>, int i)
{
    constexpr ppu_hook_fn t[] = { &qp_hook<Is>... };
    return t[i];
}

/* With the instrumented module (build_module.py --pgo gen) and LLVM_PROFILE_FILE=<dir>/cur.profraw: each
 * mark writes the call counters (cumulative) at the mark and 3 s later, as <dir>/mark<N>_a/_b.profraw;
 * b - a = what ran in those 3 s, cheap functions included (tools/kz_probe_counts.py). */
std::mutex s_snap_mu;
void profile_snap(int n, char ab)
{
    const char* cur = getenv("LLVM_PROFILE_FILE");
    if (!cur || !*cur) return;
    std::lock_guard<std::mutex> lk(s_snap_mu);
    if (ps3_module_profile_dump() != 0) { fprintf(stderr, "[qp] mark %d%c: no profile (module not instrumented)\n", n, ab); return; }
    std::string dst(cur);
    const size_t sl = dst.find_last_of('/');
    dst = (sl == std::string::npos ? std::string() : dst.substr(0, sl + 1)) + "mark" + std::to_string(n) + "_" + ab + ".profraw";
    if (rename(cur, dst.c_str()) != 0) fprintf(stderr, "[qp] mark %d%c: cannot rename %s\n", n, ab, cur);
    else fprintf(stderr, "[qp] mark %d%c: counters -> %s\n", n, ab, dst.c_str());
}

int qp_mark(ps3_cheat*)
{
    static std::atomic<long long> last{0};
    static std::atomic<int> n{0};
    const long long now = qp_ms();
    if (now - last.load() < 1000) return 1;   /* a held F7 repeats */
    last = now;
    const int k = n.fetch_add(1) + 1;
    fprintf(stderr, "[qp] %lld mark %d\n", now, k);
    fflush(stderr);
    char msg[32];
    snprintf(msg, sizeof msg, "Mark %d", k);
    ps3_cheats_notice(msg, 1.5);
    if (getenv("LLVM_PROFILE_FILE")) {
        profile_snap(k, 'a');
        std::thread([k] { std::this_thread::sleep_for(std::chrono::seconds(3)); profile_snap(k, 'b'); }).detach();
    }
    return 1;
}
ps3_cheat s_qp_mark = { "mark", "Mark this moment (F7)", "For the probe session: press F7 when a QTE appears.", "Probe",
                        PS3_CHEAT_ACTION, qp_mark, 0, 0, 0, nullptr, nullptr, 0, "Mark",
                        PS3_CHEAT_HOTKEY | PS3_CHEAT_NO_REMEMBER | PS3_CHEAT_NO_CASUAL, nullptr };

void qp_pad()
{
    uint32_t prev = 0;
    for (;;) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        const uint32_t h = g_pad_held_mask;
        if (h & ~prev) fprintf(stderr, "[qp] %lld pad %04X\n", qp_ms(), h & ~prev);
        prev = h;
    }
}

struct QteProbe {
    QteProbe()
    {
        const char* path = getenv("KZ_QTE_PROBE");
        if (!path || !*path) return;
        FILE* f = fopen(path, "r");
        if (!f) { fprintf(stderr, "[qp] cannot read %s\n", path); return; }
        char line[64];
        char line2[128];
        while (s_qp_n < kQpMax && fgets(line2, sizeof line2, f)) {
            if (line2[0] == '#' || line2[0] <= ' ') continue;
            char* p;
            const int i = s_qp_n++;
            s_qp_addr[i] = (uint32_t)strtoul(line2, &p, 16);
            s_qp_ival[i] = 250;
            for (char* t = strtok(p, " \t\r\n"); t; t = strtok(nullptr, " \t\r\n")) {
                if (!strncmp(t, "dump:", 5)) {
                    char* q;
                    s_qp_doff[i] = (uint32_t)strtoul(t + 5, &q, 16);
                    if (*q == ':') s_qp_dlen[i] = (uint32_t)strtoul(q + 1, nullptr, 16) & ~3u;
                } else s_qp_ival[i] = atoi(t);
            }
        }
        (void)line;
        fclose(f);
        for (int i = 0; i < s_qp_n; i++)
            ppu_hook_set(s_qp_addr[i], qp_table_of(std::make_integer_sequence<int, kQpMax>{}, i));   /* kept until the lift registers */
        ps3_cheat_register(&s_qp_mark);
        std::thread(qp_pad).detach();
        fprintf(stderr, "[qp] QTE probe: %d functions hooked (%s); F7 marks\n", s_qp_n, path);
    }
} s_qte_probe;

}  // namespace
