#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <math.h>
#include <time.h>
#include <sys/stat.h>

MYMOD(com.andrian.pluginku, PluginKu, 2.5, Andrian)

FLogger file_log("log.txt");

#define CFG_DIR  "/storage/emulated/0/Android_unprotected/data/com.rockstargames.gtasa/configs"
#define CFG_FILE CFG_DIR "/PluginKu.ini"
#define FPS_EST  30
#define MAX_ACTIVE_VESTS 12

struct CVec { float x, y, z; };

typedef void* (*GetSource_t)(void*);
typedef void* (*GetPed_t)(int);
typedef void* (*TaskNew_t)(unsigned);
typedef void  (*KillCtor_t)(void*, void*, int, unsigned, unsigned, unsigned, int);
typedef void  (*AddResp_t)(void*, void*, bool);
typedef void  (*DriveByCtor_t)(void*, void*, void*, float, signed char, signed char, bool);
typedef void* (*ObjCreate_t)(int, bool);
typedef void  (*Void1_t)(void*);
typedef void  (*Attach_t)(void*, void*, CVec, CVec);
typedef void  (*Req_t)(int, int);
typedef void  (*LoadAll_t)(bool);
typedef void  (*BonePos_t)(void*, CVec*, unsigned, bool);
typedef bool  (*Valid_t)(void*);
typedef void* (*GetHier_t)(void*);
typedef void* (*MatArr_t)(void*);
typedef int   (*HierIdx_t)(void*, int);

uintptr_t pPlayers = 0, pPedPoolVar = 0, pIntelPoolVar = 0, pVehPoolVar = 0;
GetSource_t GetSource;
GetPed_t GetPed;
TaskNew_t TaskNew;
KillCtor_t KillCtor;
AddResp_t AddResp;
DriveByCtor_t DriveByCtor = NULL;
ObjCreate_t ObjCreate = NULL;
Void1_t WorldAdd = NULL, WorldRemove = NULL, ObjDelete = NULL, MatUpdateRW = NULL, UpdRwFrame = NULL;
Attach_t AttachEnt = NULL;
Req_t ReqModel = NULL;
LoadAll_t LoadAllModels = NULL;
BonePos_t BonePos = NULL;
Valid_t IsObjValid = NULL;
GetHier_t GetHier = NULL;
MatArr_t GetMatArr = NULL;
HierIdx_t HierIdx = NULL;

int intelOff = -1;
int vehOff = -1;
unsigned gFrame = 0;
bool diagDone = false;
bool vestReady = false;
bool boneFns = false;
int logCount = 0;
unsigned long cfgHash = 0;

bool cEnabled = true, cProtectPlayer = true, cProtectNpc = true;
bool cOnlyNearest = false, cCrimeRules = false, cDebug = true, cDriveBy = true;
float cRadius = 30.0f;
int cMaxCops = 3, cReactChance = 100, cCooldownSec = 3, cDriveByStyle = 1;
bool cIgnore[64], cCare[64];

bool cVest = false, cVFollow = true, cVBoneMat = true;
int cVestModel1 = 1580, cVestModel2 = 1576, cVestChance = 50, cVBone = 3;
int cVBone2 = -1;
float cVBlend = 0.5f;
float cVOffX = 0.0f, cVOffY = 0.0f, cVOffZ = 0.0f;
float cVRotX = 0.0f, cVRotY = 0.0f, cVRotZ = 0.0f;
float cVScX = 1.0f, cVScY = 1.0f, cVScZ = 1.0f;
bool vestScaleOn = false;
int vestPool[2];
int vestPoolN = 0;

static void ParseList(const char* v, bool* arr)
{
    const char* p = v;
    while(*p)
    {
        while(*p && (*p < '0' || *p > '9')) p++;
        if(!*p) break;
        int n = atoi(p);
        if(n >= 0 && n < 64) arr[n] = true;
        while(*p >= '0' && *p <= '9') p++;
    }
}

static void WriteDefaultConfig()
{
    FILE* f = fopen(CFG_FILE, "w");
    if(!f) return;
    fputs("[Main]\nEnabled=1\nDebug=1\n\n"
          "[Reaction]\nProtectPlayer=1\nProtectNpc=1\nRadius=30\nOnlyNearest=0\n"
          "MaxCops=3\nReactChance=100\nCooldownSec=3\n\n"
          "[DriveBy]\nEnabled=1\nStyle=1\n\n"
          "[Vest]\nEnabled=0\nModel1=1580\nModel2=1576\nChance=50\n"
          "BoneMatrix=1\nBoneFollow=1\nBone=3\nBone2=4\nBoneBlend=0.5\n"
          "OffsetX=0\nOffsetY=0\nOffsetZ=0\nRotX=0\nRotY=0\nRotZ=0\n"
          "ScaleX=1\nScaleY=1\nScaleZ=1\n\n"
          "[Crime]\nEnabled=0\nIgnoreCrimeAgainst=\nCareCrimeAgainst=\n", f);
    fclose(f);
}

