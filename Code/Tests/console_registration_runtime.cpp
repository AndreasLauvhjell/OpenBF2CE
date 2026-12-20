// [TEMP] [CHOSEN, not recovered] Inspect the actual image's static registrations.
// Metadata only: never call isActive/executors or enter the game entry point.
#include "../BF2/Core/ConsoleObjectMacro.h"
#include <cstdio>
#include <cstring>
#if DEDICATED
int bf2ToolObjectsUnusedMain(int, const char**, const char**);
#else
int bf2_fixture_unused_main(int, const char**);
#endif
int main(int argc, char** argv)
{
    // Keep the production entry's dependency graph in this strict link, so all
    // module-owned registration TUs are pulled from the engine archive.
#if DEDICATED
    auto volatile entry = &bf2ToolObjectsUnusedMain;
#else
    auto volatile entry = &bf2_fixture_unused_main;
#endif
    (void)entry;
    using namespace dice::hfe;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "+port") == 0 || std::strcmp(argv[i], "+noSound") == 0)
        {
            if (++i == argc) return 2;
            continue;
        }
        for (ConsoleObject* binding : consoleBindingList(argv[i]))
        {
            std::printf("%s\t%s\t%s\t%d\t%u\t%d\t%d\t%d\t%d\t", argv[i],
                binding->getObjectName(), binding->getFunctionName(), binding->getAccess(),
                unsigned(binding->getCategory()), binding->getType(), binding->getMinNoArgs(),
                binding->getMaxNoArgs(), int(binding->isDynamic()));
            for (int arg = 0; arg < binding->getMaxNoArgs(); ++arg)
                std::printf("%s%s", arg ? ";" : "", binding->getArgType(arg));
            std::putchar('\n');
        }
    }
}
