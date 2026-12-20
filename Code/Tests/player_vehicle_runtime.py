"""[TEMP] Copy the complete production vehicle setter without rewriting its statements."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[2]
source = (root / 'Code/BF2/Game/GameLogic/Player.cpp').read_text()
bodies = re.findall(r'^bool Player::_setVehicle\(world::IObject\* vehicle, int seat\)\n\{[\s\S]*?^}', source, re.M)
if len(bodies) != 1:
    raise ValueError('expected one complete vehicle setter')
fixture = Path(__file__).with_suffix('.cpp').read_text()
Path(sys.argv[1]).write_text(fixture.replace('// VEHICLE_DEFINITION', bodies[0]))
