// [TEMP] [CHOSEN, not recovered] Content-free scope, token and registry checks.
#include "IO/Console/Parser.h"
#include "IO/Console/Manager.h"
#include "IO/Console/Object.h"
#include "IO/Console/ObjectWrapper.h"
#include "IO/Console/Wrapper.h"
#include "IO/Console/LocalConsole.h"
#include "IO/Console/InteractiveConsole.h"
#include "Core/ConsoleObjectBase.h"
#include "Core/ConsoleObjects.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace dice { namespace hfe { namespace console {
// [TEMP] Seeds only borrowed registry entries; it does not replace registerObjects.
struct ConsoleCoreFixture
{
    static bool registeredLookups()
    {
        Manager manager;
        int firstStorage, secondStorage;
        Object* first = reinterpret_cast<Object*>(&firstStorage);
        Object* second = reinterpret_cast<Object*>(&secondStorage);
        std::vector<Object*> firstObjects{first, second}, secondObjects{second};
        Manager::ObjectsInfo firstInfo{"first", "", &firstObjects};
        Manager::ObjectsInfo secondInfo{"second", "", &secondObjects};
        manager.m_objectsInfo.push_back(&firstInfo);
        manager.m_objectsInfo.push_back(&secondInfo);
        manager.m_objectProperties["property"] = first;
        manager.m_objectsByType["type"] = firstObjects;
        const auto* objects = manager.getObjects("TYPE");
        const bool found = manager.getObjectOfId(0) == first &&
            manager.getObjectOfId(1) == nullptr && manager.getObjectOfId(0x10000) == first &&
            manager.getFunctionObjectProperty("PROPERTY") == first &&
            manager.getObjectProperty("Property") == first &&
            objects && objects->size() == 2 && (*objects)[1] == second;
        manager.unregisterObjects(&firstObjects);
        return found && manager.getObjects("type") == objects &&
            manager.getObjectOfId(0) == first;
    }
};
} } }