static float ClampF(float v, float lo, float hi)
{
    if(v < lo) return lo;
    if(v > hi) return hi;
    return v;
}

static void LoadConfig(bool reload)
{
    FILE* f;
    if(!reload)
    {
        mkdir(CFG_DIR, 0777);
        f = fopen(CFG_FILE, "r");
        if(!f) { WriteDefaultConfig(); f = fopen(CFG_FILE, "r"); }
    }
    else f = fopen(CFG_FILE, "r");
    if(!f) return;

    char line[256], sec[64] = "";
    while(fgets(line, sizeof(line), f))
    {
        char* s = line;
        while(*s == ' ' || *s == '\t') s++;
        size_t n = strlen(s);
        while(n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ')) s[--n] = 0;
        if(!*s || *s == ';' || *s == '#') continue;
        if(*s == '[')
        {
            char* e = strchr(s, ']');
            if(e) { *e = 0; strncpy(sec, s + 1, 63); sec[63] = 0; }
            continue;
        }
        char* eq = strchr(s, '=');
        if(!eq) continue;
        *eq = 0;
        const char* k = s;
        const char* v = eq + 1;

        if(reload && strcmp(sec, "Vest")) continue;

        if(!strcmp(sec, "Main"))
        {
            if(!strcmp(k, "Enabled")) cEnabled = atoi(v) != 0;
            else if(!strcmp(k, "Debug")) cDebug = atoi(v) != 0;
        }
        else if(!strcmp(sec, "Reaction"))
        {
            if(!strcmp(k, "ProtectPlayer")) cProtectPlayer = atoi(v) != 0;
            else if(!strcmp(k, "ProtectNpc")) cProtectNpc = atoi(v) != 0;
            else if(!strcmp(k, "Radius")) cRadius = (float)atof(v);
            else if(!strcmp(k, "OnlyNearest")) cOnlyNearest = atoi(v) != 0;
            else if(!strcmp(k, "MaxCops")) cMaxCops = atoi(v);
            else if(!strcmp(k, "ReactChance")) cReactChance = atoi(v);
            else if(!strcmp(k, "CooldownSec")) cCooldownSec = atoi(v);
        }
        else if(!strcmp(sec, "DriveBy"))
        {
            if(!strcmp(k, "Enabled")) cDriveBy = atoi(v) != 0;
            else if(!strcmp(k, "Style")) cDriveByStyle = atoi(v);
        }
        else if(!strcmp(sec, "Vest"))
        {
            if(!reload && !strcmp(k, "Enabled")) cVest = atoi(v) != 0;
            else if(!reload && (!strcmp(k, "Model1") || !strcmp(k, "ModelId"))) cVestModel1 = atoi(v);
            else if(!reload && !strcmp(k, "Model2")) cVestModel2 = atoi(v);
            else if(!strcmp(k, "Chance")) cVestChance = atoi(v);
            else if(!strcmp(k, "BoneMatrix")) cVBoneMat = atoi(v) != 0;
            else if(!strcmp(k, "BoneFollow")) cVFollow = atoi(v) != 0;
            else if(!strcmp(k, "Bone")) cVBone = atoi(v);
            else if(!strcmp(k, "Bone2")) cVBone2 = atoi(v);
            else if(!strcmp(k, "BoneBlend")) cVBlend = (float)atof(v);
            else if(!strcmp(k, "OffsetX")) cVOffX = (float)atof(v);
            else if(!strcmp(k, "OffsetY")) cVOffY = (float)atof(v);
            else if(!strcmp(k, "OffsetZ")) cVOffZ = (float)atof(v);
            else if(!strcmp(k, "RotX")) cVRotX = (float)atof(v);
            else if(!strcmp(k, "RotY")) cVRotY = (float)atof(v);
            else if(!strcmp(k, "RotZ")) cVRotZ = (float)atof(v);
            else if(!strcmp(k, "ScaleX")) cVScX = (float)atof(v);
            else if(!strcmp(k, "ScaleY")) cVScY = (float)atof(v);
            else if(!strcmp(k, "ScaleZ")) cVScZ = (float)atof(v);
        }
        else if(!strcmp(sec, "Crime"))
        {
            if(!strcmp(k, "Enabled")) cCrimeRules = atoi(v) != 0;
            else if(!strcmp(k, "IgnoreCrimeAgainst")) ParseList(v, cIgnore);
            else if(!strcmp(k, "CareCrimeAgainst")) ParseList(v, cCare);
        }
    }
    fclose(f);
    if(cRadius < 1.0f) cRadius = 30.0f;
    if(cMaxCops < 1) cMaxCops = 1;
    if(cMaxCops > 16) cMaxCops = 16;
    if(cOnlyNearest) cMaxCops = 1;
    if(cReactChance < 0) cReactChance = 0;
    if(cReactChance > 100) cReactChance = 100;
    if(cCooldownSec < 0) cCooldownSec = 0;
    if(cVestChance < 0) cVestChance = 0;
    if(cVestChance > 100) cVestChance = 100;
    if(cVBone < 0 || cVBone > 60) cVBone = 3;
    cVBlend = ClampF(cVBlend, 0.0f, 1.0f);
    cVScX = ClampF(cVScX, 0.1f, 3.0f);
    cVScY = ClampF(cVScY, 0.1f, 3.0f);
    cVScZ = ClampF(cVScZ, 0.1f, 3.0f);
    vestScaleOn = (fabsf(cVScX - 1.0f) > 0.001f || fabsf(cVScY - 1.0f) > 0.001f || fabsf(cVScZ - 1.0f) > 0.001f);
}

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

static bool InVehPool(uintptr_t p)
{
    if(!pVehPoolVar || !p || (p & 3)) return false;
    uintptr_t pool = *(uintptr_t*)pVehPoolVar;
    if(!pool) return false;
    uintptr_t objs = *(uintptr_t*)pool;
    int size = *(int*)(pool + 8);
    if(!objs || size <= 0) return false;
    return p >= objs && p < objs + (uintptr_t)size * 0x1000;
}

static bool VehHasPed(uintptr_t v, uintptr_t ped)
{
    for(int off = 0x100; off < 0x600; off += 4)
        if(*(uintptr_t*)(v + off) == ped) return true;
    return false;
}

static int FindVehOff(uintptr_t ped)
{
    for(int off = 0x200; off < 0x700; off += 4)
    {
        uintptr_t p = *(uintptr_t*)(ped + off);
        if(InVehPool(p) && VehHasPed(p, ped)) return off;
    }
    return -1;
}

static bool CopInVehicle(uintptr_t cop)
{
    if(vehOff < 0) return false;
    uintptr_t v = *(uintptr_t*)(cop + vehOff);
    return InVehPool(v) && VehHasPed(v, cop);
}

static void AssignKill(uintptr_t cop, uintptr_t atk, bool inVeh)
{
    uintptr_t intel = *(uintptr_t*)(cop + intelOff);
    if(!intel) return;
    void* task;
    if(inVeh && cDriveBy && DriveByCtor)
    {
        task = TaskNew(0x100);
        DriveByCtor(task, (void*)atk, NULL, 70.0f, 70, (signed char)cDriveByStyle, false);
    }
    else
    {
        task = TaskNew(0x80);
        KillCtor(task, (void*)atk, -1, 0, 0, 0, 1);
    }
    AddResp((void*)intel, task, false);
}

struct AtkCd { uintptr_t a; unsigned f; };
AtkCd cds[16];
int cdIdx = 0;

static bool OnCooldown(uintptr_t atk)
{
    unsigned lim = (unsigned)cCooldownSec * FPS_EST;
    for(int i = 0; i < 16; i++)
    {
        if(cds[i].a == atk)
        {
            if(gFrame - cds[i].f < lim) return true;
            cds[i].f = gFrame;
            return false;
        }
    }
    cds[cdIdx].a = atk;
    cds[cdIdx].f = gFrame;
    cdIdx = (cdIdx + 1) % 16;
    return false;
}

struct Cand { uintptr_t cop; float d2; bool inVeh; };

static void SendCops(uintptr_t victim, uintptr_t atk)
{
    if(intelOff < 0) return;
    if(OnCooldown(atk)) return;
    if(cReactChance < 100 && (rand() % 100) >= cReactChance)
    {
        if(cDebug && logCount < 40) { logCount++; file_log.Write("skip: ReactChance"); }
        return;
    }

    float vp[3];
    if(!PosOf(victim, vp)) return;

    uintptr_t pool = *(uintptr_t*)pPedPoolVar;
    if(!pool) return;
    unsigned char* map = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);

    Cand cand[48];
    int nc = 0;
    float r2 = cRadius * cRadius;

    for(int i = 0; i < size && nc < 48; i++)
    {
        if(map[i] & 0x80) continue;
        uintptr_t cop = (uintptr_t)GetPed((i << 8) | map[i]);
        if(!cop || cop == victim || cop == atk) continue;
        if(!IsCop(ModelOf(cop))) continue;

        float cp[3];
        if(!PosOf(cop, cp)) continue;
        float dx = cp[0] - vp[0], dy = cp[1] - vp[1];
        float d2 = dx * dx + dy * dy;
        if(d2 > r2) continue;
        cand[nc].cop = cop;
        cand[nc].d2 = d2;
        cand[nc].inVeh = CopInVehicle(cop);
        nc++;
    }

    int assigned = 0, driveby = 0;
    while(assigned < cMaxCops && nc > 0)
    {
        int b = 0;
        for(int i = 1; i < nc; i++) if(cand[i].d2 < cand[b].d2) b = i;
        AssignKill(cand[b].cop, atk, cand[b].inVeh);
        if(cand[b].inVeh && cDriveBy && DriveByCtor) driveby++;
        cand[b] = cand[nc - 1];
        nc--;
        assigned++;
    }
    if(cDebug && logCount < 40)
    {
        logCount++;
        file_log.Write("reaksi: korban=%d penyerang=%d polisi=%d driveby=%d",
                       ModelOf(victim), ModelOf(atk), assigned, driveby);
    }
}

