#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>

MYMOD(com.andrian.pluginku, PluginKu, 4.0, Andrian)

FLogger file_log("log.txt");

#define FIRST_DELAY 20
#define INTERVAL    120
#define MAX_RUNS    3
#define COP_CAR     596
#define STYLE_AVOID 2
#define MISSION_RAM 15

struct CVec { float x, y, z; };

typedef void* (*GetPed_t)(int);
typedef void* (*GetVeh_t)(int);
typedef void* (*TaskNew_t)(unsigned);
typedef void  (*AddResp_t)(void*, void*, bool);
typedef void  (*Req_t)(int, int);
typedef void  (*LoadAll_t)(bool);
typedef void* (*CreateCar_t)(int, CVec, unsigned char);
typedef void* (*SetUpDriver_t)(void*, int, bool, bool);
typedef void  (*Join_t)(void*);
typedef void  (*Mission_t)(void*, void*, void*, int, int, float);
typedef void  (*Wander_t)(void*, void*, int, float);

uintptr_t pPlayers = 0, pPedPoolVar = 0, pIntelPoolVar = 0, pVehPoolVar = 0;
GetPed_t GetPed;
GetVeh_t GetVeh;
TaskNew_t TaskNew;
AddResp_t AddResp;
Req_t ReqModel;
LoadAll_t LoadAllModels;
CreateCar_t CreateCar;
SetUpDriver_t SetUpDriver;
Join_t JoinRoad;
Mission_t MissionCtor;
Wander_t WanderCtor;

int intelOff = -1;
unsigned gFrame = 0;
bool gModels = false;
time_t gNext = 0;
int gRuns = 0;

void* gSus = 0; void* gCop1 = 0; void* gCop2 = 0;
time_t gStart = 0;
bool gLog1 = false, gLog2 = false;

static inline int ModelOf(uintptr_t e) { return *(unsigned short*)(e + 0x26); }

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

static bool GiveTask(void* ped, void* task)
{
    if(!ped || intelOff < 0) return false;
    uintptr_t intel = *(uintptr_t*)((uintptr_t)ped + intelOff);
    if(!intel) return false;
    AddResp((void*)intel, task, false);
    return true;
}

static void* SpawnCar(int model, float x, float y, float z, float fx, float fy)
{
    CVec p = { x, y, z };
    void* v = CreateCar(model, p, 0);
    if(!v) return 0;
    float* M = *(float**)((uintptr_t)v + 0x14);
    if(M)
    {
        M[4] = fx; M[5] = fy; M[6] = 0.0f;
        M[0] = fy; M[1] = -fx; M[2] = 0.0f;
        M[8] = 0.0f; M[9] = 0.0f; M[10] = 1.0f;
    }
    JoinRoad(v);
    return v;
}

static bool PickReference(uintptr_t player, float* pos, float* fwd)
{
    float pp[3];
    if(!PosOf(player, pp)) return false;

    float cx[3 * 24]; float cf[2 * 24];
    int n = 0;

    if(pVehPoolVar && GetVeh)
    {
        uintptr_t pool = *(uintptr_t*)pVehPoolVar;
        if(pool)
        {
            unsigned char* map = *(unsigned char**)(pool + 4);
            int size = *(int*)(pool + 8);
            for(int i = 0; i < size && n < 24; i++)
            {
                if(map[i] & 0x80) continue;
                uintptr_t v = (uintptr_t)GetVeh((i << 8) | map[i]);
                if(!v) continue;
                float vp[3];
                if(!PosOf(v, vp)) continue;
                float dx = vp[0] - pp[0], dy = vp[1] - pp[1];
                float d2 = dx * dx + dy * dy;
                if(d2 < 70.0f * 70.0f || d2 > 140.0f * 140.0f) continue;
                float* M = *(float**)(v + 0x14);
                float fx = M[4], fy = M[5];
                float l = sqrtf(fx * fx + fy * fy);
                if(l < 0.5f) continue;
                cx[n * 3] = vp[0]; cx[n * 3 + 1] = vp[1]; cx[n * 3 + 2] = vp[2];
                cf[n * 2] = fx / l; cf[n * 2 + 1] = fy / l;
                n++;
            }
        }
    }

    if(n > 0)
    {
        int k = rand() % n;
        pos[0] = cx[k * 3]; pos[1] = cx[k * 3 + 1]; pos[2] = cx[k * 3 + 2];
        fwd[0] = cf[k * 2]; fwd[1] = cf[k * 2 + 1];
        file_log.Write("chase: patokan mobil lalu lintas (%d kandidat)", n);
        return true;
    }

    float* M = *(float**)(player + 0x14);
    float fx = M[4], fy = M[5];
    float l = sqrtf(fx * fx + fy * fy);
    if(l < 0.1f) return false;
    fwd[0] = fx / l; fwd[1] = fy / l;
    pos[0] = pp[0] + fwd[0] * 90.0f;
    pos[1] = pp[1] + fwd[1] * 90.0f;
    pos[2] = pp[2];
    file_log.Write("chase: patokan cadangan di depan CJ");
    return true;
}

