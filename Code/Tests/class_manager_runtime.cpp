// [TEMP] [CHOSEN, not recovered] Content-free singleton ownership and diagnostic observers.
// Original destructor: ELF 0x083BA540; BF2VoipServer.exe 0x0040C090.
#include "Core/ClassManager.h"
#include "Core/Debug.h"
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace dice::hfe;
namespace {
int checks = 0;
void require(bool value, const char* message)
{
    ++checks;
    if (!value) { std::fprintf(stderr, "FAIL %s\n", message); std::exit(1); }
}

struct Object : IBase
{
    ClassManager* manager = nullptr;
    IBase** global = nullptr;
    IBase** previousGlobal = nullptr;
    std::string name, previous;
    std::vector<std::string>* order = nullptr;
    unsigned int releases = 0;
    void addRef() override { std::abort(); }
    int getRef() override { return 1; }
    void* queryInterface(unsigned int) const override { std::abort(); }
    int release() override
    {
        ++releases;
        require(global && *global == this && manager->getSingleton(name) == this,
                "release precedes global clearing and singleton erasure");
        if (!previous.empty())
        {
            require(manager->getPrintableSingletonList().find("\n" + previous + "\n") == std::string::npos,
                    "the previous singleton row is erased before the next release");
            require(previousGlobal && !*previousGlobal, "the previous global is cleared before the next release");
        }
        if (name == "M")
        {
            const std::string rows = manager->getPrintableSingletonList();
            require(rows.find("\nY\n") == std::string::npos && rows.find("\nX\n") == std::string::npos &&
                    rows.find("\nNull\n") == std::string::npos,
                    "borrowed and null singleton rows are erased in descending name order too");
        }
        require(manager->getSimpleSingleton("borrowed") == order,
                "simple singleton storage remains alive during normal singleton release");
        order->push_back(name);
        return 0;
    }
};

struct Factory : ClassManager
{
    Object* next = nullptr;
    IBase* createInstance(unsigned int cid, unsigned int iid, IBase* outer) override
    {
        require(cid == 123 && iid == 1 && outer == nullptr, "singleton factory receives the registered IDs");
        Object* result = next;
        next = nullptr;
        return result;
    }
};

void ownership()
{
    std::vector<std::string> order;
    Object a, m, z, borrowed, unowned;
    IBase* aGlobal = nullptr;
    IBase* mGlobal = nullptr;
    IBase* zGlobal = nullptr;
    IBase* borrowedGlobal = &borrowed;
    IBase* unownedGlobal = &unowned;
    IBase* nullGlobal = nullptr;
    {
        Factory manager;
        a.manager = m.manager = z.manager = &manager;
        a.order = m.order = z.order = &order;
        a.global = &aGlobal; m.global = &mGlobal; z.global = &zGlobal;
        a.name = "A"; m.name = "M"; z.name = "Z";
        m.previous = "Z"; a.previous = "M";
        m.previousGlobal = &zGlobal; a.previousGlobal = &mGlobal;
        manager.registerSimpleSingleton("borrowed", &order);
        manager.registerSingleton({"A", &aGlobal, 1, 123, 1});
        require(aGlobal == nullptr, "flag 1 defers creation until initSingletons");
        manager.next = &a;
        manager.initSingletons();
        manager.next = &z;
        manager.registerSingleton({"Z", &zGlobal, 1, 123, 2});
        manager.next = &m;
        manager.registerSingleton({"M", &mGlobal, 1, 123, 3});
        manager.registerSingleton({"Y", &borrowedGlobal, 0, 0, 4});
        manager.registerSingleton({"X", &unownedGlobal, 0, 0, 0});
        manager.registerSingleton({"Null", &nullGlobal, 0, 0, 1});
        require(aGlobal == &a && mGlobal == &m && zGlobal == &z,
                "owning entries hold the constructed instances before destruction");
    }
    require(order == std::vector<std::string>({"Z", "M", "A"}),
            "destruction releases in reverse name order rather than registration order");
    require(a.releases == 1 && m.releases == 1 && z.releases == 1 &&
            !aGlobal && !mGlobal && !zGlobal && !nullGlobal,
            "flags 1, 2 and 3 release once and clear globals; null owned entries are accepted");
    require(borrowed.releases == 0 && unowned.releases == 0 &&
            borrowedGlobal == &borrowed && unownedGlobal == &unowned,
            "flags 4 and 0 erase registrations without releasing or clearing borrowed globals");
}

struct Server : IClassServer
{
    unsigned int refs = 1, releases = 0;
    void addRef() override { ++refs; }
    int getRef() override { return static_cast<int>(refs); }
    int release() override { ++releases; return static_cast<int>(--refs); }
    void* queryInterface(unsigned int) const override { std::abort(); }
    void getClassList(std::vector<ClassRegInfo>&) override {}
    void getSingletonList(std::vector<SingletonRegInfo>&) override {}
};

void diagnostic(DebugType type, const std::string& module, const std::string& file, int line,
                const std::string& expression, const std::string& message,
                const std::string& path, void* data)
{
    const bool matches = type == DebugTypeError && module == "Core" && file == "ClassManager.cpp" &&
        line == 32 && expression.empty() && path == "Core/ClassManager.cpp" && message ==
        "1 Server(s) not released, please run DEBUG build and check result again to find out location!";
    const char result = matches ? 'D' : '?';
    const int fd = *static_cast<int*>(data);
    if (write(fd, &result, 1) != 1) _exit(90);
}

void servers()
{
    Server clean;
    {
        ClassManager manager;
        manager.registerServer(&clean);
        manager.unregisterServer(&clean);
    }
    require(clean.refs == 1 && clean.releases == 1, "unregistered servers leave no destructor diagnostic");

    // A filtered Error permits the singleton cleanup; the server reference is not released here.
    Server leaked;
    Object owned;
    IBase* ownedGlobal = nullptr;
    std::vector<std::string> order;
    const bool wasOn = debugOn[DebugTypeError];
    turnOffAllDebug(DebugTypeError);
    {
        Factory manager;
        owned.manager = &manager; owned.global = &ownedGlobal;
        owned.name = "Owned"; owned.order = &order;
        manager.registerSimpleSingleton("borrowed", &order);
        manager.next = &owned;
        manager.registerSingleton({"Owned", &ownedGlobal, 1, 123, 2});
        manager.registerServer(&leaked);
    }
    require(leaked.refs == 2 && leaked.releases == 0,
            "a filtered leaked-server diagnostic does not release the registered server");
    require(owned.releases == 1 && !ownedGlobal,
            "a filtered leaked-server diagnostic continues through singleton cleanup");
    debugOn[DebugTypeError] = wasOn;

    int pipeFds[2];
    require(pipe(pipeFds) == 0, "diagnostic observation pipe opens");
    const pid_t child = fork();
    require(child >= 0, "diagnostic child starts");
    if (child == 0)
    {
        close(pipeFds[0]);
        const rlimit noCore = {0, 0};
        setrlimit(RLIMIT_CORE, &noCore);
        turnOnAllDebug(DebugTypeError);
        setDebugCallback(DebugTypeError, diagnostic, &pipeFds[1]);
        Server server;
        {
            ClassManager manager;
            manager.registerServer(&server);
        }
        _exit(91);
    }
    close(pipeFds[1]);
    char observed = 0;
    const ssize_t size = read(pipeFds[0], &observed, 1);
    close(pipeFds[0]);
    int status = 0;
    require(waitpid(child, &status, 0) == child, "diagnostic child completes");
    require(size == 1 && observed == 'D' && WIFSIGNALED(status) && WTERMSIG(status) == SIGABRT,
            "a leaked server emits the original Error before Debug aborts");
}
}

int main()
{
    ownership();
    servers();
    std::printf("class manager: %d checks passed\n", checks);
    return 0;
}
