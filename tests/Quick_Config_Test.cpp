#include "src/settings/Settings.hpp"
#include "src/menu/Menu_State.hpp"
#include <cassert>
#include <chrono>
#include <cstdlib>
#include <cstdio>
int main(){
 namespace fs=std::filesystem;
 using namespace arctic_settings;
 using namespace arctic_menu;
 const auto directory=fs::temp_directory_path()/("arctic-quick-config-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
#ifdef _WIN32
 _putenv_s("ARCTIC_CONFIG_DIR",directory.string().c_str());
#else
 setenv("ARCTIC_CONFIG_DIR",directory.c_str(),1);
#endif
 const auto initial=CaptureConfig();
 aimSettings.fov=23;espEnabled=true;aimSettings.targetLock=true;
 espBoxStyle=2;espBarStyle=2;espSnapStyle=1;espBarValues=true;
 chamsMode=8;
 triggerSettings.enabled=true;triggerSettings.key=ImGuiKey_V;triggerSettings.mode=1;triggerSettings.delay=175.f;
 const auto alternate=CaptureConfig();
 assert(WriteConfigFile(directory/"Alpha.json",initial));
 assert(WriteConfigFile(directory/"Bravo.json",alternate));
 assert(WriteConfigFile(directory/"Broken.json",ConfigJson::object()));
 auto legacy=alternate;legacy["settings"].erase("aim.targetLock");
 for(const char* key:{"espBoxStyle","espBarStyle","espSnapStyle","espBarValues"})legacy["settings"].erase(key);
 assert(ApplyConfig(legacy));assert(!aimSettings.targetLock);
 assert(espBoxStyle==0 && espBarStyle==0 && espSnapStyle==0 && !espBarValues);
 auto removedChams=alternate;
 removedChams["settings"]["chamsMode"]=12;
 removedChams["settings"]["particleChams"]=true;
 removedChams["settings"]["chamsAnimation"]=3;
 assert(ApplyConfig(removedChams));assert(chamsMode==0);
 assert(!CaptureConfig()["settings"].contains("particleChams"));
 auto legacyAim=alternate;
 legacyAim["settings"].erase("aim.hitboxes");legacyAim["settings"]["aim.bone"]=2;
 for(const char* key:{"aim.humanisation","aim.recoilX","aim.recoilY"})legacyAim["settings"].erase(key);
 assert(ApplyConfig(legacyAim) && aimSettings.hitboxes==4 && aimSettings.humanisation==0.f);
 auto multipleHitboxes=alternate;multipleHitboxes["settings"]["aim.hitboxes"]=5;
 assert(ApplyConfig(multipleHitboxes) && aimSettings.hitboxes==5);
 auto legacyTrigger=alternate;
 legacyTrigger["settings"].erase("trigger.enabled");
 legacyTrigger["settings"].erase("trigger.key");legacyTrigger["settings"].erase("trigger.mode");
 assert(ApplyConfig(legacyTrigger));assert(!triggerSettings.enabled && triggerSettings.key==ImGuiKey_MouseX2 && triggerSettings.mode==0);
 auto invalidTrigger=alternate;invalidTrigger["settings"]["trigger.mode"]=2;
 assert(!ApplyConfig(invalidTrigger));
 RefreshConfigs();assert(configNames.size()==3);
 assert(LoadConfig("Alpha"));assert(CaptureConfig()==initial && selectedConfig=="Alpha");
 assert(LoadConfig("Bravo"));assert(CaptureConfig()==alternate && selectedConfig=="Bravo");
 assert(std::string(configName)=="Bravo");
 auto invalidStyle=alternate;invalidStyle["settings"]["espBarStyle"]=3;
 assert(!ApplyConfig(invalidStyle));assert(CaptureConfig()==alternate);
 invalidStyle=alternate;invalidStyle["settings"]["chamsMode"]=13;
 assert(!ApplyConfig(invalidStyle));assert(CaptureConfig()==alternate);
 assert(!LoadConfig("Broken"));assert(CaptureConfig()==alternate && selectedConfig=="Bravo");
 assert(!LoadConfig("Missing"));assert(CaptureConfig()==alternate && selectedConfig=="Bravo");
 assert(!LoadConfig("../outside"));assert(CaptureConfig()==alternate && selectedConfig=="Bravo");
 fs::remove_all(directory);
#ifdef _WIN32
 _putenv_s("ARCTIC_CONFIG_DIR","");
#else
 unsetenv("ARCTIC_CONFIG_DIR");
#endif
 std::puts("PASS: quick config switching, selected-name sync and atomic failure handling");
}
