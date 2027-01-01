/* The two handhelds share the game's decoded commands. Keep the stock command,
 * collision and damage routines in charge of whether a move is legal. */
#include "arena_drive.h"

int kh1_action;
unsigned kh1_action_meter;
extern int D_002BBDE0, D_0037A378, D_004D9330, D_004D9340, D_002E27A8;
extern uint32_t D_002C5958, D_002C5960, D_002C5BB0[];
extern void *D_002E26A0[], *D_002E3170[], **D_00524F40;
extern uint32_t D_002E2FD8[];
extern unsigned char *func_001478c8(int);
extern int func_00141468(void *, int);
extern void func_0011d768(int);
extern int kh1c_func_0012e4b0(void);
extern int kh1c_func_001349d0(void *, void *);
extern void kh1c_func_00126e80(void *, void *, float *);

/* Unaligned on 64-bit test hosts. The game's actor and message offsets are
 * from hitreact.nostrict.c, cmdmenu.nostrict.c and partystat.nostrict.c. */
static void *pointer(void *base, unsigned offset) {
    void *p;
    __builtin_memcpy(&p, (unsigned char *)base + offset, sizeof p);
    return p;
}
static int word(void *base, unsigned offset) {
    int v;
    __builtin_memcpy(&v, (unsigned char *)base + offset, sizeof v);
    return v;
}

enum { JUMP=4, CONTEXT=8, EVADE=16, ATTACK=0x10000, SHORTCUT=0x40000 };
static struct Combat {
    void *player;
    ArenaDrive drive;
    uint64_t tick, last_gain;
    unsigned bars, repeat, buffer, burst, used;
} battle;

static int fighting(void) {
    return (kh1_action == 1 || kh1_action == 2) && D_002BBDE0 == 3 &&
        !D_0037A378 && !D_004D9330 && !D_004D9340 &&
        (D_002C5958 & 0x8104005) == 1 && !(D_002C5960 & 4) &&
        D_002E27A8 != 2 && D_002E26A0[0];
}

static int attack_row(void) {
    if (D_00524F40 != D_002E3170 || D_002E3170[0] != D_002E2FD8 ||
        D_002E2FD8[3] || !D_002E2FD8[4]) return 0;
    unsigned char *cmd = func_001478c8(((unsigned char *)D_002E2FD8)[0x14]);
    return cmd && cmd[6] == 1 && !cmd[8];
}

int func_0012e4b0(void) {
    if (!fighting()) {
        __atomic_store_n(&kh1_action_meter, 0, __ATOMIC_RELAXED);
        battle = (struct Combat){0};
        return kh1c_func_0012e4b0();
    }
    void *player = D_002E26A0[0];
    if (battle.player != player) battle = (struct Combat){ .player=player };
    uint64_t now = ++battle.tick;
    ArenaDriveDisplay hud = drive_display(&battle.drive, now);
    unsigned meter = 0x8000 | (hud.kind ? hud.seconds : battle.bars) |
                     (hud.kind << 8) | (hud.progress << 10) | (hud.rewarded << 12);
    __atomic_store_n(&kh1_action_meter, meter, __ATOMIC_RELAXED);
    unsigned held = D_002C5BB0[1], tap = D_002C5BB0[2];
    int state = word(player, 0x70);
    if (!state) battle.used = 0;
    if (state != 2) battle.burst = 0;
    else if (battle.burst) --battle.burst;
    if (!attack_row() || (held & SHORTCUT)) {
        battle.buffer = battle.repeat = 0;
        return kh1c_func_0012e4b0();
    }
    unsigned press = tap;
    if ((held & CONTEXT) && (tap & (ATTACK | EVADE))) {
        int kind = tap & EVADE ? DRIVE_SHADOW : DRIVE_LIGHT;
        if (drive_start(&battle.drive, kind, now, battle.bars)) {
            battle.bars -= DRIVE_COST;
            battle.buffer = battle.repeat = 0;
            press &= ~(CONTEXT | ATTACK | EVADE);
            D_002C5BB0[1] &= ~(CONTEXT | ATTACK | EVADE);
            func_0011d768(6);
        }
    }
    if (press & (EVADE | JUMP)) {
        battle.buffer = battle.repeat = 0;
        if ((press & EVADE) && state == 2 && !battle.used && !battle.burst) {
            battle.used = 1;
            battle.burst = kh1_action == 2 ? 9 : 6;
            press &= ~EVADE;
            drive_evaded(&battle.drive, now, now + battle.burst);
        }
    } else if (D_002C5BB0[1] & ATTACK || press & ATTACK || battle.buffer) {
        if (press & ATTACK) battle.buffer = 6;
        if (battle.repeat) --battle.repeat;
        if (!(D_002E2FD8[2] & 1) && (!battle.repeat || (press & ATTACK))) {
            press |= ATTACK;
            battle.buffer = 0;
            battle.repeat = kh1_action == 2 ? 6 : 9;
        } else if (battle.buffer) --battle.buffer;
    } else battle.repeat = 0;
    D_002C5BB0[2] = press;
    int result = kh1c_func_0012e4b0();
    D_002C5BB0[1] = held;
    D_002C5BB0[2] = tap;
    return result;
}

void func_00126e80(void *player, void *pad, float *v) {
    kh1c_func_00126e80(player, pad, v);
    if (battle.burst && player == battle.player && fighting() &&
        word(player, 0x70) == 2 && v[3] > 0)
        v[3] *= 1.0f + battle.burst * 0.25f;
}

int func_001349d0(void *target, void *message) {
    if (!fighting() || battle.player != D_002E26A0[0] ||
        pointer(message, 4) != battle.player || target == battle.player)
        return kh1c_func_001349d0(target, message);
    void *info = pointer(target, 0x130), *stats = pointer(target, 0x6c);
    if (!stats || !info || (word(info, 0x4c) & 0xffff) < 10)
        return kh1c_func_001349d0(target, message);
    int before = word(stats, 0x3c);
    int hp = kh1c_func_001349d0(target, message);
    if (hp >= before || hp < 0) return hp;
    uint64_t now = battle.tick;
    if (!drive_active(&battle.drive, now)) {
        if (battle.bars < DRIVE_COST && (!battle.last_gain || now - battle.last_gain >= DRIVE_HIT_SPACING)) {
            battle.last_gain = now;
            if (++battle.bars == DRIVE_COST) func_0011d768(6);
        }
        return hp;
    }
    int heal, damage = before - hp;
    int extra = drive_hit(&battle.drive, now, damage, &heal) - damage;
    /* Recover one Roxas burst on a damaging airborne Shadow counter. */
    if (kh1_action==2 && extra && battle.drive.kind==DRIVE_SHADOW &&
        word(battle.player,0x70)==2) battle.used=0;
    void *player_stats = pointer(battle.player, 0x6c);
    if (heal && player_stats && word(player_stats, 0x3c) > 0)
        func_00141468(battle.player, heal);
    return hp && extra ? func_00141468(target, -extra) : hp;
}

#include "field_costume.h"
