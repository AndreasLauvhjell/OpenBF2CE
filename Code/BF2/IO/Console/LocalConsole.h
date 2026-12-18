// Header placement [INFERRED]; LocalConsole.cpp is attested by ELF FILE symbols.
#ifndef IO_CONSOLE_LOCALCONSOLE_H
#define IO_CONSOLE_LOCALCONSOLE_H
#include "BackendConsole.h"
#include "Parser.h"
namespace dice { namespace hfe { namespace console {
// Local, always-connected backend. The parser follows the vptr at ELF +4.
class LocalConsole : public Console
{
public:
    bool connect(const std::string&, int, void (*)(const std::string&)) override;
    bool disconnect() override;
    bool isConnected() override;
    ResultType executeLine(const std::string&, std::string&) override;
    ResultType executeLine(const std::string&) override;
    bool executeLines(const std::list<std::string>&,
                      std::list<std::pair<ResultType, std::string>>&) override;
    bool executeLines(const std::list<std::string>&) override;
    int autoComplete(const char*, const char*, std::list<std::string>&) override;
    Parser* getParser() override;
    ~LocalConsole() override;
private:
    Parser m_parser;
};
} } }
#endif
