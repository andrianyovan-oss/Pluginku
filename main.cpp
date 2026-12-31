#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>

MYMOD(com.andrian.pluginku, PluginKu, 3.0, Andrian)

FLogger file_log("log.txt");

#define THROW_MODEL 1576
#define THROW_SPEED 0.45f
#define THROW_UP    0.18f

typedef void* (*ObjCreate_t)(int, bool);
typedef void  (*Void1_t)(void*);
typedef void  (*Req_t)(int, int);
typedef void  (*LoadAll_t)(bool);
typedef bool  (*Valid_t)(void*);

uintptr_t pPlayers = 0;
ObjCreate_t ObjCreate;
Void1_t WorldAdd, WorldRemove, ObjDelete;
Req_t ReqModel;
LoadAll_t LoadAllModels;
Valid_t IsObjValid;

unsigned gFrame = 0, gNextThrow = 600, gTrackEnd = 0;
int gThrows = 0;
bool gModelAsked = false;
void* gObj = NULL;

static inline int ModelOf(uintptr_t e) { return *(unsigned short*)(e + 0x26); }

static bool Alive(void* o)
{
    if(!o || ((uintptr_t)o & 3)) return false;
    if(IsObjValid && !IsObjValid(o)) return false;
    return ModelOf((uintptr_t)o) == THROW_MODEL;
}

static void DoThrow()
{
    uintptr_t pl = *(uintptr_t*)pPlayers;
    if(!pl) return;
    float* P = *(float**)(pl + 0x14);
    if(!P) return;

    if(Alive(gObj)) { WorldRemove(gObj); ObjDelete(gObj); }
    gObj = NULL;

    void* o = ObjCreate(THROW_MODEL, false);
    if(!o) { file_log.Write("throw: ObjCreate gagal"); return; }
    uintptr_t ob = (uintptr_t)o;
    float* M = *(float**)(ob + 0x14);
    if(!M) { file_log.Write("throw: objek tanpa matriks"); return; }

    M[12] = P[12] + P[4] * 1.0f;
    M[13] = P[13] + P[5] * 1.0f;
    M[14] = P[14] + 1.0f;

    uint32_t* fl = (uint32_t*)(ob + 0x1C);
    file_log.Write("throw: flags sebelum=0x%08X", *fl);
    *fl = (*fl & ~0x4u) | 0x1u;

    float* V = (float*)(ob + 0x44);
    V[0] = P[4] * THROW_SPEED;
    V[1] = P[5] * THROW_SPEED;
    V[2] = THROW_UP;

    WorldAdd(o);
    gObj = o;
    gTrackEnd = gFrame + 120;
    gThrows++;
    file_log.Write("throw #%d: model=%d pos=%.2f %.2f %.2f", gThrows, THROW_MODEL, M[12], M[13], M[14]);
}

DECL_HOOKv(TimerUpdate)
{
    TimerUpdate();
    gFrame++;
    uintptr_t pl = *(uintptr_t*)pPlayers;
    if(!pl) return;

    if(!gModelAsked && gFrame > 300)
    {
        ReqModel(THROW_MODEL, 2);
        LoadAllModels(false);
        gModelAsked = true;
        file_log.Write("throw: model %d diminta", THROW_MODEL);
    }

    if(gModelAsked && gThrows < 3 && gFrame >= gNextThrow)
    {
        gNextThrow = gFrame + 600;
        DoThrow();
    }

    if(gObj && gFrame < gTrackEnd && (gFrame % 10) == 0)
    {
        if(!Alive(gObj)) { file_log.Write("throw: objek dibuang game"); gObj = NULL; return; }
        uintptr_t ob = (uintptr_t)gObj;
        float* M = *(float**)(ob + 0x14);
        float* V = (float*)(ob + 0x44);
        if(M) file_log.Write("f=%u pos=%.2f %.2f %.2f v=%.3f %.3f %.3f flags=0x%08X",
                             gFrame, M[12], M[13], M[14], V[0], V[1], V[2], *(uint32_t*)(ob + 0x1C));
    }
}

ON_MOD_LOAD()
{
    logger->SetTag("PluginKu");
    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;

    pPlayers      = aml->GetSym(h, "_ZN6CWorld7PlayersE");
    ObjCreate     = (ObjCreate_t)aml->GetSym(h, "_ZN7CObject6CreateEib");
    WorldAdd      = (Void1_t)aml->GetSym(h, "_ZN6CWorld3AddEP7CEntity");
    WorldRemove   = (Void1_t)aml->GetSym(h, "_ZN6CWorld6RemoveEP7CEntity");
    ObjDelete     = (Void1_t)aml->GetSym(h, "_ZN7CObjectD0Ev");
    ReqModel      = (Req_t)aml->GetSym(h, "_ZN10CStreaming12RequestModelEii");
    LoadAllModels = (LoadAll_t)aml->GetSym(h, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    IsObjValid    = (Valid_t)aml->GetSym(h, "_Z20IsObjectPointerValidP7CObject");
    uintptr_t pTimer = aml->GetSym(h, "_ZN6CTimer6UpdateEv");

    if(!pPlayers || !ObjCreate || !WorldAdd || !WorldRemove || !ObjDelete ||
       !ReqModel || !LoadAllModels || !pTimer)
    {
        file_log.Write("throw: simbol tidak lengkap");
        return;
    }
    HOOK(TimerUpdate, pTimer);
    file_log.Write("Throw test siap");
}