namespace {
int checks, failures;
void check(bool ok, const char* message)
{
    ++checks;
    if (!ok)
    {
        ++failures;
        std::printf("FAIL %s\n", message);
    }
}

// [TEMP] A command/property fixture with observable conversion and execution calls.
struct Command : dice::hfe::console::Object
{
    Command(const char* name, const char* type, unsigned int value = 0)
        : flags(value), calls(0), conversions(0), receiver(nullptr), converted(nullptr), active(nullptr)
    { m_name = name; m_type = type; m_id = 0xdeadbeef; }
    int getMaxNumArgs() const override { return 2; }
    int getMinNumArgs() const override { return 0; }
    unsigned int getFlags() const override { return flags; }
    const char* getArgTypeName(int i) const override { return i == 0 ? "ResultType" : "ArgumentType"; }
    void* getReturnObjectPtr(void*) const override { return active; }
    const char* getReturnObjectName() const override { return "group"; }
    void* applyConverter(void* object) const override
    { ++conversions; receiver = object; return converted; }
    int compile(std::string* args, int count, unsigned char* data) const override
    {
        const std::string value = count == 0 ? "result" : args[0];
        std::memcpy(data, value.c_str(), value.size() + 1);
        return static_cast<int>(value.size()) + 1;
    }
    int executeBinary(unsigned char* data, int, std::string* result, void* object) const override
    {
        ++calls;
        receiver = object;
        result->assign(reinterpret_cast<char*>(data));
        return static_cast<int>(result->size()) + 1;
    }
    unsigned int flags;
    mutable int calls, conversions;
    mutable void* receiver;
    void* converted;
    void* active;
};

// [TEMP] Legacy binding with string execution and a selectable Object exposure.
struct Binding : dice::hfe::ConsoleObjectBaseImpl
{
    Binding() : object(nullptr), executions(0)
    {
        m_objectName = "legacy"; m_functionName = "call";
        m_type = 0; m_access = 2; m_category = 3;
        m_minNoArgs = 1; m_maxNoArgs = 2; m_returnType = "ResultType";
        m_argTypes[0] = "ArgumentType"; m_argTypes[1] = "ArgumentType";
        m_hasReturnValue = true; m_isDynamic = false;
    }
    bool isObjectActive() const override { return true; }
    void* getObject() const override { return object; }
    std::string execute(std::string* args, int count) override
    { ++executions; return count == 0 ? "empty" : args[0] + (count > 1 ? args[1] : ""); }
    void kind(int value, bool result) { m_type = value; m_hasReturnValue = result; }
    dice::hfe::console::Object* object;
    int executions;
};

// [TEMP] Backend lifetime probe. Its parser and all observations live outside the allocation.
struct Backend : dice::hfe::console::Console
{
    Backend(dice::hfe::console::Parser* value, bool* destroyed) : parser(value), destruction(destroyed) {}
    ~Backend() override { *destruction = true; }
    bool connect(const std::string&, int, void (*)(const std::string&)) override { std::abort(); }
    bool disconnect() override { std::abort(); }
    bool isConnected() override { std::abort(); }
    ResultType executeLine(const std::string& line, std::string& result) override
    { return static_cast<ResultType>(parser->handleCommand(line, result, static_cast<dice::hfe::AccessType>(2))); }
    ResultType executeLine(const std::string&) override { std::abort(); }
    bool executeLines(const std::list<std::string>&, std::list<std::pair<ResultType, std::string>>&) override { std::abort(); }
    bool executeLines(const std::list<std::string>&) override { std::abort(); }
    int autoComplete(const char* prefix, const char* type, std::list<std::string>& result) override
    { dice::hfe::console::LocalConsole local; return local.autoComplete(prefix, type, result); }
    dice::hfe::console::Parser* getParser() override { return parser; }
    dice::hfe::console::Parser* parser;
    bool* destruction;
};

// [TEMP] Supplies only the abstract surface needed to construct InteractiveConsole.
// Unused game/file-facing slots stop immediately if a check accidentally reaches one.
struct Interactive : dice::hfe::console::InteractiveConsole
{
    explicit Interactive(dice::hfe::console::Console* backend) : InteractiveConsole(backend) {}
    void setConsoleCompiler(dice::hfe::io::ConsoleCompiler*) override { std::abort(); }
    bool runFullAccess(const std::string&, const std::string&, const std::string&, const std::string&,
                      const std::string&, const std::string&, const std::string&, const std::string&,
                      const std::string&, std::string&) override { std::abort(); }
    bool include(const std::string&, const std::string&, const std::string&, const std::string&,
                 const std::string&, const std::string&, const std::string&, const std::string&,
                 const std::string&, std::string&) override { std::abort(); }
    void setUseRelativePaths(bool) override { std::abort(); }
    bool getUseRelativePaths() const override { std::abort(); }
    void setAllowMultipleFileLoad(bool) override { std::abort(); }
    bool getAllowMultipleFileLoad() const override { std::abort(); }
    const std::string& getWorkingPath() const override { std::abort(); }
    void setWorkingPath(const std::string&) override { std::abort(); }
    const std::string& getWorkingFile() const override { std::abort(); }
    std::string getWorkingFileAndLine() const override { std::abort(); }
    void setAccess(int) override { std::abort(); }
    int getAccess() const override { std::abort(); }
    void setCurrentLine(std::string&) override { std::abort(); }
    void addAutoComplArgument(const std::string&) override { std::abort(); }
    void removeAutoComplArgument(const std::string&) override { std::abort(); }
    void setHandleCommandHook(bool (*)(const char*, int)) override { std::abort(); }
    void output(const std::string& value) override { lines.push_back(value); }
    std::vector<std::string> lines;
};

void backendChecks()
{
    using namespace dice::hfe;
    using namespace dice::hfe::console;
    const AccessType access = static_cast<AccessType>(2);
    Manager registry;
    Manager* saved = manager;
    manager = &registry;
    ConsoleObjects legacyRegistry;
    ConsoleObjects* savedLegacy = mainConsoleObjects;
    mainConsoleObjects = &legacyRegistry;
    Command first("Alpha", nullptr), second("Alpine", nullptr), duplicate("ALPHA", nullptr);
    Command member("call", "group", 1), property("active", nullptr, 4);
    Command missing("call", "missing", 1);
    std::vector<Object*> objects{&first, &second, &duplicate, &member, &property, &missing};
    // Property-only registration avoids publishing stack-owned fixtures through owning Wrappers.
    first.flags = second.flags = duplicate.flags = member.flags = missing.flags = 4;
    registry.registerObjects(&objects, "module", "description");
    member.flags = missing.flags = 1;
    check(first.m_id == 0 && second.m_id == 1 && missing.m_id == 5, "registration writes per-vector IDs");
    check(registry.getObject("alpha", nullptr) == &first && registry.getObject("CALL", "GROUP") == &member,
          "lookup preserves first duplicate, case folding and null group");
    check(registry.getObjectProperty("GROUP") == &missing, "static properties replace the shared return-name key");
    std::vector<Object*> activeObjects{&property};
    registry.registerObjects(&activeObjects, "module2", "description2");
    check(property.m_id == 0 && registry.getObjectOfId(0) == &first, "registration preserves shifted group arithmetic");
    registry.unregisterObjects(&objects);
    check(registry.getObject("call", "group") == &member, "unregistration leaves real registrations intact");

    LocalConsole local;
    std::list<std::string> candidates;
    check(local.autoComplete("al", nullptr, candidates) == 3 && candidates.size() == 3,
          "completion common prefix and duplicate order");
    candidates.clear();
    check(local.autoComplete("CALL", "GROUP", candidates) == 4 && candidates.front() == "call",
          "typed completion preserves registered spelling");
    candidates.clear();
    check(local.autoComplete("missing", nullptr, candidates) == -1, "completion with no matches");
    candidates.push_back("Alien");
    check(local.autoComplete("al", nullptr, candidates) == 2 && candidates.size() == 4,
          "completion retains and compares preexisting candidates");
    check(local.connect("ignored", 1, nullptr) && local.disconnect() && local.isConnected(),
          "local backend remains connected");

    Parser parser;
    std::string out = "retained";
    auto command = [&](const std::string& line) { return parser.handleCommand(line, out, access); };
    check(command("") == 1 && out == "retained", "empty dispatch preserves result");
    check(command("rem anything") == 1, "line comment");
    check(command("unregistered") == 0 && out == "retained", "unknown dispatch leaves result unchanged");
    check(command("var v_new = \"value with spaces\"") == 1, "declaration through dispatcher");
    check(command("v_new") == 0 && out == "value with spaces", "variable dispatch read");
    check(command("var v_new") == 2 && out == "Variable redefinition \"v_new\"!", "duplicate dispatch diagnostic");
    check(command("v_new = changed") == 1 && command("v_new") == 0 && out == "changed", "variable dispatch write");
    check(command("const c_new = \"constant\"") == 1 && command("c_new") == 0 && out == "constant", "constant dispatch");
    check(command("c_new = changed") == 2 && out == "Wrong syntax!", "constant assignment rejection");
    check(command("echo \"one \" two") == 3 && out == "one two", "echo concatenation without inserted separators");
    check(command("echo saved -> v_capture") == 2 && out == "Unknown variable v_capture!",
          "capture target participates in argument expansion");
    parser.addVariable("v_capture", "initial");
    check(command("echo saved -> v_capture") == 0 && command("v_capture") == 0 && out == "saved", "echo result capture");
    check(command("echo created -> \"v_created\"") == 0 && command("v_created") == 0 && out == "created",
          "quoted capture target bypasses expansion and declares a missing variable");
    check(command("echo ->") == 2 && out == "A variable is required after \"->\"!", "missing capture variable");
    check(command("echo -> other") == 2, "capture variable prefix");
    check(command("echo -> v_capture extra") == 0 && command("v_capture") == 0 && out.empty(),
          "capture preserves shipped allowance for one trailing argument");
    check(command("Alpha argument") == 0 && out == "argument" && first.calls == 1, "global object dispatch");
    check(command("Alpha x y z") == 0 && out == "ERROR, To many args" && first.calls == 1,
          "Object arity refusal remains a result status in Parser");
    check(command("Alpha \"unterminated") == 2 && out == "no closing '\"'!", "dispatch rejects malformed argument quotes");
    check(command("group.call") == 2 && out == "Method is not active (3)!" && member.conversions == 1,
          "null property receiver still calls converter");
    int receiver;
    property.active = &receiver;
    check(command("group.call") == 0 && out == "result" && member.receiver == &receiver,
          "null conversion with non-null receiver dispatches original receiver");
    property.active = nullptr;
    member.converted = &receiver;
    check(command("group.call") == 0 && member.receiver == nullptr, "converted pointer gates activity but is not passed");
    property.flags |= 1;
    check(command("group.call") == 2 && out == "Do not support MethodObjectProperty yet!", "dynamic property refusal");
    property.flags = 4;
    check(command("missing.call") == 2 && out == "Method is not active (2)!", "missing receiver property");
    check(command("if 1") == 2 && command("while 1") == 2 && command("return") == 2,
          "global control-flow refusals");
    parser.incDepth();
    check(command("beginRem") == 1 && command("var invalid") == 1 && command("endRem") == 1,
          "block comments skip argument validation");
    check(command("if 0") == 1 && command("Alpha skipped") == 1 && command("else") == 1 &&
          command("Alpha selected") == 0 && out == "selected" && command("endIf") == 1,
          "conditional scope and else dispatch");
    check(command("if 0") == 1 && command("elseIf 1") == 1 && command("Alpha alternate") == 0 &&
          out == "alternate" && command("endIf") == 1, "elseIf selection");
    check(command("while 0") == 1 && command("Alpha never") == 1 && command("endWhile") == 1,
          "false loop records then skips body");
    parser.addVariable("v_loop", "1");
    const int beforeLoop = first.calls;
    check(command("while v_loop") == 1 && command("Alpha looped") == 1 &&
          command("v_loop = 0") == 1 && command("endWhile") == 1 && first.calls == beforeLoop + 1 &&
          parser.exchangeVariable("v_loop", out) && out == "0",
          "while replays its body in a child scope and reevaluates the raw variable condition");
    check(command("while 1") == 1 && command("endWhile") == 2 &&
          out == "Number of loops in while loop exceeded 1000, breaking!!", "loop iteration ceiling");
    check(command("return") == 1 && command("echo skipped") == 1, "return silences remaining scope");
    parser.decDepth();
    check(command("echo resumed") == 3 && out == "resumed", "scope exit clears return flag");
    std::list<std::pair<console::Console::ResultType, std::string>> results;
    check(local.executeLines({"echo first", "echo second"}, results) && results.size() == 2 &&
          results.front().first == console::Console::Echo && results.back().second == "second", "batch statuses and values");
    check(local.executeLine("rem") == console::Console::Silent && local.executeLines({"rem"}), "discarding backend overloads");

    Command* published = new Command("go", "wrapped");
    std::vector<Object*> publishedObjects{published};
    registry.registerObjects(&publishedObjects, "published", "description");
    ConsoleObject* publishedBinding = legacyRegistry.getConsoleObject("WRAPPED", "GO");
    check(publishedBinding && publishedBinding->getObject() == published, "registration publishes reverse adapter in legacy registry");
    std::list<ConsoleObject*> publishedList{publishedBinding};
    legacyRegistry.unregisterConsoleObjects(publishedList);
    delete publishedBinding;

    {
        Binding legacy;
        legacy.object = &member;
        std::list<ConsoleObject*> bindings{&legacy};
        legacyRegistry.registerConsoleObjects(bindings);
        io::OldConsole old;
        // ELF 08440A18..08440A5D; dedicated PE 006538A8..006538C2.
        check(old.handleCommand("quit",out,access)==0 && out=="*** Game will exit! ***",
              "OldConsole quit keyword text");
        check(old.handleCommand("exit",out,access)==0 && out=="*** Game will exit! ***",
              "OldConsole exit keyword text");
        check(old.handleCommand("legacy.call", out, access) == 2 &&
              out == "Too few arguments, the min no of arguments is 1!",
              "OldConsole minimum-argument diagnostic includes its bound");
        check(old.handleCommand("legacy.call a b c", out, access) == 2 &&
              out == "Too many arguments, the max no of arguments is 2!",
              "OldConsole maximum-argument diagnostic includes its bound");
        member.converted = nullptr;
        property.active = &receiver;
        check(old.handleCommand("legacy.call value", out, access) == 0 && out == "value" && member.receiver == &receiver,
              "OldConsole dispatches property receiver through Object interface");
        property.active = nullptr;
        check(old.handleCommand("legacy.call value", out, access) == 2 && out == "Binding has no active receiver",
              "OldConsole refuses null receiver and converter");
        property.flags |= 1;
        check(old.handleCommand("legacy.call value", out, access) == 2 && out == "Nested method object properties are unavailable",
              "OldConsole refuses dynamic property receiver");
        property.flags = 4;
        legacy.object = &first;
        check(old.handleCommand("legacy.call static", out, access) == 0 && out == "static" && first.receiver == nullptr,
              "OldConsole static Object branch uses the recovered compile/execute pipeline");
        legacy.object = &missing;
        check(old.handleCommand("legacy.call value", out, access) == 2 && out == "Binding has no active object property",
              "OldConsole missing property diagnostic");
        legacy.object = nullptr;
        legacy.kind(3, false);
        check(old.handleCommand("legacy.call", out, access) == 2 && out == "Property is only setable!",
              "OldConsole set-only property refuses a read before arity checks");
        check(old.handleCommand("legacy.call a b", out, access) == 2 && out == "Properties only takes one argument!",
              "OldConsole set-only property uses the property argument diagnostic");
        legacy.kind(1, true);
        check(old.handleCommand("legacy.call a b", out, access) == 2 && out == "Properties only takes one argument!",
              "OldConsole read/write property has the same one-argument limit");
        legacy.kind(2, true);
        check(old.handleCommand("legacy.call a", out, access) == 2 && out == "Property is only readable!",
              "OldConsole read-only property refuses a write");
        legacy.kind(0, true);
        check(old.handleCommand("bareUnknownCommand", out, access) == 2 && out == "Wrong syntax!",
              "OldConsole bare unknown command uses the retail syntax diagnostic");
        for (const char* text : {"unknown.method", ".method", "legacy."})
            check(old.handleCommand(text, out, access) == 2 && out == "Unknown object or method!",
                  "OldConsole dotted unknown commands use the retail lookup diagnostic");
        int exits = 0;
        old.setExitCallBack([](void* count) { ++*static_cast<int*>(count); }, &exits);
        check(old.handleCommand("quit", out, access) == 0 && out == "*** Game will exit! ***" && exits == 1,
              "OldConsole quit invokes its callback and returns the exact retail text");
        old.setExitCallBack(nullptr, nullptr);
        check(old.handleCommand("exit", out, access) == 0 && out == "*** Game will exit! ***",
              "OldConsole exit returns the same reply without a callback");
        check(old.handleCommand("legacy.call value", out, access) == 0 && legacy.executions == 1,
              "OldConsole retains legacy dispatch for null Object exposure");
        legacyRegistry.unregisterConsoleObjects(bindings);
    }

    Binding* binding = new Binding;
    {
        ObjectWrapper adapter(binding);
        check(std::string(adapter.m_name) == "call" && std::string(adapter.m_type) == "legacy", "binding metadata adaptation");
        unsigned char data[256];
        std::string args[]{"hello world", ""};
        check(adapter.compile(args, 2, data) == 13 && std::strcmp(reinterpret_cast<char*>(data), "hello world") == 0,
              "binary argument records include terminators and empty strings");
        check(adapter.executeBinary(data, 2, &out, nullptr) == 13 && out == "hello world", "binary record decoding");
        check(adapter.execute(args, 0, nullptr) == "ERROR, To few args" &&
              adapter.execute(args, 3, nullptr) == "ERROR, To many args", "base dispatch validates maximum before minimum");
        check(adapter.execute(args, 2, nullptr) == "hello world", "base compile/execute pipeline");
        const unsigned int expected[]{0x40, 0x5a, 0x4a, 0x52};
        for (int i = 0; i < 4; ++i)
        {
            binding->kind(i, true);
            check(adapter.getFlags() == expected[i], "legacy property flag mapping");
        }
        binding->kind(0, false);
        check(adapter.getFlags() == 0x60 && std::string(adapter.getArgTypeName(0)) == "ResultType" &&
              std::string(adapter.getArgTypeName(1)) == "ArgumentType", "return flag and one-based type indices");
    }
    {
        Wrapper adapter(new Command("call", "group", 1));
        check(adapter.getObject() != nullptr && std::string(adapter.getObjectName()) == "group" &&
              std::string(adapter.getFunctionName()) == "call", "reverse adapter exposes object and names");
        check(adapter.getAccess() == 0 && adapter.getCategory() == 0 && !adapter.hasRange() && !adapter.isDynamic() &&
              !adapter.isSetGet() && !adapter.hasBundledType() && adapter.getRange().first == nullptr &&
              adapter.getRangeAsString().first.empty() && adapter.getDeltaAsString().empty() && adapter.getTypeDescription().empty(),
              "shipped wrapper metadata defaults");
        registry.registerNameForType("ResultType", "display");
        check(std::string(adapter.getReturnType()) == "display" && std::string(adapter.getArgType(0)) == "ArgumentType",
              "wrapper type names use registry fallback");
        Command* wrapped = static_cast<Command*>(adapter.getObject());
        for (int i = 0; i < 4; ++i)
        {
            const unsigned int flags[]{0, 0x18, 8, 0x10};
            wrapped->flags = flags[i];
            check(adapter.getType() == i, "wrapper property direction");
        }
        wrapped->flags = 1;
        property.active = &receiver;
        check(adapter.getActiveObject() == &receiver && adapter.isActive(), "wrapper receiver activity");
        check(adapter.execute(nullptr, 0) == "result" && wrapped->receiver == nullptr, "wrapper execution passes null receiver");
    }

    bool destroyed = false;
    {
        Interactive interactive(new Backend(&parser, &destroyed));
        check(!interactive.getConsoleActive() && interactive.getMaxHistorySize() == 1024 &&
              interactive.getMaxCommandHistorySize() == 10 && interactive.getMaxLineSize() == 77 &&
              interactive.getEcho() && interactive.getEchoErrors(), "interactive constructor defaults and parser binding");
        out = "prefix";
        interactive.executeLine("echo hello", out, false, true, false, true, false);
        check(out == "prefix" && interactive.lines.empty(), "unterminated final line is discarded by EOF-only loop");
        interactive.executeLine("echo hello\n", out, true, true, true, true, false);
        check(out == "prefixhello" && interactive.lines == std::vector<std::string>{"> echo hello", "Echo: hello"},
              "interactive input echo, result append and echo status");
        interactive.lines.clear();
        interactive.executeLine("if 1\n", out, false, true, false, true, false);
        check(interactive.lines.size() == 1 && interactive.lines[0] == "Error: \"if\" not allowed on the highest level!",
              "interactive error formatting");
        interactive.lines.clear();
        interactive.executeLine("if 1\n", out, false, false, false, false, true);
        check(interactive.lines.size() == 2 && interactive.lines[0].find(" (0): if 1") != std::string::npos,
              "script error emits context even when result output is disabled");
        interactive.lines.clear();
        interactive.executeLine("if 1\n", out, false, false, false, false, false);
        check(interactive.lines.size() == 2 && interactive.lines[0].find(" (1): if 1") != std::string::npos,
              "count-lines flag advances the borrowed parser's line number");
        interactive.lines.clear();
        interactive.setEcho(false);
        interactive.executeLine("echo silent\n", out, false, false, false, false, false);
        check(interactive.lines.empty(), "disabled script echo");
        interactive.updateAsciiKey('a'); interactive.updateAsciiKey('l');
        interactive.autoCompletion(); interactive.autoCompletion();
        check(interactive.lines == std::vector<std::string>{"> Alp", "Alpha", "Alpine", "ALPHA"},
              "repeated Tab reports common prefix and ordered candidates");
        interactive.lines.clear();
        interactive.updateAsciiKey('\x7f');
        for (char c : std::string("group.c")) interactive.updateAsciiKey(c);
        interactive.autoCompletion(); interactive.autoCompletion();
        check(interactive.lines == std::vector<std::string>{"> group.call", "group.call"},
              "typed completion restores the object prefix");
        interactive.setMaxCommandHistorySize(2);
        interactive.executeLine("echo first\necho second\necho third\necho third\n", out,
                                false, false, true, true, false);
        interactive.executeLine("echo excluded\n", out, false, false, false, true, false);
        std::string current;
        std::vector<std::string> display;
        interactive.update('\x7f', current, display);
        interactive.update('\x10', current, display);
        check(current == "echo third", "history retains last command and excludes disabled history");
        interactive.update('\x10', current, display);
        check(current == "echo second", "history suppresses consecutive duplicates");
        interactive.update('\x10', current, display);
        check(current == "echo third", "history limit evicts oldest command");
    }
    check(!destroyed, "interactive destruction deallocates backend without virtual destruction");
    mainConsoleObjects = savedLegacy;
    manager = saved;
}
}

