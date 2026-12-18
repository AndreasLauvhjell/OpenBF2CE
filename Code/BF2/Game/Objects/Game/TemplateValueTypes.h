// Text forms retained by the original object-template registration unit.
// [INFERRED] Header placement; enum type names are attested by the ELF symbols.
#ifndef GAME_OBJECTS_GAME_TEMPLATEVALUETYPES_H
#define GAME_OBJECTS_GAME_TEMPLATEVALUETYPES_H

#include <iosfwd>

namespace dice { namespace hfe { namespace world {

enum AmmoType : int {};
enum AmmoBar : int {};
enum CrossHairType : int {};
enum ControlPointType : int {};
enum ToolTipType : int;

std::ostream& operator<<(std::ostream&, AmmoType);
std::istream& operator>>(std::istream&, AmmoType&);
std::ostream& operator<<(std::ostream&, AmmoBar);
std::istream& operator>>(std::istream&, AmmoBar&);
std::ostream& operator<<(std::ostream&, CrossHairType);
std::istream& operator>>(std::istream&, CrossHairType&);
std::ostream& operator<<(std::ostream&, ToolTipType);

} } }
#endif
