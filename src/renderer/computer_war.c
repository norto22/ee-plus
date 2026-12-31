/* EE+: whom the computer players attack.
 *
 * The game's computer player picks a victim in EECPCombatManager's attack (0x46f4ff, called once a tick from
 * 0x472108). It sorts its living enemies into humans and computer players (player vtable +0x74: "is human") and
 * takes the computer players only with the chance "Computer vs Computer Aggression" (AI setting 91, at player
 * +0xbb8, 10 % in dbcpbehavior.dat; 0x46f6be). So 9 attacks in 10 go to a human, from every computer player.
 *
 * EE+ picks the victim itself, among all living enemies (nearness, strength, who attacked, and how many go for it
 * already - never whether it is a human), and hides the other enemies from the game's code while it builds that
 * attack. The game's other random picks (0x47d99a: the strikes between the attacks, transports and air) follow the
 * same victim. Two computer players do not send their first attack in the same game minute.
 *
 * Only single player random maps: in a network game every PC works out the computer players' moves itself, and
 * scenarios and campaigns keep their own. Every call is checked before it is changed. */
#include "d3d11_backend.h"
#include "game.h"
#include "computer_war.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GAME_TYPE AT(0x918bf4)    /* 0: a random map (else a scenario, campaign or loaded scenario) */
#define FIRST_GAP 60000u          /* game ms between two computer players' first attacks */

/* ------------------------------------------------------------------ the game */
typedef void (__attribute__((thiscall)) *attack_fn)(void *cm, unsigned now);
typedef void *(__attribute__((thiscall)) *form_fn)(void *commander, void *order, int type);
typedef void *(__attribute__((thiscall)) *pick_fn)(void *intel, void *cp);
static attack_fn o_attack;            /* the running program's own (cp_war_hooks) */
static form_fn o_form;
static pick_fn o_pick;

static int s_fight = 1;                 /* [Computer] FightEachOther */
static int s_target[9], s_fired[9];
static unsigned s_now, s_first;         /* game ms: now, and the last first attack */
static int s_me;                        /* the computer player whose attack is being built */

static int random_map(void) { const int *type = (const int *)(UINT_PTR)GAME_TYPE; return net_role() == 0 && type && ee_readable(type, 4) && !*type; }

/* a new match starts its clock again */
static void clock_at(unsigned now)
{
    if (now + 5000 < s_now || !s_now) {
        memset(s_target, 0, sizeof s_target);
        memset(s_fired, 0, sizeof s_fired);
        s_first = 0;
        char ini[MAX_PATH];
        snprintf(ini, sizeof ini, "%s\\" EEP_INI, g_dir);
        s_fight = GetPrivateProfileIntA("Computer", "FightEachOther", 1, ini);
        ee_log("computer players: they %s (game type %d)", s_fight ? "choose among all their enemies" : "keep the game's own choice of enemy", *(int *)(UINT_PTR)GAME_TYPE);
    }
    s_now = now;
}

/* the game's attack with every other enemy hidden from it, so that victim is the one it finds */
static void attack_only(void *cm, BYTE *cp, int victim, unsigned now)
{
    int *stance = (int *)(cp + CPW_STANCE), kept[9];
    for (int p = 1; p < 9; p++) { kept[p] = stance[p]; if (p != victim) stance[p] = 0; }
    o_attack(cm, now);
    for (int p = 1; p < 9; p++) stance[p] = kept[p];
}
/* a first attack due within a game minute of another computer player's waits */
static void space_out(BYTE *cp, int me, unsigned now)
{
    if (s_fired[me] || !s_first || now >= s_first + FIRST_GAP) return;
    *(unsigned *)(cp + CPW_NEXT) = s_first + FIRST_GAP;
}
static void __attribute__((thiscall)) my_attack(void *cm, unsigned now)
{
    BYTE *cp = *(BYTE **)((BYTE *)cm + 0x44);
    int me = random_map() && ee_readable(cp, CPW_SIZE) ? war_number(cp) : 0;
    s_me = me;
    if (me) clock_at(now);
    /* only a regular attack that is due (0x43121e); the one for a near victory (+0x60) stays the game's */
    int due = me && !((BYTE *)cm)[0x60] && cp[CPW_DUE] && now >= *(unsigned *)(cp + CPW_NEXT);
    if (!due || !s_fight) { o_attack(cm, now); s_me = 0; return; }
    space_out(cp, me, now);
    War w;
    war_read(&w, cp, s_target);
    float chance[9];
    for (int p = 0; p < 9; p++) chance[p] = (float)(rand() & 0x7fff) / 32768.0f;
    int victim = war_choose(&w, me, chance);
    if (victim) attack_only(cm, cp, victim, now);
    else o_attack(cm, now);
    s_me = 0;
}

