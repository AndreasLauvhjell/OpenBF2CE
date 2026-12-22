// [CHOSEN, not recovered] Live on/off switches for the mod's visible name tag changes. Not retail.
// Client console, object openbf2 (bound in Geom/NametagManagerConsole.cpp); each value can also be
// saved in Settings/openbf2-clientsettings.con. Default 1 (the mod's behaviour); 0 gives the retail
// behaviour, whose code path is kept next to each switch.
//   openbf2.hud.3d.nametag.commanderYellow   1 = the friendly commander's tag, its name in the score list
//                                            and its name in the squad list are yellow. 0 = retail blue
//                                            tag and the normal list colours. (Chat colours are not here.)
//   openbf2.hud.3d.nametag.commanderFlashBlue  1 = a yellow tag flashes blue on radio and help calls.
//                                            0 = retail: flashes yellow, white if already yellow.
//   openbf2.hud.3d.nametag.extraSquadIcons   1 = squads 7 to 9 get their own leader icons. 0 = retail
//                                            ids (squad 7 shows the vehicle drop icon, 8 and 9 none).
//   openbf2.hud.3d.flag.heightFix            1 = the control point icon follows the highest flag point
//                                            and is read again while the game runs. 0 = retail: pole
//                                            height + 1 m, read once when the tag is made.
#ifndef GEOM_NAMETAGOPTIONS_H
#define GEOM_NAMETAGOPTIONS_H

namespace dice { namespace hfe { namespace nametag_options {

struct State
{
    bool commanderYellow;
    bool commanderFlashBlue;
    bool extraSquadIcons;
    bool flagHeightFix;
    double flagHeightClock;     // seconds since the last refresh of the control point icon heights
    bool flagHeightDue;         // true during the update ticks that must read the heights again
    bool flagHeightForce;       // a switch changed: refresh on the next tick
    State() : commanderYellow(true), commanderFlashBlue(true), extraSquadIcons(true), flagHeightFix(true),
              flagHeightClock(0.0), flagHeightDue(false), flagHeightForce(true) {}
};

inline State& state()
{
    static State s;
    return s;
}

inline bool commanderYellow()                { return state().commanderYellow; }
inline void setCommanderYellow(bool on)      { state().commanderYellow = on; }
inline bool commanderFlashBlue()             { return state().commanderFlashBlue; }
inline void setCommanderFlashBlue(bool on)   { state().commanderFlashBlue = on; }
inline bool extraSquadIcons()                { return state().extraSquadIcons; }
inline void setExtraSquadIcons(bool on)      { state().extraSquadIcons = on; }
inline bool flagHeightFix()                  { return state().flagHeightFix; }
inline void setFlagHeightFix(bool on)        { state().flagHeightFix = on; state().flagHeightForce = true; }

// The control point icon height is read again at most this often (seconds), not on every update tick.
// The pole height is replaced by the measured bounding box after the tag exists, so the value made when
// the tag was created can be too low for a short while; a refresh corrects it.
const double kFlagHeightInterval = 0.5;

// Called once per NametagManager::update with the frame time. Decides whether this tick refreshes.
inline void tickFlagHeight(double frameDelta)
{
    State& s = state();
    s.flagHeightClock += frameDelta;
    if (s.flagHeightForce || s.flagHeightClock >= kFlagHeightInterval)
    {
        s.flagHeightDue = true;
        s.flagHeightClock = 0.0;
        s.flagHeightForce = false;
    }
    else
        s.flagHeightDue = false;
}
inline bool flagHeightRefreshDue()           { return state().flagHeightDue; }

}}} // namespace dice::hfe::nametag_options

#endif
