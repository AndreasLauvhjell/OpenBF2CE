// Scoped declarations and argument parsing from Parser.cpp. Header placement [INFERRED].
#ifndef IO_CONSOLE_PARSER_H
#define IO_CONSOLE_PARSER_H

#include "../File/IFileSystem.h"
#include <list>
#include <map>
#include <sstream>
#include <string>

namespace dice { namespace hfe {
enum AccessType : int;
namespace console {

class Parser
{
public:
    Parser();
    ~Parser();
    bool incDepth();
    bool decDepth();
    bool exchangeConstant(const std::string&, std::string&);
    bool exchangeVariable(const std::string&, std::string&);
    std::string listVariables(const std::string& filter);
    std::string listConstants(const std::string& filter);
    bool exchangeVarsAndConsts(const std::string&, std::string&, std::string& error);
    bool setVariable(const std::string&, const std::string&);
    // Declarations never replace an existing value in the current scope.
    bool addVariable(const std::string&, const std::string&);
    bool addConstant(const std::string&, const std::string&);
    // Appends quoted text to the raw slot; unquoted extraction replaces it.
    // Only unquoted arguments at or above expandFrom are expanded.
    int getArgs(std::istringstream&, std::string* expanded, std::string* raw,
                int maxArgs, std::string& error, int expandFrom);
    bool calcBooleanExpr(const std::string&, const std::string&, const std::string&,
                         bool& result, std::string& error);

    // Returns the backend status: result (0), silent (1), error (2), or echo (3).
    int handleCommand(const std::string&, std::string&, AccessType);
    bool run(const std::string&, const std::string&, const std::string&,
             const std::string&, const std::string&, const std::string&,
             const std::string&, const std::string&, const std::string&, std::string&);

    struct Level
    {
        Level();
        void reset();
        std::map<std::string, std::string, NoCaseStringCompare> m_variables; // ELF +0
        std::map<std::string, std::string, NoCaseStringCompare> m_constants; // ELF +0xC
        // +0x18 is the loop-recording flag. +0x14 belongs to the constants map.
        bool m_recordingLoop;
        std::list<std::string> m_loopLines; // +0x1C
        int m_whileDepth;                  // +0x20
        std::string m_lhs, m_op, m_rhs;     // +0x24, +0x28, +0x2C
        int m_remDepth, m_noExecutionDepth; // +0x30, +0x34
        bool m_executing, m_branchTaken, m_ifOpen, m_elseSeen; // +0x38..+0x3B
        bool m_returning;                  // +0x3C
    };

private:
    friend class InteractiveConsole;
    // ELF InteractiveConsole::setExitCallBack 0x08456070 establishes both types.
    void (*m_exitCallBack)(void*);
    void* m_exitCallBackData;
    std::string m_currentScript; // ELF +8
    int m_currentScriptLine;     // ELF +0xC
    Level m_levels[10];          // ELF +0x10; each level is 0x40 in the original STL
    Level* m_currentLevel;       // ELF +0x290
    int m_depth;                // ELF +0x294
};

// Parser::handleCommand publishes this pointer before reading the command token.
extern Parser* currentParser;

} } }
#endif
