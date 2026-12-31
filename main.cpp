#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

MYMOD(com.andrian.pluginku, PluginKu, 3.1, Andrian)

FLogger file_log("log.txt");

#define TYPE_BALLAS 7
#define TYPE_GROVE  8
#define ACQ_HATE    4
#define MEMBERS     4
#define FIRST_DELAY 15
#define INTERVAL    60
#define MODEL_MIN   102
#define MODEL_MAX   107

struct CVec { float x, y, z; };

typedef void* (*GetPed_t)(int);
typedef void  (*Req_t)(int, int);
typedef void  (*LoadAll_t)(bool);
typedef void  (*Acq_t)(int, int, unsigned);
typedef void  (*Place_t)(int, int, CVec*);

uintptr_t pPlayers = 0, pPedPoolVar = 0;
GetPed_t GetPed;
Req_t ReqModel;
LoadAll_t LoadAllModels;
Acq_t SetAcq, ClearAcq;
Place_t PlaceGang;

unsigned gFrame = 0, gCheckFrame = 0;
bool gModels = false, gRel = false;
time_t gNext = 0;
int gSpawns = 0;

static inline int ModelOf(uintptr_t e) { return *(unsigned short*)(e + 0x26); }

static int CountGangPeds()
{
    uintptr_t pool = *(uintptr_t*)pPedPoolVar;
    if(!pool) return -1;
    unsigned char* map = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);
    int n = 0;
    for(int i = 0; i < size; i++)
    {
        if(map[i] & 0x80) continue;
        uintptr_t p = (uintptr_t)GetPed((i << 8) | map[i]);
        if(!p) continue;
        int m = ModelOf(p);
        if(m >= MODEL_MIN && m <= MODEL_MAX) n++;
    }
    return n;
}

static void ApplyHate()
{
    unsigned bA = 1u << TYPE_BALLAS, bG = 1u << TYPE_GROVE;
    for(int a = 0; a < 4; a++)
    {
        ClearAcq(a, TYPE_BALLAS, bG);
        ClearAcq(a, TYPE_GROVE, bA);
    }
    SetAcq(ACQ_HATE, TYPE_BALLAS, bG);
    SetAcq(ACQ_HATE, TYPE_GROVE, bA);
    file_log.Write("gang: Ballas(%d) dan Grove(%d) diset saling benci", TYPE_BALLAS, TYPE_GROVE);
}

static void SpawnWar()
{
    uintptr_t pl = *(uintptr_t*)pPlayers;
    if(!pl) return;
    float* P = *(float**)(pl + 0x14);
    if(!P) return;

    int before = CountGangPeds();
    if(before > 12)
    {
        file_log.Write("gang: skip, sudah ada %d ped gang", before);
        return;
    }

    ApplyHate();

    CVec a = { P[12] + P[4] * 25.0f - P[0] * 10.0f,
               P[13] + P[5] * 25.0f - P[1] * 10.0f, P[14] };
    CVec b = { P[12] + P[4] * 25.0f + P[0] * 10.0f,
               P[13] + P[5] * 25.0f + P[1] * 10.0f, P[14] };

    PlaceGang(TYPE_BALLAS, MEMBERS, &a);
    PlaceGang(TYPE_GROVE, MEMBERS, &b);
    gSpawns++;
    gCheckFrame = gFrame + 90;
    file_log.Write("gang: spawn #%d Ballas=%.1f %.1f Grove=%.1f %.1f sebelum=%d",
                   gSpawns, a.x, a.y, b.x, b.y, before);
}

DECL_HOOKv(TimerUpdate)
{
    TimerUpdate();
    gFrame++;
    uintptr_t pl = *(uintptr_t*)pPlayers;
    if(!pl) return;

    if(!gModels && gFrame > 300)
    {
        for(int m = MODEL_MIN; m <= MODEL_MAX; m++) ReqModel(m, 2);
        LoadAllModels(false);
        gModels = true;
        gNext = time(NULL) + FIRST_DELAY;
        file_log.Write("gang: model %d-%d diminta", MODEL_MIN, MODEL_MAX);
        return;
    }
    if(!gModels) return;

    if(time(NULL) >= gNext)
    {
        gNext = time(NULL) + INTERVAL;
        SpawnWar();
    }

    if(gCheckFrame && gFrame >= gCheckFrame)
    {
        gCheckFrame = 0;
        file_log.Write("gang: setelah spawn, ped gang di pool=%d", CountGangPeds());
    }
}

ON_MOD_LOAD()
{
    logger->SetTag("PluginKu");
    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;

    srand((unsigned)time(NULL));
    pPlayers      = aml->GetSym(h, "_ZN6CWorld7PlayersE");
    pPedPoolVar   = aml->GetSym(h, "_ZN6CPools11ms_pPedPoolE");
    GetPed        = (GetPed_t)aml->GetSym(h, "_ZN6CPools6GetPedEi");
    ReqModel      = (Req_t)aml->GetSym(h, "_ZN10CStreaming12RequestModelEii");
    LoadAllModels = (LoadAll_t)aml->GetSym(h, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    SetAcq        = (Acq_t)aml->GetSym(h, "_ZN8CPedType24SetPedTypeAsAcquaintanceEiij");
    ClearAcq      = (Acq_t)aml->GetSym(h, "_ZN8CPedType26ClearPedTypeAsAcquaintanceEiij");
    PlaceGang     = (Place_t)aml->GetSym(h, "_ZN11CPopulation16PlaceGangMembersE8ePedTypeiRK7CVector");
    uintptr_t pTimer = aml->GetSym(h, "_ZN6CTimer6UpdateEv");

    if(!pPlayers || !pPedPoolVar || !GetPed || !ReqModel || !LoadAllModels ||
       !SetAcq || !ClearAcq || !PlaceGang || !pTimer)
    {
        file_log.Write("gang: simbol tidak lengkap");
        return;
    }
    HOOK(TimerUpdate, pTimer);
    file_log.Write("Gang war test siap (v3.1)");
}