int main()
{
    using dice::hfe::console::Parser;
    using dice::hfe::console::Manager;
    Parser parser;
    std::string out = "unchanged", error = "retained";
    check(!parser.exchangeVariable("v_missing", out) && out == "unchanged", "lookup miss preserves output");
    check(!parser.setVariable("v_missing", "new"), "assignment never declares");
    check(parser.addVariable("v_Name", "outer"), "variable declaration");
    check(!parser.addVariable("V_NAME", "replacement"), "duplicate variable is refused");
    check(parser.exchangeVariable("v_name", out) && out == "outer", "case-insensitive variable lookup");
    check(parser.addConstant("c_Name", "constant"), "constant declaration");
    check(!parser.addConstant("C_NAME", "replacement"), "duplicate constant is refused");
    check(parser.addConstant("bare", "expanded"), "bare constant declaration");
    check(parser.addConstant("chain", "bare"), "constant value is not recursively expanded");
    check(parser.exchangeVarsAndConsts("bare", out, error) && out == "expanded" && error == "retained",
          "bare constant lookup preserves diagnostic");
    check(parser.exchangeVarsAndConsts("chain", out, error) && out == "bare", "one constant expansion");
    check(parser.exchangeVarsAndConsts("literal", out, error) && out == "literal", "ordinary literal");
    check(!parser.exchangeVarsAndConsts("v_missing", out, error) && error == "Unknown variable v_missing!",
          "missing variable diagnostic");
    check(!parser.exchangeVarsAndConsts("c_missing", out, error) && error == "Unknown constant c_missing!",
          "missing constant diagnostic");
    check(parser.incDepth(), "enter child scope");
    check(parser.addVariable("v_Name", "inner"), "child declaration shadows parent");
    check(parser.exchangeVariable("v_name", out) && out == "inner", "innermost lookup");
    check(parser.setVariable("V_NAME", "changed"), "nearest assignment");
    check(parser.listVariables("V_") == "v_Name outer\nv_Name changed (1)\n", "scope order and suffix formatting");
    check(parser.listConstants("C_") == "c_Name constant\n", "constant prefix filtering");
    check(parser.decDepth(), "leave child scope");
    check(parser.exchangeVariable("v_name", out) && out == "outer", "parent survives child assignment");
    check(!parser.decDepth(), "global scope cannot be popped");
    for (int i = 0; i < 9; ++i)
        check(parser.incDepth(), "ten scopes including global");
    check(!parser.incDepth(), "scope ceiling");
    for (int i = 0; i < 9; ++i)
        check(parser.decDepth(), "scope unwind");
    check(parser.incDepth() && parser.listVariables("") == "v_Name outer\n", "reset removes departed declarations");
    parser.decDepth();

    std::string expanded[8], raw[8];
    std::istringstream tokens("\tbare \"v_Name\" \"\"tail v_NAME\nchain");
    check(parser.getArgs(tokens, expanded, raw, 8, error, 0) == 6, "token count including adjacent quoted and unquoted text");
    check(raw[0] == "bare" && expanded[0] == "expanded", "unquoted constant expansion");
    check(raw[1] == "v_Name" && expanded[1] == "v_Name", "quoted variable stays literal");
    check(raw[2].empty() && expanded[2].empty() && expanded[3] == "tail", "empty quoted token and adjacent token");
    check(expanded[4] == "outer" && expanded[5] == "bare", "newline whitespace and one-step expansion");
    raw[0] = "prefix";
    std::istringstream append("\"suffix\"");
    check(parser.getArgs(append, expanded, raw, 1, error, 0) == 1 && raw[0] == "prefixsuffix" &&
          expanded[0] == raw[0], "quoted extraction appends to the existing raw slot");
    raw[0].clear();
    std::istringstream forbidden("\"quoted\"");
    check(parser.getArgs(forbidden, expanded, raw, 1, error, 1) == -1 &&
          error == "'\"' not allowed in arg 0!", "quoted argument before expansion boundary");
    raw[0].clear();
    std::istringstream unterminated("\"missing");
    check(parser.getArgs(unterminated, expanded, raw, 1, error, 0) == -1 &&
          error == "no closing '\"'!", "unterminated quote diagnostic");
    std::istringstream missing("v_absent");
    check(parser.getArgs(missing, expanded, raw, 1, error, 0) == -1 &&
          error == "Unknown variable v_absent!", "argument expansion failure");
    std::istringstream literal("v_absent");
    check(parser.getArgs(literal, expanded, raw, 1, error, 1) == 1 && expanded[0] == "v_absent",
          "unquoted argument before expansion boundary stays literal");
    std::istringstream bounded("first second");
    check(parser.getArgs(bounded, expanded, raw, 0, error, 0) == 0 && bounded.peek() == 'f', "zero argument bound consumes nothing");
    check(parser.getArgs(bounded, expanded, raw, 1, error, 0) == 1 && expanded[0] == "first", "argument bound");
    std::istringstream empty(" \t\r\n");
    check(parser.getArgs(empty, expanded, raw, 8, error, 0) == 0, "whitespace-only input");

    Manager manager;
    check(dice::hfe::console::ConsoleCoreFixture::registeredLookups(),
          "borrowed registry entries, shifted ID arithmetic and inert unregistration");
    char display[] = "display";
    manager.registerNameForType("type", display);
    check(manager.getNameForType("TYPE") == display, "borrowed display pointer");
    check(!manager.getObjectOfId(0) && !manager.getObjectOfId(std::numeric_limits<unsigned int>::max()),
          "empty ID lookup rejects both bounds");
    check(!manager.getFunctionObjectProperty("missing") && !manager.getObjectProperty("missing"), "missing property lookups");
    check(!manager.getObjects(nullptr) && !manager.getObjects("missing"), "missing vector lookups include null key");
    manager.unregisterObjects(nullptr);
    check(manager.getNameForType("type") == display, "empty unregistration preserves type registry");
    backendChecks();
    std::printf("Console core: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
