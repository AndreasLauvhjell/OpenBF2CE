// [TEMP] [CHOSEN, not recovered] 25 cases from ELF 0x0812E690's prefix branches.
#include "punkbuster_hook_seam.h"
#include <cstdio>
static int serverTraps, clientTraps;
void PbServerTrapConsole(char*, int) { ++serverTraps; }
void PbClientTrapConsole(char*, int) { ++clientTraps; }
int main()
{
    struct Case { const char* text; int length; bool handled; int server; int client; };
    const Case cases[] = {
        {"",0,false,0,0}, {"p",1,false,0,0}, {"pb",2,false,0,0},
        {"PB",2,false,0,0}, {"pbsv_ver",8,false,0,0}, {"PX_",3,false,0,0},
        {"XP_",3,false,0,0}, {"PBX",3,false,0,0}, {"PB ",3,false,0,0},
        {"pb_",3,true,0,1}, {"PB_",3,true,0,1}, {"pB_",3,true,0,1},
        {"Pb_",3,true,0,1}, {"pb_s",4,true,0,1}, {"pb_sv",5,true,0,1},
        {"pb_sv_",6,true,1,0}, {"PB_SV_",6,true,1,0}, {"pB_sV_",6,true,1,0},
        {"pb_sv_ban",9,true,1,0}, {"PB_SCREEN",9,true,0,1}, {"pb_sx_",6,true,0,1},
        {"pb_xv_",6,true,0,1}, {"pb_svx",6,true,0,1}, {"pb_sv_",5,true,0,1},
        {"pb_sv_",2,false,0,0}
    };
    for (const Case& c : cases) {
        serverTraps = clientTraps = 0;
        const bool handled = bf2TestHandleCommandHookPB(c.text, c.length);
        if (handled != c.handled || serverTraps != c.server || clientTraps != (DEDICATED ? 0 : c.client)) {
            std::fprintf(stderr, "hook case failed: %s length %d\n", c.text, c.length);
            return 1;
        }
    }
    std::puts("punkbuster_hook: 25 cases passed");
    return 0;
}