struct Vest { uintptr_t cop; void* obj; CVec last; };
Vest vests[32];
int nVest = 0;

static bool ObjValid(void* o)
{
    if(!o || ((uintptr_t)o & 3)) return false;
    if(IsObjValid && !IsObjValid(o)) return false;
    int m = ModelOf((uintptr_t)o);
    for(int i = 0; i < vestPoolN; i++) if(vestPool[i] == m) return true;
    return false;
}

static void KillObj(void* obj)
{
    if(!ObjValid(obj))
    {
        if(cDebug && logCount < 40) { logCount++; file_log.Write("rompi: objek sudah dibuang game, tidak dihapus lagi"); }
        return;
    }
    WorldRemove(obj);
    ObjDelete(obj);
}

static void RemoveVestAt(int i)
{
    if(vests[i].obj) KillObj(vests[i].obj);
    vests[i] = vests[nVest - 1];
    nVest--;
}

static int ActiveVests()
{
    int c = 0;
    for(int i = 0; i < nVest; i++) if(vests[i].obj) c++;
    return c;
}

static void NoCollision(void* obj)
{
    uint32_t* fl = (uint32_t*)((uintptr_t)obj + 0x1C);
    if((*fl & 0x81) == 0x81) *fl &= ~1u;
}

static inline bool BoneMode() { return cVBoneMat && boneFns; }

