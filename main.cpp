#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>

MYMOD(com.andrian.pluginku, PluginKu, 1.3, Andrian)

FLogger file_log("log.txt");

typedef void* (*GetSource_t)(void*);
typedef void* (*GetPed_t)(int);
typedef void* (*TaskNew_t)(unsigned);
typedef void  (*KillCtor_t)(void*, void*, int, unsigned, unsigned, unsigned, int);
typedef void  (*AddResp_t)(void*, void*, bool);

uintptr_t pPlayers = 0, pPedPoolVar = 0, pIntelPoolVar = 0;
GetSource_t GetSource;
GetPed_t GetPed;
TaskNew_t TaskNew;
KillCtor_t KillCtor;
AddResp_t AddResp;
int intelOff = -1;
int frameCount = 0;
bool diagDone = false;

static inline int ModelOf(uintptr_t e) { return *(unsigned short*)(e + 0x26); }
static inline bool IsCop(int m) { return (m >= 280 && m <= 286) || m == 288; }

static bool PosOf(uintptr_t e, float* o)
{
    uintptr_t m = *(uintptr_t*)(e + 0x14);
    if(!m) return false;
    o[0] = *(float*)(m + 0x30);
    o[1] = *(float*)(m + 0x34);
    o[2] = *(float*)(m + 0x38);
    return true;
}

static int FindIntelOff(uintptr_t ped)
{
    uintptr_t pool = *(uintptr_t*)pIntelPoolVar;
    if(!pool) return -1;
    uintptr_t objs = *(uintptr_t*)pool;
    int size = *(int*)(pool + 8);
    if(!objs || size <= 0) return -1;
    for(int off = 0x100; off < 0x700; off += 4)
    {
        uintptr_t p = *(uintptr_t*)(ped + off);
        if(p >= objs && p < objs + (uintptr_t)size * 0x400 && *(uintptr_t*)p == ped)
            return off;
    }
    return -1;
}

static bool InPedPool(uintptr_t e)
{
    uintptr_t pool = *(uintptr_t*)pPedPoolVar;
    if(!pool) return false;
    unsigned char* map = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);
    for(int i = 0; i < size; i++)
    {
        if(map[i] & 0x80) continue;
        if((uintptr_t)GetPed((i << 8) | map[i]) == e) return true;
    }
    return false;
}

DECL_HOOKv(PlayerDamage, void* self, void* ev)
{
    PlayerDamage(self, ev);

    uintptr_t player = *(uintptr_t*)pPlayers;
    if(!player || (uintptr_t)self != player) return;

    uintptr_t atk = (uintptr_t)GetSource(ev);
    if(!atk || atk == player || !InPedPool(atk) || IsCop(ModelOf(atk))) return;

    if(intelOff < 0) intelOff = FindIntelOff(player);
    if(intelOff < 0) return;

    float pp[3];
    if(!PosOf(player, pp)) return;

    uintptr_t pool = *(uintptr_t*)pPedPoolVar;
    if(!pool) return;
    unsigned char* map = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);

    for(int i = 0; i < size; i++)
    {
        if(map[i] & 0x80) continue;
        uintptr_t cop = (uintptr_t)GetPed((i << 8) | map[i]);
        if(!cop || cop == player || cop == atk) continue;
        if(!IsCop(ModelOf(cop))) continue;

        float cp[3];
        if(!PosOf(cop, cp)) continue;
        float dx = cp[0] - pp[0], dy = cp[1] - pp[1];
        if(dx * dx + dy * dy > 30.0f * 30.0f) continue;

        uintptr_t intel = *(uintptr_t*)(cop + intelOff);
        if(!intel) continue;

        void* task = TaskNew(0x80);
        KillCtor(task, (void*)atk, -1, 0, 0, 0, 1);
        AddResp((void*)intel, task, false);
    }
}

DECL_HOOKv(TimerUpdate)
{
    TimerUpdate();
    if(diagDone) return;
    uintptr_t player = *(uintptr_t*)pPlayers;
    if(!player) return;
    if(++frameCount < 300) return;
    diagDone = true;

    float p[3] = {0, 0, 0};
    bool ok = PosOf(player, p);
    intelOff = FindIntelOff(player);
    file_log.Write("== DIAGNOSTIK ==");
    file_log.Write("model CJ (harus 0): %d", ModelOf(player));
    file_log.Write("pos ok=%d x=%.1f y=%.1f z=%.1f", ok, p[0], p[1], p[2]);
    file_log.Write("offset intelligence: %d", intelOff);
}

ON_MOD_LOAD()
{
    logger->SetTag("PluginKu");
    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;

    pPlayers      = aml->GetSym(h, "_ZN6CWorld7PlayersE");
    pPedPoolVar   = aml->GetSym(h, "_ZN6CPools11ms_pPedPoolE");
    pIntelPoolVar = aml->GetSym(h, "_ZN6CPools23ms_pPedIntelligencePoolE");
    GetSource = (GetSource_t)aml->GetSym(h, "_ZNK12CEventDamage15GetSourceEntityEv");
    GetPed    = (GetPed_t)aml->GetSym(h, "_ZN6CPools6GetPedEi");
    TaskNew   = (TaskNew_t)aml->GetSym(h, "_ZN5CTasknwEj");
    KillCtor  = (KillCtor_t)aml->GetSym(h, "_ZN25CTaskComplexKillPedOnFootC2EP4CPedijjji");
    AddResp   = (AddResp_t)aml->GetSym(h, "_ZN16CPedIntelligence27AddTaskEventResponseNonTempEP5CTaskb");
    uintptr_t pTimer = aml->GetSym(h, "_ZN6CTimer6UpdateEv");
    uintptr_t pDmg   = aml->GetSym(h, "_ZN10CPlayerPed36MakeGroupRespondToPlayerTakingDamageERK12CEventDamage");

    if(!pPlayers || !pPedPoolVar || !pIntelPoolVar || !GetSource || !GetPed ||
       !TaskNew || !KillCtor || !AddResp || !pTimer || !pDmg)
    {
        file_log.Write("Ada simbol yang tidak ditemukan");
        return;
    }

    HOOK(TimerUpdate, pTimer);
    HOOK(PlayerDamage, pDmg);
    file_log.Write("Plugin polisi siap");
}
