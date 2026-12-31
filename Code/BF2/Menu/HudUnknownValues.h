// [CHOSEN, not recovered] openbf2.hud.skipUnknown: HUD files that name values which this engine does not have.
//
// Some mods (Forgotten Hope 2, for example) bind their HUD to values that an add-on of the original game registers. The original
// builder reports such a line as an Error, and an Error ends the game. With the switch on:
//   - an unknown value is a value that stays 0 (false, empty text). An element that is shown by such a value stays hidden.
//   - every other failed line of the HUD files is left out.
//   - each case is one Error line in the log, with the name of the value and the file. The game goes on.
// Off by default: then nothing here does anything, and the builder reports as the original does.
// The HUD files are read at the start of the client, before the settings file of the mod. So use the environment variable OPENBF2_HUD_SKIPUNKNOWN=1. The
// variable OPENBF2_CONTENT_SKIPERRORS=1 (Core/ContentErrorsGoOn.h) switches this on too. The
// console property openbf2.hud.skipUnknown works for files that are read later.
// To take it out: delete the typedef and the orZero() calls in Bf2HudBuilder.cpp, and the property in OpenBF2PointerConsole.cpp.
#ifndef MENU_HUDUNKNOWNVALUES_H
#define MENU_HUDUNKNOWNVALUES_H

#include "../Core/ContentError.h"
#include "../Core/ContentErrorsGoOn.h"
#include "../Core/Debug.h"

#include <cstdlib>
#include <map>
#include <sstream>
#include <string>

namespace dice {
namespace hfe {
namespace hud_unknown {

inline bool skipAtStart()
{
    const char* const text = std::getenv("OPENBF2_HUD_SKIPUNKNOWN");
    return (text && *text && *text != '0') || content_errors::goOn();
}

inline bool& skip()
{
    static bool on = skipAtStart();
    return on;
}

inline void setSkip(bool on) { skip() = on; }

inline void report(int line, const std::string& text)
{
    const std::string file = io::mainConsole ? io::mainConsole->getWorkingFile() : std::string();
    const std::string entry = "[HUD] " + text + (file.empty() ? "" : " (" + file + ")") + ", left out (openbf2.hud.skipUnknown 1)";
    reportContentError("Code/BF2/Menu/Bf2HudBuilder.cpp", line, entry);
    if (io::mainConsole)   // the line above then goes to the console only; without a console it goes to stderr itself
        content_errors::report("Code/BF2/Menu/Bf2HudBuilder.cpp", line, entry);
}

template<class T> struct Zero { static T value() { return T(); } };
template<> struct Zero<const char*> { static const char* value() { return ""; } };
template<> struct Zero<const wchar_t*> { static const wchar_t* value() { return L""; } };

// The value `name` as the information layer gave it. With the switch on, an unknown one becomes a value of its own that stays 0; the
// HUD nodes keep the pointer, so it lives as long as the program. Main thread only.
template<class T> T* orZero(T* found, const std::string& name)
{
    if (found || !skip() || name.empty())
        return found;
    static std::map<std::string, T> values;
    const typename std::map<std::string, T>::iterator known = values.find(name);
    if (known != values.end())
        return &known->second;
    report(0, "unknown value " + name);
    return &values.insert(std::make_pair(name, Zero<T>::value())).first->second;
}

// Takes the place of Debug in the HUD builder: the same Error, or with the switch on a line in the log.
class Diagnostic
{
public:
    Diagnostic(DebugType type, const char* file, int line, const char* func) : m_type(type), m_file(file), m_line(line), m_func(func) {}
    ~Diagnostic()
    {
        if (skip())
            report(m_line, m_text.str());
        else
            Debug(m_type, m_file, m_line, m_func) << m_text.str();
    }
    template<class T> Diagnostic& operator<<(const T& value) { m_text << value; return *this; }

private:
    Diagnostic(const Diagnostic&);
    Diagnostic& operator=(const Diagnostic&);

    DebugType          m_type;
    const char*        m_file;
    int                m_line;
    const char*        m_func;
    std::ostringstream m_text;
};

} // namespace hud_unknown
} // namespace hfe
} // namespace dice

#endif // MENU_HUDUNKNOWNVALUES_H