static unsigned long HashFile()
{
    FILE* f = fopen(CFG_FILE, "rb");
    if(!f) return 0;
    unsigned long h = 5381;
    int c;
    while((c = fgetc(f)) != EOF) h = h * 33 + (unsigned)c;
    fclose(f);
    return h;
}

static void CheckReload()
{
    if((gFrame % 20) != 0) return;
    unsigned long h = HashFile();
    if(h == 0 || h == cfgHash) return;
    cfgHash = h;
    LoadConfig(true);
    for(int i = 0; i < nVest; i++)
    {
        vests[i].last.x = 1e9f;
        vests[i].last.y = 1e9f;
        vests[i].last.z = 1e9f;
    }
    file_log.Write("config rompi dimuat ulang: mode=%s bone=%d/%d blend=%.2f off=%.2f %.2f %.2f rot=%.2f %.2f %.2f scale=%.2f %.2f %.2f",
                   BoneMode() ? "matriks-tulang" : "lama",
                   cVBone, cVBone2, cVBlend, cVOffX, cVOffY, cVOffZ,
                   cVRotX, cVRotY, cVRotZ, cVScX, cVScY, cVScZ);
}

static bool VestOffset(uintptr_t cop, CVec* out)
{
    if(!cVFollow || !BonePos) return false;
    if(!*(uintptr_t*)(cop + 0x18)) return false;
    uintptr_t m = *(uintptr_t*)(cop + 0x14);
    if(!m) return false;

    CVec b = { 0, 0, 0 };
    BonePos((void*)cop, &b, (unsigned)cVBone, false);

    if(cVBone2 >= 0 && cVBone2 <= 60)
    {
        CVec b2 = { 0, 0, 0 };
        BonePos((void*)cop, &b2, (unsigned)cVBone2, false);
        b.x += (b2.x - b.x) * cVBlend;
        b.y += (b2.y - b.y) * cVBlend;
        b.z += (b2.z - b.z) * cVBlend;
    }

    float dx = b.x - *(float*)(m + 0x30);
    float dy = b.y - *(float*)(m + 0x34);
    float dz = b.z - *(float*)(m + 0x38);
    float* r = (float*)m;
    float* u = (float*)(m + 0x10);
    float* a = (float*)(m + 0x20);

    out->x = dx * r[0] + dy * r[1] + dz * r[2] + cVOffX;
    out->y = dx * u[0] + dy * u[1] + dz * u[2] + cVOffY;
    out->z = dx * a[0] + dy * a[1] + dz * a[2] + cVOffZ;

    if(fabsf(out->x) > 3.0f || fabsf(out->y) > 3.0f || fabsf(out->z) > 3.0f) return false;
    return true;
}

