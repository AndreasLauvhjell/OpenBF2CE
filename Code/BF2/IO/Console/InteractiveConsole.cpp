// InteractiveConsole.cpp is attested by the original ELF FILE symbol. Directory [INFERRED].
#include "InteractiveConsole.h"
#include "BackendConsole.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

namespace dice { namespace hfe { namespace console {

// ELF 0x08452960 / 0x08452B00. Paging and history cursors remain unwritten.
InteractiveConsole::InteractiveConsole(::dice::hfe::console::Console* backend)
    : m_maxHistorySize(1024), m_maxCommandHistorySize(10), m_linesWritten(0),
      m_maxLineSize(77), m_currentLineLength(0), m_prompt("> "), m_scrollPageSize(8),
      m_autoComplLength(10000), m_autoComplNoDot(false), m_autoComplPresses(0),
      m_pendingExtendedKey(false), m_echoErrors(true), m_echo(true), m_console(backend)
{
    m_parser = backend->getParser();
    m_consoleActive = false;
    m_currentLineBuffer[0] = '\0';
}

// ELF 0x08452CA0 / 0x08452F20 / 0x084531A0. The backend is deallocated directly,
// without a virtual destructor call; strings and deques then destruct in reverse order.
InteractiveConsole::~InteractiveConsole()
{
    ::operator delete(m_console);
}

// ELF 0x08453430. Empty lines are dropped; wrapping retains a leading continuation space.
void InteractiveConsole::output(const std::string& text)
{
    int position = -1;
    char line[140];
    do
    {
        ++position;
        int length = 0;
        while (text.c_str()[position] != '\0' && text.c_str()[position] != '\n')
        {
            line[length++] = text.c_str()[position++];
            if (length > m_maxLineSize)
            {
                line[length] = '\0';
                if (m_lines.size() >= static_cast<unsigned int>(m_maxHistorySize))
                    m_lines.pop_front();
                m_lines.push_back(std::string(line));
                ++m_linesWritten;
                length = 1;
                line[0] = ' ';
            }
        }
        line[length] = '\0';
        if (length != 0)
        {
            if (m_lines.size() >= static_cast<unsigned int>(m_maxHistorySize))
                m_lines.pop_front();
            m_lines.push_back(std::string(line));
            ++m_linesWritten;
        }
    } while (text.c_str()[position] != '\0');
}

// ELF 0x084538B0. Only one- and two-component names invoke backend completion.
void InteractiveConsole::autoCompletion()
{
    std::string token;
    std::istringstream input(m_currentLineBuffer);
    input >> token;
    std::string prefix, parts[5];
    int count = 0, position = 0;
    do
    {
        while (token.c_str()[position] != '\0' && token.c_str()[position] != '.')
            parts[count].append(1, token[position++]);
        ++count;
        if (token.c_str()[position] == '\0') break;
        if (count != 1) prefix.append(1, '.');
        ++position;
        prefix.append(parts[count - 1]);
    } while (count < 5);
    std::list<std::string> candidates;
    if (count == 0) return;
    if (count == 1)
    {
        const int common = m_console->autoComplete(parts[0].c_str(), nullptr, candidates);
        if (common > 0)
        {
            std::strncpy(m_currentLineBuffer, candidates.front().c_str(), common);
            m_currentLineBuffer[common] = '\0';
            m_currentLineLength = common;
        }
    }
    else if (count == 2)
    {
        const int common = m_console->autoComplete(parts[1].c_str(), parts[0].c_str(), candidates);
        if (common > 0)
        {
            const int length = static_cast<int>(parts[0].size());
            std::sprintf(m_currentLineBuffer, "%s.", parts[0].c_str());
            std::strncpy(m_currentLineBuffer + length + 1, candidates.front().c_str(), common);
            m_currentLineBuffer[common + length + 1] = '\0';
            m_currentLineLength = length + 1 + common;
        }
    }
    const int length = static_cast<int>(std::strlen(m_currentLineBuffer));
    if (m_autoComplLength == length) ++m_autoComplPresses;
    else m_autoComplPresses = 0;
    if (m_autoComplPresses == 1)
    {
        output(m_prompt + m_currentLineBuffer);
        for (auto it = candidates.begin(); it != candidates.end(); ++it)
            output(prefix.empty() ? *it : prefix + "." + *it);
    }
    m_autoComplLength = length;
}

// ELF 0x08454390 keeps an EOF-only getline check and appends result text without separators.
void InteractiveConsole::executeLine(const std::string& text, std::string& result,
                                     bool echo, bool showResult, bool history,
                                     bool interactive, bool countLines)
{
    std::string line;
    std::istringstream input(text);
    char buffer[140];
    for (;;)
    {
        input.getline(buffer, 128);
        if (input.eof()) return;
        line.assign(buffer);
        if (echo) output(m_prompt + line);
        if (history && !line.empty() && (m_commandHistory.empty() || m_commandHistory.back() != line))
        {
            if (m_commandHistory.size() >= static_cast<unsigned int>(m_maxCommandHistorySize))
                m_commandHistory.pop_front();
            m_commandHistory.push_back(line);
        }
        if (line.empty()) continue;
        std::istringstream command(line);
        std::string token, value;
        command >> token;
        const console::Console::ResultType status = m_console->executeLine(line, value);
        if (status == console::Console::Result && showResult) output(value);
        else if (status == console::Console::Error)
        {
            if (interactive || !m_echoErrors)
            {
                if (showResult) output("Error: " + value);
            }
            else
            {
                std::stringstream message;
                message << "Error " << m_parser->m_currentScript << " (" << m_parser->m_currentScriptLine << "): " << line;
                output(message.str());
                output("Error " + m_parser->m_currentScript + ": " + value);
            }
        }
        else if (status == console::Console::Echo)
        {
            if ((!interactive && m_echo) || showResult) output("Echo: " + value);
        }
        if (countLines) ++m_parser->m_currentScriptLine;
        result.append(value);
    }
}

// ELF 0x084553D0.
void InteractiveConsole::executeLines(const std::list<std::string>& lines,
                                     std::list<std::string>& results, bool echo, bool errors, bool history)
{
    for (const auto& line : lines)
    {
        std::string result;
        executeLine(line + "\n", result, echo, errors, history, false, false);
        results.insert(results.end(), result);
    }
}

// ELF 0x08455530. The last two assignments reset paging/history cursors for unrelated keys.
void InteractiveConsole::updateAsciiKey(char key)
{
    if (key == '\r')
    {
        m_currentLineBuffer[m_currentLineLength] = '\n';
        m_currentLineBuffer[m_currentLineLength + 1] = '\0';
        std::string result;
        executeLine(std::string(m_currentLineBuffer), result, true, true, true, true, false);
        m_currentLineBuffer[0] = '\0';
        m_currentLineLength = 0;
    }
    else if (key == '\b')
    {
        if (m_currentLineLength > 0)
            m_currentLineBuffer[--m_currentLineLength] = '\0';
    }
    else if (key == '\x7f')
    {
        m_currentLineBuffer[0] = '\0';
        m_currentLineLength = 0;
    }
    else if (key == '\t')
        autoCompletion();
    else if (key == '\x10' || key == '\x0e')
    {
        const int size = static_cast<int>(m_commandHistory.size());
        if (size != 0)
        {
            m_historyCursor += key == '\x10' ? -1 : 1;
            if (m_historyCursor < 0)
                m_historyCursor = size - 1;
            if (m_historyCursor >= size)
                m_historyCursor = 0;
            const auto& command = m_commandHistory[m_historyCursor];
            m_currentLineLength = static_cast<int>(command.size());
            std::strcpy(m_currentLineBuffer, command.c_str());
        }
    }
    else if (key == '\x02' || key == '\x06')
    {
        const unsigned int pages = static_cast<unsigned int>(m_lines.size()) /
                                   static_cast<unsigned int>(m_scrollPageSize);
        if (pages != 0)
        {
            m_scrollPage += key == '\x02' ? 1 : -1;
            if (m_scrollPage < 0)
                m_scrollPage = 0;
            if (m_scrollPage >= static_cast<int>(pages))
                m_scrollPage = static_cast<int>(pages) - 1;
        }
    }
    else if (key != '\0' && m_currentLineLength < m_maxLineSize)
    {
        m_currentLineBuffer[m_currentLineLength++] = key;
        m_currentLineBuffer[m_currentLineLength] = '\0';
    }
    m_historyCursor *= key == '\x10' || key == '\x0e';
    m_scrollPage *= key == '\x02' || key == '\x06';
}

// ELF 0x084558D0 / 0x084558E0: shipped five-byte empty bodies.
void InteractiveConsole::updateGameInput(const io::GameInput&) {}
void InteractiveConsole::updateKeyMacros(const io::GameInput&) {}

// ELF 0x084558F0. Appends to the caller's vector and retains one prompt line.
void InteractiveConsole::getLines(int requested, std::vector<std::string>& out) const
{
    int start = 0;
    int count = static_cast<int>(m_lines.size());
    std::string current(m_prompt);
    if (requested - 1 < count)
    {
        start = count - (requested - 1) - m_scrollPage * m_scrollPageSize;
        count = requested - 1;
        if (start < 0)
            start = 0;
    }
    if (m_scrollPage != 0)
        --count;
    for (int i = 0; i < count; ++i)
        out.push_back(m_lines[start + i]);
    if (m_scrollPage != 0)
        out.push_back("++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++");
    current.append(m_currentLineBuffer);
    out.push_back(current);
}

// ELF 0x08455B90.
void InteractiveConsole::setPrompt(const std::string& prompt)
{
    m_prompt.assign(prompt + " ");
}

// ELF 0x08455C20.
bool InteractiveConsole::bindKeyToConsoleScript(int key, const std::string& script)
{
    const bool valid = static_cast<unsigned int>(key) - 1 < 12;
    if (valid)
        m_keyBindings[key - 1].assign(script);
    return valid;
}

// ELF 0x08455C60. An extended-key prefix leaves both output arguments untouched.
void InteractiveConsole::update(char key, std::string& current, std::vector<std::string>& out)
{
    if (m_pendingExtendedKey)
    {
        if (key == 'H') key = '\x10';
        if (key == 'P') key = '\x0e';
        m_pendingExtendedKey = false;
    }
    if (static_cast<unsigned char>(key) == 0xe0)
        m_pendingExtendedKey = true;
    else
    {
        updateAsciiKey(key);
        current.assign(m_currentLineBuffer);
        int start = static_cast<int>(m_lines.size()) - m_linesWritten;
        if (start < 1)
            start = 0;
        for (unsigned int i = static_cast<unsigned int>(start); i < m_lines.size(); ++i)
            out.push_back(m_lines[i]);
        m_linesWritten = 0;
    }
}

// ELF 0x08455E20.
void InteractiveConsole::setMaxHistorySize(int size)
{
    m_maxHistorySize = size;
    while (m_lines.size() > static_cast<unsigned int>(m_maxHistorySize))
        m_lines.pop_front();
}

// ELF 0x08455ED0 trims against +0x30, the output-history limit, after storing +0x5C.
void InteractiveConsole::setMaxCommandHistorySize(int size)
{
    m_maxCommandHistorySize = size;
    while (m_commandHistory.size() > static_cast<unsigned int>(m_maxHistorySize))
        m_commandHistory.pop_front();
}

// ELF 0x08456000..0x0845621A: typed forwarding and scalar accessors in vtable order.
bool InteractiveConsole::run(const std::string& file, const std::string& a1, const std::string& a2,
                             const std::string& a3, const std::string& a4, const std::string& a5,
                             const std::string& a6, const std::string& a7, const std::string& a8,
                             std::string& result)
{
    return m_parser->run(file, a1, a2, a3, a4, a5, a6, a7, a8, result);
}
void InteractiveConsole::setExitCallBack(void (*fn)(void*), void* data)
{
    m_parser->m_exitCallBack = fn;
    m_parser->m_exitCallBackData = data;
}
bool InteractiveConsole::addVariable(const std::string& name, const std::string& value)
{
    return m_parser->addVariable(name, value);
}
bool InteractiveConsole::addConstant(const std::string& name, const std::string& value)
{
    return m_parser->addConstant(name, value);
}
std::string InteractiveConsole::listVariables(const std::string& filter)
{
    return m_parser->listVariables(filter);
}
std::string InteractiveConsole::listConstants(const std::string& filter)
{
    return m_parser->listConstants(filter);
}
void InteractiveConsole::setEchoErrors(bool value) { m_echoErrors = value; }
bool InteractiveConsole::getEchoErrors() const { return m_echoErrors; }
void InteractiveConsole::setEcho(bool value) { m_echo = value; }
bool InteractiveConsole::getEcho() const { return m_echo; }
void InteractiveConsole::setMaxLineSize(int value) { m_maxLineSize = value; }
int InteractiveConsole::getMaxLineSize() const { return m_maxLineSize; }
int InteractiveConsole::getMaxHistorySize() const { return m_maxHistorySize; }
int InteractiveConsole::getMaxCommandHistorySize() const { return m_maxCommandHistorySize; }

} } }
