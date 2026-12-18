// Parser.cpp is attested by the original ELF FILE symbol. Directory [INFERRED].
#include "Parser.h"
#include "Console.h"
#include "Manager.h"
#include "Object.h"
#include "../File/File.h"
#include "../../Core/StringUtil.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>

namespace dice { namespace hfe { namespace console {

// ELF 0x084593B0 / 0x08459530.
Parser::Level::Level()
{
    reset();
}

// ELF 0x08459610.
void Parser::Level::reset()
{
    m_variables.clear();
    m_constants.clear();
    m_recordingLoop = false;
    m_loopLines.clear();
    m_whileDepth = 0;
    m_lhs.assign("");
    m_op.assign("");
    m_rhs.assign("");
    m_remDepth = 0;
    m_noExecutionDepth = 0;
    m_executing = false;
    m_ifOpen = false;
    m_elseSeen = false;
    m_branchTaken = false;
    m_returning = false;
}

// ELF 0x08459750 / 0x084597C0. Ten Level constructors precede the cached scope pointer.
Parser::Parser()
    : m_exitCallBack(nullptr), m_exitCallBackData(nullptr), m_currentScriptLine(0),
      m_currentLevel(m_levels), m_depth(0)
{
}

// ELF 0x08459830 / 0x084599C0: member destruction in reverse declaration order.
Parser::~Parser()
{
}

// ELF 0x08459B50.
bool Parser::incDepth()
{
    if (m_depth > 8)
        return false;
    ++m_depth;
    m_levels[m_depth].reset();
    m_currentLevel = &m_levels[m_depth];
    return true;
}

// ELF 0x08459BB0.
bool Parser::decDepth()
{
    if (m_depth <= 0)
        return false;
    m_levels[m_depth].reset();
    --m_depth;
    m_currentLevel = &m_levels[m_depth];
    return true;
}

// ELF 0x08459C00.
bool Parser::exchangeConstant(const std::string& name, std::string& out)
{
    for (int i = m_depth; i >= 0; --i)
    {
        auto entry = m_levels[i].m_constants.find(name);
        if (entry != m_levels[i].m_constants.end())
        {
            out.assign(entry->second);
            return true;
        }
    }
    return false;
}

// ELF 0x08459C90.
bool Parser::exchangeVariable(const std::string& name, std::string& out)
{
    for (int i = m_depth; i >= 0; --i)
    {
        auto entry = m_levels[i].m_variables.find(name);
        if (entry != m_levels[i].m_variables.end())
        {
            out.assign(entry->second);
            return true;
        }
    }
    return false;
}

// ELF 0x08459D20.
std::string Parser::listVariables(const std::string& filter)
{
    std::string result("");
    for (int i = 0; i <= m_depth; ++i)
    {
        for (const auto& entry : m_levels[i].m_variables)
        {
            if (compareIgnoreCase(filter.c_str(), entry.first.c_str(),
                                  static_cast<int>(filter.length())) == 0)
            {
                std::stringstream line;
                line << entry.first << " " << entry.second;
                if (i != 0)
                    line << " (" << i << ")";
                line << std::endl;
                result.append(line.str());
            }
        }
    }
    return result;
}

// ELF 0x0845A280.
std::string Parser::listConstants(const std::string& filter)
{
    std::string result("");
    for (int i = 0; i <= m_depth; ++i)
    {
        for (const auto& entry : m_levels[i].m_constants)
        {
            if (compareIgnoreCase(filter.c_str(), entry.first.c_str(),
                                  static_cast<int>(filter.length())) == 0)
            {
                std::stringstream line;
                line << entry.first << " " << entry.second;
                if (i != 0)
                    line << " (" << i << ")";
                line << std::endl;
                result.append(line.str());
            }
        }
    }
    return result;
}

// ELF 0x0845A6A0. Bare names also receive one constant lookup; quoted arguments bypass this method.
bool Parser::exchangeVarsAndConsts(const std::string& token, std::string& out, std::string& error)
{
    if (compareIgnoreCase(token.c_str(), "v_", 2) == 0)
    {
        if (exchangeVariable(token, out))
            return true;
        std::stringstream message;
        message << "Unknown variable " << token << "!";
        error.assign(message.str());
        return false;
    }
    if (compareIgnoreCase(token.c_str(), "c_", 2) == 0)
    {
        if (exchangeConstant(token, out))
            return true;
        std::stringstream message;
        message << "Unknown constant " << token << "!";
        error.assign(message.str());
        return false;
    }
    out.assign(token);
    exchangeConstant(out, out);
    return true;
}

// ELF 0x0845AC60.
bool Parser::setVariable(const std::string& name, const std::string& value)
{
    for (int i = m_depth; i >= 0; --i)
    {
        auto entry = m_levels[i].m_variables.find(name);
        if (entry != m_levels[i].m_variables.end())
        {
            entry->second.assign(value);
            return true;
        }
    }
    return false;
}

// ELF 0x0845ACF0.
bool Parser::addVariable(const std::string& name, const std::string& value)
{
    auto& variables = m_levels[m_depth].m_variables;
    if (variables.find(name) != variables.end())
        return false;
    variables.insert(std::make_pair(name, value));
    return true;
}

// ELF 0x0845ADE0.
bool Parser::addConstant(const std::string& name, const std::string& value)
{
    auto& constants = m_levels[m_depth].m_constants;
    if (constants.find(name) != constants.end())
        return false;
    constants.insert(std::make_pair(name, value));
    return true;
}

// ELF 0x0845AED0.
int Parser::getArgs(std::istringstream& in, std::string* expanded, std::string* raw,
                    int maxArgs, std::string& error, int expandFrom)
{
    int count = 0;
    while (count < maxArgs)
    {
        while (!in.eof() && std::isspace(in.peek()))
            in.get();
        if (in.eof())
            return count;
        if (in.peek() == '"')
        {
            in.get();
            while (!in.eof())
            {
                const char c = static_cast<char>(in.get());
                if (c == '"')
                    break;
                raw[count].append(1, c);
            }
            if (in.eof())
            {
                error.assign("no closing '\"'!");
                return -1;
            }
            expanded[count].assign(raw[count]);
            if (count < expandFrom)
            {
                std::stringstream message;
                message << "'\"' not allowed in arg " << count << "!";
                error.assign(message.str());
                return -1;
            }
        }
        else
        {
            in >> raw[count];
            expanded[count].assign(raw[count]);
            if (count >= expandFrom && !exchangeVarsAndConsts(raw[count], expanded[count], error))
                return -1;
        }
        ++count;
    }
    return count;
}

// ELF 0x0845B330: the same io::console_expr evaluator used by OldConsole.
bool Parser::calcBooleanExpr(const std::string& lhs, const std::string& op,
                             const std::string& rhs, bool& result, std::string& error)
{
    result = io::console_expr(lhs, op, rhs, error);
    return error.empty();
}

// ELF 0x0845B380. The current parser remains published across nested command calls.
Parser* currentParser = nullptr;
int Parser::handleCommand(const std::string& line, std::string& result, AccessType access)
{
    currentParser = this;
    std::string objectName, methodName, token, args[13], raw[13];
    std::istringstream input(line);
    input >> token;
    if (token.empty() || m_currentLevel->m_returning) return 1;
    if (compareIgnoreCase(token.c_str(), "rem") == 0) return 1;
    if (compareIgnoreCase(token.c_str(), "beginRem") == 0)
    {
        if (m_depth == 0) { result = "\"beginRem\" not allowed on the highest level!"; return 2; }
        if (m_currentLevel->m_remDepth < 10) { ++m_currentLevel->m_remDepth; return 1; }
        result = "\"beginRem\" max depth has been reached!";
        return 2;
    }
    if (compareIgnoreCase(token.c_str(), "endRem") == 0)
    {
        if (m_currentLevel->m_remDepth < 1)
        { result = "Can not have a \"endRem\" without a \"beginRem\"!"; return 2; }
        --m_currentLevel->m_remDepth;
        return 1;
    }
    if (m_currentLevel->m_remDepth > 0) return 1;
    if (m_currentLevel->m_ifOpen && !m_currentLevel->m_executing)
    {
        if (compareIgnoreCase(token.c_str(), "if") == 0)
        { ++m_currentLevel->m_noExecutionDepth; return 1; }
        if (compareIgnoreCase(token.c_str(), "elseIf") != 0 &&
            compareIgnoreCase(token.c_str(), "else") != 0 &&
            compareIgnoreCase(token.c_str(), "endIf") != 0) return 1;
        if (m_currentLevel->m_noExecutionDepth > 0)
        { --m_currentLevel->m_noExecutionDepth; return 1; }
    }
    if (m_currentLevel->m_recordingLoop)
    {
        m_currentLevel->m_loopLines.push_back(line);
        if (compareIgnoreCase(token.c_str(), "while") == 0)
        { ++m_currentLevel->m_whileDepth; return 1; }
        if (compareIgnoreCase(token.c_str(), "endWhile") != 0) return 1;
        if (m_currentLevel->m_whileDepth > 0)
        { --m_currentLevel->m_whileDepth; return 1; }
    }
    if (compareIgnoreCase(token.c_str(), "return") == 0)
    {
        if (m_depth == 0) { result = "\"return\" not allowed on the highest level!"; return 2; }
        m_currentLevel->m_returning = true;
        return 1;
    }
    if (compareIgnoreCase(token.c_str(), "quit") == 0 || compareIgnoreCase(token.c_str(), "exit") == 0)
    {
        if (m_exitCallBack) m_exitCallBack(m_exitCallBackData);
        result = "*** Game will exit! ***";
        return 0;
    }
    int expandFrom = 0;
    if (compareIgnoreCase(token.c_str(), "var") == 0) expandFrom = 1;
    else if (compareIgnoreCase(token.c_str(), "const") == 0) expandFrom = 1;
    int count = getArgs(input, args, raw, 13, result,
                        expandFrom + static_cast<int>(m_currentLevel->m_recordingLoop) * 10);
    if (count < 0) return 2;
    const bool echo = compareIgnoreCase(token.c_str(), "echo") == 0;
    if (compareIgnoreCase(token.c_str(), "while") == 0)
    {
        if (m_depth == 0) { result = "\"while\" not allowed on the highest level!"; return 2; }
        if (count == 0) { result = "\"while\" requires a expression!"; return 2; }
        if (count >= 4) { result = "Syntax error in boolean expression!"; return 2; }
        m_currentLevel->m_lhs = raw[0];
        m_currentLevel->m_op = raw[1];
        m_currentLevel->m_rhs = raw[2];
        bool value;
        if (!calcBooleanExpr(m_currentLevel->m_lhs, m_currentLevel->m_op, m_currentLevel->m_rhs, value, result)) return 2;
        m_currentLevel->m_loopLines.clear();
        m_currentLevel->m_recordingLoop = true;
        return 1;
    }
    if (compareIgnoreCase(token.c_str(), "endWhile") == 0)
    {
        if (count > 0) { result = "\"endWhile\" takes no arguments!"; return 2; }
        Level* level = m_currentLevel;
        if (!level->m_recordingLoop)
        { result = "Can not have a \"endWhile\" without a \"while\"!"; return 2; }
        level->m_recordingLoop = false;
        level->m_loopLines.erase(--level->m_loopLines.end());
        int remaining = 1000;
        do
        {
            std::string lhs, op, rhs;
            if (!exchangeVarsAndConsts(level->m_lhs, lhs, result)) return 2;
            if (!exchangeVarsAndConsts(level->m_op, op, result)) return 2;
            if (!exchangeVarsAndConsts(level->m_rhs, rhs, result)) return 2;
            bool value;
            if (!calcBooleanExpr(lhs, op, rhs, value, result)) return 2;
            if (!value) return 1;
            incDepth();
            for (auto it = level->m_loopLines.begin(); it != level->m_loopLines.end(); ++it)
            {
                std::string ignored;
                handleCommand(*it + "\n", ignored, static_cast<AccessType>(2));
            }
            decDepth();
        } while (--remaining != 0);
        result = "Number of loops in while loop exceeded 1000, breaking!!";
        return 2;
    }
    if (compareIgnoreCase(token.c_str(), "var") == 0)
    {
        if (!(count == 1 || (count == 3 && raw[1] == "=")))
        { result = "\"var\" syntax: (variableName [= initValue])!"; return 2; }
        if (compareIgnoreCase(raw[0].c_str(), "v_", 2) != 0)
        { result = "The variable name must begin with \"v_\"!"; return 2; }
        if (addVariable(raw[0], args[2])) return 1;
        result = "Variable redefinition \"" + raw[0] + "\"!";
        return 2;
    }
    if (compareIgnoreCase(token.c_str(), "const") == 0)
    {
        if (!(count == 3 && raw[1] == "="))
        { result = "\"const\" syntax: (constName = value)!"; return 2; }
        if (compareIgnoreCase(raw[0].c_str(), "c_", 2) != 0)
        { result = "The constant name must begin with \"c_\"!"; return 2; }
        if (addConstant(raw[0], args[2])) return 1;
        result = "Constant redefinition \"" + raw[0] + "\"!";
        return 2;
    }
    if (compareIgnoreCase(token.c_str(), "if") == 0)
    {
        if (m_depth == 0) { result = "\"if\" not allowed on the highest level!"; return 2; }
        if (count == 0) { result = "\"if\" requires a expression!"; return 2; }
        if (count >= 4) { result = "Syntax error in boolean expression!"; return 2; }
        bool value;
        if (!calcBooleanExpr(args[0], args[1], args[2], value, result)) return 2;
        incDepth();
        m_currentLevel->m_executing = value;
        m_currentLevel->m_ifOpen = true;
        m_currentLevel->m_branchTaken = value;
        return 1;
    }
    if (compareIgnoreCase(token.c_str(), "endIf") == 0)
    {
        if (count > 0) { result = "\"endIf\" takes no arguments!"; return 2; }
        if (!m_currentLevel->m_ifOpen)
        { result = "Can not have an \"endIf\" without an \"if\"!"; return 2; }
        decDepth();
        return 1;
    }
    if (compareIgnoreCase(token.c_str(), "else") == 0)
    {
        if (count > 0) { result = "\"else\" takes no arguments!"; return 2; }
        if (!m_currentLevel->m_ifOpen)
        { result = "Can not have an \"else\" without an \"if\"!"; return 2; }
        if (m_currentLevel->m_elseSeen)
        { result = "Can not have an \"else\" after an \"else\"!"; return 2; }
        m_currentLevel->m_executing = !m_currentLevel->m_branchTaken;
        m_currentLevel->m_elseSeen = true;
        return 1;
    }
    if (compareIgnoreCase(token.c_str(), "elseIf") == 0)
    {
        if (!m_currentLevel->m_ifOpen)
        { result = "Can not have an \"elseIf\" without an \"if\"!"; return 2; }
        if (m_currentLevel->m_elseSeen)
        { result = "Can not have an \"elseIf\" after an \"else\"!"; return 2; }
        if (count == 0) { result = "\"elseIf\" requires a expression!"; return 2; }
        if (count >= 4) { result = "Syntax error in boolean expression!"; return 2; }
        if (!m_currentLevel->m_branchTaken)
        {
            bool value;
            if (!calcBooleanExpr(args[0], args[1], args[2], value, result)) return 2;
            m_currentLevel->m_executing = value;
            m_currentLevel->m_branchTaken = value;
        }
        else m_currentLevel->m_executing = false;
        return 1;
    }
    if (compareIgnoreCase(token.c_str(), "v_", 2) == 0)
    {
        std::string error;
        if (!exchangeVarsAndConsts(token, result, error)) { result = error; return 2; }
        if (!args[0].empty())
        {
            if (count == 2 && args[0] == "=") { setVariable(token, args[1]); return 1; }
            result = "Wrong syntax!";
            return 2;
        }
        return 0;
    }
    if (compareIgnoreCase(token.c_str(), "c_", 2) == 0)
    {
        if (count != 0) { result = "Wrong syntax!"; return 2; }
        std::string error;
        if (!exchangeVarsAndConsts(token, result, error)) { result = error; return 2; }
        return 0;
    }
    std::string::size_type dot = 0;
    while (token.c_str()[dot] != '\0' && token[dot] != '.') ++dot;
    objectName = token.substr(0, dot);
    bool assign = false;
    std::string variable;
    for (int i = 0; i < count; ++i)
        if (compareIgnoreCase(raw[i].c_str(), "->") == 0)
        {
            if (count < i + 2) { result = "A variable is required after \"->\"!"; return 2; }
            if (count > i + 3) { result = "There can only be one variable after \"->\"!"; return 2; }
            if (compareIgnoreCase(raw[i + 1].c_str(), "v_", 2) != 0)
            { result = "The variable after \"->\" must have a name that begins with \"v_\"!"; return 2; }
            assign = true;
            variable = raw[i + 1];
            count = i;
            break;
        }
    if (echo)
    {
        result.assign("");
        for (int i = 0; i < count; ++i) result.append(args[i]);
        if (!assign) return 3;
    }
    else
    {
        if (token.c_str()[dot] == '.') methodName = token.substr(dot + 1);
        else methodName.assign("");
        Object* object = methodName.empty() ? manager->getObject(objectName.c_str(), nullptr)
                                            : manager->getObject(methodName.c_str(), objectName.c_str());
        if (object)
        {
            if (!(object->getFlags() & 1)) result = object->execute(args, count, nullptr);
            else
            {
                Object* property = manager->getObjectProperty(object->m_type);
                if (!property) { result = "Method is not active (2)!"; return 2; }
                if (property->getFlags() & 1) { result = "Do not support MethodObjectProperty yet!"; return 2; }
                void* receiver = property->getReturnObjectPtr(nullptr);
                void* converted = object->applyConverter(receiver);
                if (!converted && !receiver) { result = "Method is not active (3)!"; return 2; }
                result = object->execute(args, count, receiver);
            }
        }
    }
    if (assign && !setVariable(variable, result)) addVariable(variable, result);
    return 0;
}

// ELF 0x08463430. This path is independent of OldConsole's relative-path and archive policy.
bool Parser::run(const std::string& fileName, const std::string& a1, const std::string& a2,
                 const std::string& a3, const std::string& a4, const std::string& a5,
                 const std::string& a6, const std::string& a7, const std::string& a8,
                 std::string& result)
{
    io::File file;
    std::string path(fileName);
    if (fileName.find('.') == std::string::npos)
        path.assign(fileName + ".con");
    if (!file.open(path, static_cast<io::IFileSystem::FileMode>(2),
                   static_cast<io::IFileSystem::FileAccess>(0), 0))
    {
        result = "Could not open file: " + path + "!";
        return false;
    }
    const int size = file.getSize();
    if (size > 0)
    {
        char* buffer = new char[static_cast<unsigned int>(size) + 1];
        const unsigned int read = file.read(buffer, static_cast<unsigned int>(size));
        if (read != static_cast<unsigned int>(size))
        {
            // The original failure arm does not release buffer.
            result = "Could not read file: " + path + "!";
            return false;
        }
        buffer[read] = '\0';
        const int savedDepth = m_depth;
        incDepth();
        const std::string savedScript(m_currentScript);
        const int savedLine = m_currentScriptLine;
        m_currentScript.assign(path);
        m_currentScriptLine = 0;
        unsigned int count = 8;
        if (a8.empty())
        {
            count = 7;
            if (a7.empty())
            {
                count = 6;
                if (a6.empty())
                {
                    count = 5;
                    if (a5.empty())
                    {
                        count = 4;
                        if (a4.empty())
                        {
                            count = 3;
                            if (a3.empty())
                            {
                                count = 2;
                                if (a2.empty())
                                    count = !a1.empty();
                            }
                        }
                    }
                }
            }
        }
        std::stringstream number;
        number << count;
        addVariable("v_noArg", number.str());
        addVariable("v_arg1", a1);
        addVariable("v_arg2", a2);
        addVariable("v_arg3", a3);
        addVariable("v_arg4", a4);
        addVariable("v_arg5", a5);
        addVariable("v_arg6", a6);
        addVariable("v_arg7", a7);
        addVariable("v_arg8", a8);
        addVariable("v_result", "");
        std::istringstream stream{std::string(buffer)};
        char line[128];
        for (;;)
        {
            stream.getline(line, 128);
            if (stream.eof())
                break;
            std::string ignored;
            handleCommand(std::string(line), ignored, static_cast<AccessType>(2));
        }
        exchangeVariable("v_result", result);
        m_currentScript.assign(savedScript);
        m_currentScriptLine = savedLine;
        while (m_depth > savedDepth)
            decDepth();
        delete[] buffer;
    }
    io::Console::ignoredString_.clear();
    return true;
}

} } }