static void SetupVest()
{
    if(!cVest) return;
    if(!ObjCreate || !WorldAdd || !WorldRemove || !ObjDelete || !AttachEnt || !ReqModel || !LoadAllModels)
    {
        file_log.Write("rompi: simbol tidak lengkap");
        return;
    }
    vestPoolN = 0;
    int cand[2] = { cVestModel1, cVestModel2 };
    for(int i = 0; i < 2; i++)
    {
        if(cand[i] > 0 && cand[i] <= 19999)
        {
            ReqModel(cand[i], 2);
            vestPool[vestPoolN++] = cand[i];
            file_log.Write("rompi: model %d diminta", cand[i]);
        }
    }
    if(vestPoolN == 0) { file_log.Write("rompi: tidak ada model valid"); return; }
    LoadAllModels(false);
    vestReady = true;
    file_log.Write("rompi: bonematrix=%d (fns=%d) follow=%d bone=%d/%d bonepos=%d objvalid=%d scale=%d updrw=%d updframe=%d",
                   cVBoneMat, boneFns, cVFollow, cVBone, cVBone2, BonePos != NULL, IsObjValid != NULL,
                   vestScaleOn, MatUpdateRW != NULL, UpdRwFrame != NULL);
}

static void FollowVests()
{
    uintptr_t pool = *(uintptr_t*)pPedPoolVar;
    if(!pool) return;
    unsigned char* map = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);

    uintptr_t valid[256];
    int nv = 0;
    for(int i = 0; i < size && nv < 256; i++)
    {
        if(map[i] & 0x80) continue;
        uintptr_t p = (uintptr_t)GetPed((i << 8) | map[i]);
        if(p) valid[nv++] = p;
    }

    CVec rot = { cVRotX, cVRotY, cVRotZ };
    for(int i = nVest - 1; i >= 0; i--)
    {
        uintptr_t cop = vests[i].cop;
        bool ok = false;
        for(int j = 0; j < nv; j++) if(valid[j] == cop) { ok = true; break; }
        if(!ok || !IsCop(ModelOf(cop))) { RemoveVestAt(i); continue; }

        if(!vests[i].obj) continue;

        if(!ObjValid(vests[i].obj))
        {
            vests[i].obj = NULL;
            if(cDebug && logCount < 40) { logCount++; file_log.Write("rompi: objek dibuang game, dilepas dari daftar"); }
            continue;
        }

        if(CopInVehicle(cop))
        {
            KillObj(vests[i].obj);
            vests[i].obj = NULL;
            continue;
        }

        if(BoneMode()) continue;

        CVec off;
        if(!VestOffset(cop, &off)) off = { cVOffX, cVOffY, cVOffZ };
        float d = fabsf(off.x - vests[i].last.x) + fabsf(off.y - vests[i].last.y) + fabsf(off.z - vests[i].last.z);
        if(d < 0.01f) continue;
        AttachEnt(vests[i].obj, (void*)cop, off, rot);
        NoCollision(vests[i].obj);
        vests[i].last = off;
    }
}

