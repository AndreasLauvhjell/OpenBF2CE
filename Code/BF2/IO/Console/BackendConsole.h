// [INFERRED] Header filename distinguishes this interface from io::Console.
#ifndef IO_CONSOLE_BACKENDCONSOLE_H
#define IO_CONSOLE_BACKENDCONSOLE_H
#include <list>
#include <string>
#include <utility>
namespace dice { namespace hfe { namespace console {
class Parser;
// Backend interface; LocalConsole's ELF vtable 0x088DCCE0 places destruction last.
class Console
{
public:
    // Enumerator names [INFERRED]; values follow Parser and InteractiveConsole dispatch.
    enum ResultType { Result = 0, Silent = 1, Error = 2, Echo = 3 };
    virtual bool connect(const std::string&, int, void (*)(const std::string&)) = 0;
    virtual bool disconnect() = 0;
    virtual bool isConnected() = 0;
    virtual ResultType executeLine(const std::string&, std::string&) = 0;
    virtual ResultType executeLine(const std::string&) = 0;
    virtual bool executeLines(const std::list<std::string>&,
                             std::list<std::pair<ResultType, std::string>>&) = 0;
    virtual bool executeLines(const std::list<std::string>&) = 0;
    virtual int autoComplete(const char*, const char*, std::list<std::string>&) = 0;
    virtual Parser* getParser() = 0;
    virtual ~Console() = default;
};
} } }
#endif
