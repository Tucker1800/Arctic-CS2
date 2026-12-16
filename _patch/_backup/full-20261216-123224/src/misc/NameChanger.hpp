#pragma once
#include <string>

namespace name_changer {
    std::string Preview();
    void Set(std::string name, std::string tag, bool animateTag);

    using CommandSink = void(*)(const char*);
    void SetCommandSink(CommandSink sink);

    bool Install();
    void Uninstall();
    void Tick();
    bool installed();

    // Stage plus counters, for the popup and for the log.
    std::string Status();
}