static void DiscoverVests()
{
    uintptr_t pool = *(uintptr_t*)pPedPoolVar;
    if(!pool) return;
    unsigned char* map = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);
    int active = ActiveVests();

    for(int i = 0; i < size && nVest < 32; i++)
    {
        if(map[i] & 0x80) continue;
        uintptr_t cop = (uintptr_t)GetPed((i << 8) | map[i]);
        if(!cop || !IsCop(ModelOf(cop))) continue;

        bool known = false;
        for(int j = 0; j < nVest; j++) if(vests[j].cop == cop) { known = true; break; }
        if(known) continue;

        void* obj = NULL;
        CVec off = { cVOffX, cVOffY, cVOffZ };
        if(active < MAX_ACTIVE_VESTS && !CopInVehicle(cop) && (rand() % 100) < cVestChance)
        {
            int mdl = vestPool[rand() % vestPoolN];
            obj = ObjCreate(mdl, false);
            if(obj)
            {
                WorldAdd(obj);
                CVec rot = { cVRotX, cVRotY, cVRotZ };
                if(BoneMode())
                {
                    off = { 0, 0, 0 };
                    rot = { 0, 0, 0 };
                }
                else
                {
                    CVec bo;
                    if(VestOffset(cop, &bo)) off = bo;
                }
                AttachEnt(obj, (void*)cop, off, rot);
                NoCollision(obj);
                active++;
                if(cDebug && logCount < 40)
                {
                    logCount++;
                    file_log.Write("rompi model %d ke polisi %d off=%.2f %.2f %.2f",
                                   mdl, ModelOf(cop), off.x, off.y, off.z);
                }
            }
        }
        vests[nVest].cop = cop;
        vests[nVest].obj = obj;
        vests[nVest].last = off;
        nVest++;
    }
}

static void ScaleAxis(float* v, float s)
{
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if(l < 1e-4f) return;
    float k = s / l;
    v[0] *= k; v[1] *= k; v[2] *= k;
}

static bool ApplyBoneMatrix(uintptr_t obj, uintptr_t cop)
{
    uintptr_t clump = *(uintptr_t*)(cop + 0x18);
    if(!clump) return false;
    void* hier = GetHier((void*)clump);
    if(!hier) return false;
    int idx = HierIdx(hier, cVBone);
    if(idx < 0 || idx > 64) return false;
    void* arr = GetMatArr(hier);
    if(!arr) return false;
    float* B = (float*)((uintptr_t)arr + (uintptr_t)idx * 0x40);
    float* m = *(float**)(obj + 0x14);
    if(!m) return false;

    const float d2r = 0.0174532925f;
    float cx = cosf(cVRotX * d2r), sx = sinf(cVRotX * d2r);
    float cy = cosf(cVRotY * d2r), sy = sinf(cVRotY * d2r);
    float cz = cosf(cVRotZ * d2r), sz = sinf(cVRotZ * d2r);
    float c0[3] = { cz*cy, sz*cy, -sy };
    float c1[3] = { cz*sy*sx - sz*cx, sz*sy*sx + cz*cx, cy*sx };
    float c2[3] = { cz*sy*cx + sz*sx, sz*sy*cx - cz*sx, cy*cx };
    float off[3] = { cVOffX, cVOffY, cVOffZ };

    const float* cs[4] = { c0, c1, c2, off };
    float r[3], u[3], a[3], p[3];
    float* outs[4] = { r, u, a, p };
    for(int k = 0; k < 4; k++)
    {
        const float* v = cs[k];
        outs[k][0] = v[0]*B[0] + v[1]*B[4] + v[2]*B[8];
        outs[k][1] = v[0]*B[1] + v[1]*B[5] + v[2]*B[9];
        outs[k][2] = v[0]*B[2] + v[1]*B[6] + v[2]*B[10];
    }
    for(int i = 0; i < 3; i++) { r[i] *= cVScX; u[i] *= cVScY; a[i] *= cVScZ; }
    float pos[3] = { B[12] + p[0], B[13] + p[1], B[14] + p[2] };

    for(int pass = 0; pass < 2; pass++)
    {
        float* t = m;
        if(pass == 1)
        {
            t = *(float**)((uintptr_t)m + 0x40);
            if(!t) break;
        }
        t[0] = r[0]; t[1] = r[1]; t[2] = r[2];
        t[4] = u[0]; t[5] = u[1]; t[6] = u[2];
        t[8] = a[0]; t[9] = a[1]; t[10] = a[2];
        t[12] = pos[0]; t[13] = pos[1]; t[14] = pos[2];
        if(pass == 1)
        {
            unsigned* fl = (unsigned*)(t + 3);
            *fl = (*fl & ~0x20003u) | 1u;
        }
    }
    if(UpdRwFrame) UpdRwFrame((void*)obj);
    return true;
}

static bool boneModeLogged = false, boneModeFailLogged = false;

