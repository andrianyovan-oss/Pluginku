#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>

MYMOD(com.andrian.pluginku, PluginKu, 1.1, Andrian)

FLogger file_log("log.txt");

uintptr_t pPlayers = 0;
int frameCount = 0;
bool sudahDiberi = false;

DECL_HOOKv(TimerUpdate)
{
    TimerUpdate();

    if(sudahDiberi) return;
    if(*(void**)pPlayers == nullptr) return; // pemain belum ada
    if(++frameCount < 200) return;           // tunggu sebentar

    *(int*)(pPlayers + 0xB8) += 1000000;     // uang (32-bit)
    sudahDiberi = true;
    file_log.Write("Uang berhasil ditambah!");
}

ON_MOD_LOAD()
{
    logger->SetTag("PluginKu");

    void* hGame = aml->GetLibHandle("libGTASA.so");
    if(!hGame) return;

    pPlayers = aml->GetSym(hGame, "_ZN6CWorld7PlayersE");
    uintptr_t pTimer = aml->GetSym(hGame, "_ZN6CTimer6UpdateEv");
    if(!pPlayers || !pTimer)
    {
        file_log.Write("Simbol game tidak ditemukan");
        return;
    }

    HOOK(TimerUpdate, pTimer);
    file_log.Write("Plugin uang siap!");
}
