// InteractiveConsole.cpp is attested by the ELF FILE symbol. Header placement [INFERRED].
#ifndef IO_CONSOLE_INTERACTIVECONSOLE_H
#define IO_CONSOLE_INTERACTIVECONSOLE_H

#include "Console.h"
#include "Parser.h"

namespace dice { namespace hfe { namespace console {
class Console;

// The original class is abstract: its vtable retains io::Console's unimplemented slots.
// It owns its backend allocation but borrows the parser obtained from that backend.
class InteractiveConsole : public io::Console
{
public:
    explicit InteractiveConsole(::dice::hfe::console::Console*);
    ~InteractiveConsole() override;
    void output(const std::string&) override;
    void autoCompletion();
    void executeLine(const std::string&, std::string&, bool, bool, bool, bool, bool) override;
    void executeLines(const std::list<std::string>&, std::list<std::string>&, bool, bool, bool) override;
    void updateAsciiKey(char) override;
    void updateGameInput(const io::GameInput&) override;
    void updateKeyMacros(const io::GameInput&) override;
    void getLines(int, std::vector<std::string>&) const override;
    void setPrompt(const std::string&);
    bool bindKeyToConsoleScript(int, const std::string&) override;
    void update(char, std::string&, std::vector<std::string>&) override;
    void setMaxHistorySize(int) override;
    void setMaxCommandHistorySize(int) override;

    bool run(const std::string&, const std::string&, const std::string&, const std::string&,
             const std::string&, const std::string&, const std::string&, const std::string&,
             const std::string&, std::string&) override;
    void setExitCallBack(void (*)(void*), void*) override;
    bool addVariable(const std::string&, const std::string&) override;
    bool addConstant(const std::string&, const std::string&) override;
    std::string listVariables(const std::string&) override;
    std::string listConstants(const std::string&) override;
    void setEchoErrors(bool) override;
    bool getEchoErrors() const override;
    void setEcho(bool) override;
    bool getEcho() const override;
    void setMaxLineSize(int) override;
    int getMaxLineSize() const override;
    int getMaxHistorySize() const override;
    int getMaxCommandHistorySize() const override;

private:
    std::deque<std::string> m_lines;          // ELF +8
    int m_maxHistorySize;                    // +0x30
    std::deque<std::string> m_commandHistory; // +0x34
    int m_maxCommandHistorySize;             // +0x5C
    int m_linesWritten;                      // +0x60
    char m_currentLineBuffer[256];           // +0x64..+0x163
    int m_maxLineSize, m_currentLineLength;   // +0x164, +0x168
    std::string m_prompt;                    // +0x16C
    int m_scrollPageSize, m_scrollPage, m_historyCursor; // +0x170..+0x178
    std::string m_keyBindings[12];           // +0x17C
    int m_autoComplLength;                   // +0x1AC
    bool m_autoComplNoDot;                   // +0x1B0
    int m_autoComplPresses;                  // +0x1B4
    bool m_pendingExtendedKey, m_echoErrors, m_echo; // +0x1B8..+0x1BA
    ::dice::hfe::console::Console* m_console; // +0x1BC, owned allocation
    Parser* m_parser;                       // +0x1C0, borrowed
};

} } }
#endif