DECL_HOOKv(ObjPreRender, void* self)
{
    ObjPreRender(self);
    if(!vestReady || !self) return;

    uintptr_t o = (uintptr_t)self;
    int m = ModelOf(o);
    bool mine = false;
    for(int i = 0; i < vestPoolN; i++) if(vestPool[i] == m) { mine = true; break; }
    if(!mine) return;

    if(BoneMode())
    {
        for(int i = 0; i < nVest; i++)
        {
            if(vests[i].obj != self) continue;
            if(ApplyBoneMatrix(o, vests[i].cop))
            {
                if(!boneModeLogged) { boneModeLogged = true; file_log.Write("rompi: matriks tulang dipakai"); }
                return;
            }
            if(!boneModeFailLogged) { boneModeFailLogged = true; file_log.Write("rompi: matriks tulang gagal, fallback"); }
            break;
        }
    }

    if(!vestScaleOn) return;
    uintptr_t mat = *(uintptr_t*)(o + 0x14);
    if(!mat) return;
    ScaleAxis((float*)mat, cVScX);
    ScaleAxis((float*)(mat + 0x10), cVScY);
    ScaleAxis((float*)(mat + 0x20), cVScZ);
    if(MatUpdateRW) MatUpdateRW((void*)mat);
    if(UpdRwFrame) UpdRwFrame(self);
}

DECL_HOOKv(PlayerDamage, void* self, void* ev)
{
    PlayerDamage(self, ev);
    if(!cEnabled || !cProtectPlayer) return;

    uintptr_t player = *(uintptr_t*)pPlayers;
    if(!player || (uintptr_t)self != player) return;

    uintptr_t atk = (uintptr_t)GetSource(ev);
    if(!atk || atk == player || !InPedPool(atk) || IsCop(ModelOf(atk))) return;

    if(intelOff < 0) intelOff = FindIntelOff(player);
    SendCops(player, atk);
}

DECL_HOOK(bool, EventDamage_AffectsPed, void* self, void* ped)
{
    bool r = EventDamage_AffectsPed(self, ped);
    if(!r || !cEnabled || !cProtectNpc) return r;

    uintptr_t player = *(uintptr_t*)pPlayers;
    uintptr_t vic = (uintptr_t)ped;
    if(!player || !vic || vic == player) return r;

    uintptr_t atk = (uintptr_t)GetSource(self);
    if(!atk || atk == player || atk == vic || IsCop(ModelOf(atk))) return r;
    if(!InPedPool(vic) || !InPedPool(atk)) return r;

    SendCops(vic, atk);
    return r;
}

DECL_HOOK(bool, PoliceDontCare, int type)
{
    bool r = PoliceDontCare(type);
    if(!cEnabled || !cCrimeRules || type < 0 || type >= 64) return r;
    if(cCare[type]) return false;
    if(cIgnore[type]) return true;
    return r;
}

DECL_HOOKv(TimerUpdate)
{
    TimerUpdate();
    gFrame++;

    uintptr_t player = *(uintptr_t*)pPlayers;
    if(!player) return;

    if(vehOff < 0 && cDriveBy && DriveByCtor && (gFrame % 60) == 0)
    {
        int o = FindVehOff(player);
        if(o >= 0)
        {
            vehOff = o;
            file_log.Write("offset vehicle ketemu: %d", vehOff);
        }
    }

    if(vestReady && cEnabled)
    {
        CheckReload();
        FollowVests();
        if((gFrame % 30) == 0) DiscoverVests();
    }

    if(diagDone || gFrame < 300) return;
    diagDone = true;

    float p[3] = {0, 0, 0};
    bool ok = PosOf(player, p);
    intelOff = FindIntelOff(player);
    file_log.Write("== DIAGNOSTIK ==");
    file_log.Write("model CJ (harus 0): %d", ModelOf(player));
    file_log.Write("pos ok=%d x=%.1f y=%.1f z=%.1f", ok, p[0], p[1], p[2]);
    file_log.Write("offset intelligence: %d", intelOff);
    file_log.Write("driveby ctor ada=%d, pool kendaraan ada=%d", DriveByCtor != NULL, pVehPoolVar != 0);
    file_log.Write("config: enabled=%d player=%d npc=%d radius=%.0f maxcops=%d chance=%d cd=%d driveby=%d style=%d crime=%d",
                   cEnabled, cProtectPlayer, cProtectNpc, cRadius, cMaxCops,
                   cReactChance, cCooldownSec, cDriveBy, cDriveByStyle, cCrimeRules);
    file_log.Write("rompi: enabled=%d model1=%d model2=%d chance=%d", cVest, cVestModel1, cVestModel2, cVestChance);
    SetupVest();
}