/* the attack is put together (its victim is in the order at +0x20): kept for the others' choice, and said */
static void *__attribute__((thiscall)) my_form(void *commander, void *order, int type)
{
    void *attack = o_form(commander, order, type);
    int me = s_me;
    int victim = me && ee_readable(order, 0x24) ? war_number(*(BYTE **)((BYTE *)order + 0x20)) : 0;
    if (!victim || !attack) return attack;             /* no army ready: it tries again, nothing to say */
    ee_log("computer players: computer player %d goes for player %d (minute %u)", me, victim, s_now / 60000);
    s_target[me] = victim;
    if (!s_fired[me]) { s_fired[me] = 1; s_first = s_now; }
    return attack;
}

static void *__attribute__((thiscall)) my_pick(void *intel, void *cp)
{
    int me = s_fight && random_map() ? war_number(cp) : 0;
    BYTE *v = me && s_target[me] ? war_player(s_target[me]) : NULL;
    if (v && !v[0x467] && *(int *)((BYTE *)cp + CPW_STANCE + 4 * s_target[me])) return v;
    return o_pick(intel, cp);
}

/* does the program call 'expect' at 'at' now? */
static int calls(DWORD at, DWORD expect)
{
    const BYTE *c = (const BYTE *)(UINT_PTR)at;
    return at && expect && ee_readable(c, 5) && c[0] == 0xe8 && at + 5 + *(const DWORD *)(c + 1) == expect;
}
static int turn_call(DWORD at, DWORD to)
{
    BYTE *c = (BYTE *)(UINT_PTR)at;
    DWORD old;
    if (!VirtualProtect(c, 5, PAGE_EXECUTE_READWRITE, &old)) return 0;
    *(DWORD *)(c + 1) = to - (at + 5);
    VirtualProtect(c, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), c, 5);
    return 1;
}
/* the attack, its two orders and the eight strikes: where the game calls, its function, and ours for it */
static const struct { DWORD at, ee; void *to; } CALL[] = {
    { 0x472108, 0x46f4ff, (void *)my_attack }, { 0x46fca7, 0x450f36, (void *)my_form }, { 0x46f948, 0x450f36, (void *)my_form },
    { 0x470e95, 0x47d99a, (void *)my_pick }, { 0x4711d1, 0x47d99a, (void *)my_pick }, { 0x4728a5, 0x47d99a, (void *)my_pick },
    { 0x474645, 0x47d99a, (void *)my_pick }, { 0x474744, 0x47d99a, (void *)my_pick }, { 0x474c2c, 0x47d99a, (void *)my_pick },
    { 0x4751c0, 0x47d99a, (void *)my_pick }, { 0x477b29, 0x47d99a, (void *)my_pick } };
#define CALLS_N ((int)(sizeof CALL / sizeof CALL[0]))
/* computer.c, every frame of a match: the calls are changed once, all of them or none (half of them would send an
   attack at one enemy and its strikes at another) */
static int s_hooked;                  /* the calls were looked at */
void cp_war_hooks(void)
{
    if (s_hooked) return;
    s_hooked = 1;
    int n = 0;
    while (n < CALLS_N && calls(AT(CALL[n].at), AT(CALL[n].ee))) n++;
    if (n < CALLS_N) { ee_log("computer players: whom they attack is left to the game (another game build, call %d)", n); return; }
    o_attack = (attack_fn)(UINT_PTR)AT(0x46f4ff);
    o_form = (form_fn)(UINT_PTR)AT(0x450f36);
    o_pick = (pick_fn)(UINT_PTR)AT(0x47d99a);
    for (n = 0; n < CALLS_N && turn_call(AT(CALL[n].at), (DWORD)(UINT_PTR)CALL[n].to); n++) { }
    if (n == CALLS_N) { ee_log("computer players: the choice of enemy is watched (%d calls)", n); return; }
    ee_log("computer players: whom they attack is left to the game (call %d cannot be changed)", n);
    while (n-- > 0) turn_call(AT(CALL[n].at), AT(CALL[n].ee));
}
