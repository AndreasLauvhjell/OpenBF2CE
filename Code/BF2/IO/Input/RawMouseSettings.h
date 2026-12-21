// [CHOSEN, not recovered] The mouse backend choice: DirectInput (retail, default) or Raw Input.
//
// openbf2.input.rawMouse 0/1 sets it at any time (console, menu, openbf2-clientsettings.con);
// MouseDevice switches on its next poll. The +rawMouse launch option wins for the whole run.

#ifndef IO_INPUT_RAWMOUSESETTINGS_H
#define IO_INPUT_RAWMOUSESETTINGS_H

namespace dice {
namespace hfe {
namespace io {
namespace rawmouse {

struct Choice
{
    bool requested;
    bool fromCommandLine;
};

// One instance per image.
inline Choice& choice()
{
    static Choice value = { false, false };
    return value;
}

inline bool requested()       { return choice().requested; }
inline bool fromCommandLine() { return choice().fromCommandLine; }

inline void setFromCommandLine(bool on)
{
    choice().requested = on;
    choice().fromCommandLine = true;
}

// False when the command line already decided.
inline bool setRequested(bool on)
{
    if (choice().fromCommandLine)
        return choice().requested == on;
    choice().requested = on;
    return true;
}

} // namespace rawmouse
} // namespace io
} // namespace hfe
} // namespace dice

#endif // IO_INPUT_RAWMOUSESETTINGS_H