ON_MOD_LOAD()
{
    logger->SetTag("PluginKu");
    void* h = aml->GetLibHandle("libGTASA.so");
    if(!h) return;

    srand((unsigned)time(NULL));
    LoadConfig(false);
    cfgHash = HashFile();

    pPlayers      = aml->GetSym(h, "_ZN6CWorld7PlayersE");
    pPedPoolVar   = aml->GetSym(h, "_ZN6CPools11ms_pPedPoolE");
    pIntelPoolVar = aml->GetSym(h, "_ZN6CPools23ms_pPedIntelligencePoolE");
    pVehPoolVar   = aml->GetSym(h, "_ZN6CPools15ms_pVehiclePoolE");
    GetSource = (GetSource_t)aml->GetSym(h, "_ZNK12CEventDamage15GetSourceEntityEv");
    GetPed    = (GetPed_t)aml->GetSym(h, "_ZN6CPools6GetPedEi");
    TaskNew   = (TaskNew_t)aml->GetSym(h, "_ZN5CTasknwEj");
    KillCtor  = (KillCtor_t)aml->GetSym(h, "_ZN25CTaskComplexKillPedOnFootC2EP4CPedijjji");
    AddResp   = (AddResp_t)aml->GetSym(h, "_ZN16CPedIntelligence27AddTaskEventResponseNonTempEP5CTaskb");
    DriveByCtor = (DriveByCtor_t)aml->GetSym(h, "_ZN22CTaskSimpleGangDriveByC2EP7CEntityPK7CVectorfaab");
    ObjCreate = (ObjCreate_t)aml->GetSym(h, "_ZN7CObject6CreateEib");
    WorldAdd  = (Void1_t)aml->GetSym(h, "_ZN6CWorld3AddEP7CEntity");
    WorldRemove = (Void1_t)aml->GetSym(h, "_ZN6CWorld6RemoveEP7CEntity");
    ObjDelete = (Void1_t)aml->GetSym(h, "_ZN7CObjectD0Ev");
    AttachEnt = (Attach_t)aml->GetSym(h, "_ZN9CPhysical20AttachEntityToEntityEP7CEntity7CVectorS2_");
    ReqModel  = (Req_t)aml->GetSym(h, "_ZN10CStreaming12RequestModelEii");
    LoadAllModels = (LoadAll_t)aml->GetSym(h, "_ZN10CStreaming22LoadAllRequestedModelsEb");
    BonePos   = (BonePos_t)aml->GetSym(h, "_ZN4CPed15GetBonePositionER5RwV3djb");
    IsObjValid = (Valid_t)aml->GetSym(h, "_Z20IsObjectPointerValidP7CObject");
    MatUpdateRW = (Void1_t)aml->GetSym(h, "_ZNK7CMatrix8UpdateRWEv");
    UpdRwFrame = (Void1_t)aml->GetSym(h, "_ZN7CEntity13UpdateRwFrameEv");
    GetHier   = (GetHier_t)aml->GetSym(h, "_Z29GetAnimHierarchyFromSkinClumpP7RpClump");
    GetMatArr = (MatArr_t)aml->GetSym(h, "_Z30RpHAnimHierarchyGetMatrixArrayP16RpHAnimHierarchy");
    HierIdx   = (HierIdx_t)aml->GetSym(h, "_Z17RpHAnimIDGetIndexP16RpHAnimHierarchyi");
    boneFns = GetHier && GetMatArr && HierIdx && UpdRwFrame;
    uintptr_t pTimer = aml->GetSym(h, "_ZN6CTimer6UpdateEv");
    uintptr_t pObjPR = aml->GetSym(h, "_ZN7CObject9PreRenderEv");
    uintptr_t pDmg   = aml->GetSym(h, "_ZN10CPlayerPed36MakeGroupRespondToPlayerTakingDamageERK12CEventDamage");
    uintptr_t pAff   = aml->GetSym(h, "_ZNK12CEventDamage10AffectsPedEP4CPed");
    uintptr_t pCrime = aml->GetSym(h, "_ZN8CPedType39PoliceDontCareAboutCrimesAgainstPedTypeEi");

    if(!pPlayers || !pPedPoolVar || !pIntelPoolVar || !GetSource || !GetPed ||
       !TaskNew || !KillCtor || !AddResp || !pTimer || !pDmg)
    {
        file_log.Write("Ada simbol yang tidak ditemukan");
        return;
    }

    HOOK(TimerUpdate, pTimer);
    HOOK(PlayerDamage, pDmg);
    if(pAff) HOOK(EventDamage_AffectsPed, pAff);
    if(pCrime) HOOK(PoliceDontCare, pCrime);
    if(pObjPR) HOOK(ObjPreRender, pObjPR);
    file_log.Write("Plugin polisi siap (v2.5)");
}
