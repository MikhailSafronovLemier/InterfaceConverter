#include "EapStatusChecker.h"
#include "Logger.h"
#include <filesystem>
#include <fstream>
#include <vector>
#include <cstdio>

static std::string firstEthernet()
{
    for (const auto& entry : std::filesystem::directory_iterator("/sys/class/net"))
    {
        const std::string name = entry.path().filename();
        if (name == "lo") continue;
        std::ifstream flag(entry.path() / "flags");
        uint64_t f = 0;
        if (flag >> f)
            if (f & 0x1) return name; 
    }
    return {};
}

bool checkEapStatus()
{
    const std::string ifname = firstEthernet();
    if (ifname.empty()) { logRequest("[EAP-CHK] no wired interface up"); return false; }

    char buf[256] = {};
    snprintf(buf, sizeof(buf), "wpa_cli -i %s status 2>/dev/null | grep -E \"^(wpa_state|eap)=\"", ifname.c_str());

    std::string out;
    {
        FILE* p = popen(buf, "r");
        if (!p) { logRequest("[EAP-CHK] popen errno"); return false; }
        char line[128];
        while (fgets(line, sizeof(line), p)) out += line;
        pclose(p);
    }

    logRequest("[EAP-CHK] " + ifname + " status:\n" + out);

    return out.find("wpa_state=COMPLETED") != std::string::npos &&
           out.find("eap=TLS")               != std::string::npos;
}