#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/flogger.h>

MYMOD(com.andrian.pluginku, PluginKu, 1.0, Andrian)

FLogger file_log("log.txt");

ON_MOD_LOAD()
{
    logger->SetTag("PluginKu");
    file_log.Write("Plugin berhasil dimuat!");
}