static void StartChase()
{
    uintptr_t player = *(uintptr_t*)pPlayers;
    if(!player) return;
    if(intelOff < 0) intelOff = FindIntelOff(player);
    if(intelOff < 0) { file_log.Write("chase: intelOff gagal"); return; }

    float ref[3], f[2];
    if(!PickReference(player, ref, f)) return;

    static const int sus[] = { 402, 560, 496, 475, 541 };
    int sm = sus[rand() % 5];

    float sx = ref[0] + f[0] * 25.0f, sy = ref[1] + f[1] * 25.0f, sz = ref[2] + 0.5f;

    void* sv = SpawnCar(sm, sx, sy, sz, f[0], f[1]);
    if(!sv) { file_log.Write("chase: mobil buruan gagal dibuat"); return; }
    void* sd = SetUpDriver(sv, -1, false, false);
    bool okS = false;
    if(sd)
    {
        void* t = TaskNew(0x80);
        WanderCtor(t, sv, STYLE_AVOID, 35.0f);
        okS = GiveTask(sd, t);
    }

    void* cv[2] = { 0, 0 };
    bool okC[2] = { false, false };
    for(int k = 0; k < 2; k++)
    {
        float back = 18.0f + 12.0f * k;
        cv[k] = SpawnCar(COP_CAR, sx - f[0] * back, sy - f[1] * back, sz, f[0], f[1]);
        if(!cv[k]) continue;
        void* cd = SetUpDriver(cv[k], -1, false, false);
        if(!cd) continue;
        void* t = TaskNew(0x80);
        MissionCtor(t, cv[k], sv, MISSION_RAM, STYLE_AVOID, 40.0f);
        okC[k] = GiveTask(cd, t);
        file_log.Write("chase: polisi %d model driver=%d task=%d", k + 1, ModelOf((uintptr_t)cd), okC[k]);
    }

    gSus = sv; gCop1 = cv[0]; gCop2 = cv[1];
    gStart = time(NULL);
    gLog1 = gLog2 = false;
    gRuns++;
    file_log.Write("chase: #%d mobil=%d buruan task=%d pos=%.1f %.1f", gRuns, sm, okS, sx, sy);
}

static void LogChase(const char* tag)
{
    float a[3], b[3] = { 0, 0, 0 };
    if(!gSus || !PosOf((uintptr_t)gSus, a)) return;
    float d1 = -1.0f, d2 = -1.0f;
    if(gCop1 && PosOf((uintptr_t)gCop1, b)) d1 = sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]));
    if(gCop2 && PosOf((uintptr_t)gCop2, b)) d2 = sqrtf((a[0]-b[0])*(a[0]-b[0]) + (a[1]-b[1])*(a[1]-b[1]));
    file_log.Write("chase %s: buruan=%.1f %.1f jarak polisi1=%.1f polisi2=%.1f", tag, a[0], a[1], d1, d2);
}

DECL_HOOKv(TimerUpdate)
{
    TimerUpdate();
    gFrame++;
    uintptr_t player = *(uintptr_t*)pPlayers;
    if(!player) return;

    if(!gModels && gFrame > 300)
    {
        int ms[] = { COP_CAR, 402, 560, 496, 475, 541, 280, 281, 282 };
        for(unsigned i = 0; i < sizeof(ms) / sizeof(ms[0]); i++) ReqModel(ms[i], 2);
        LoadAllModels(false);
        intelOff = FindIntelOff(player);
        gModels = true;
        gNext = time(NULL) + FIRST_DELAY;
        file_log.Write("chase: model diminta, intelOff=%d", intelOff);
        return;
    }
    if(!gModels) return;

    time_t now = time(NULL);
    if(gRuns < MAX_RUNS && now >= gNext)
    {
        gNext = now + INTERVAL;
        StartChase();
    }

    if(gSus && gStart)
    {
        if(!gLog1 && now - gStart >= 6) { gLog1 = true; LogChase("6s"); }
        if(!gLog2 && now - gStart >= 20) { gLog2 = true; LogChase("20s"); }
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
    pIntelPoolVar = aml->GetSym(h, "_ZN6CPools23ms_pPedIntelligencePoolE");
    pVehPoolVar   = aml->GetSym(h, "_ZN6CPools15ms_pVehiclePoolE");
    GetPed        = (GetPed_t)aml->GetSym(h, "_ZN6CPools6GetPedEi");
    GetVeh        = (GetVeh_t)aml->GetSym(h, "_ZN6CPools10GetVehicleEi");
    TaskNew       = (TaskNew_t)aml->GetSym(h, "_ZN5CTasknwEj");
    AddResp       = (AddResp_t)aml->GetSym(h, "_ZN16CPedIntelligence27AddTaskEventResponseNonTempEP5CTaskb");
    ReqModel      = (Req_t)aml->GetSym(h, "_ZN10CStreaming12RequestModelEii");
    LoadAllModels = (LoadAll_t)aml->GetSym(h, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    CreateCar     = (CreateCar_t)aml->GetSym(h, "_ZN8CCarCtrl18CreateCarForScriptEi7CVectorh");
    SetUpDriver   = (SetUpDriver_t)aml->GetSym(h, "_ZN8CVehicle11SetUpDriverEibb");
    JoinRoad      = (Join_t)aml->GetSym(h, "_ZN8CCarCtrl21JoinCarWithRoadSystemEP8CVehicle");
    MissionCtor   = (Mission_t)aml->GetSym(h, "_ZN27CTaskComplexCarDriveMissionC2EP8CVehicleP7CEntityiif");
    WanderCtor    = (Wander_t)aml->GetSym(h, "_ZN26CTaskComplexCarDriveWanderC2EP8CVehicleif");
    uintptr_t pTimer = aml->GetSym(h, "_ZN6CTimer6UpdateEv");

    if(!pPlayers || !pPedPoolVar || !pIntelPoolVar || !TaskNew || !AddResp ||
       !ReqModel || !LoadAllModels || !CreateCar || !SetUpDriver || !JoinRoad ||
       !MissionCtor || !WanderCtor || !pTimer)
    {
        file_log.Write("chase: simbol tidak lengkap");
        return;
    }
    if(!pVehPoolVar || !GetVeh) file_log.Write("chase: kolam kendaraan tidak ada, pakai patokan cadangan");

    HOOK(TimerUpdate, pTimer);
    file_log.Write("Pursuit test siap (v4.0)");
}
