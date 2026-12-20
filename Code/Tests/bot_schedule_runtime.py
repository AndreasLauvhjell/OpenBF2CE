"""[TEMP] Extract the unchanged production scheduling body into a bounded observer fixture."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[2]
source = (root / 'Code/BF2/AI/AIDLL/AI/Main/BotManager.cpp').read_text()
header = (root / 'Code/BF2/AI/AIDLL/AI/Main/BotManager.h').read_text()
body = re.findall(r'^void BotManager::action\(const double& budget\)\n\{[\s\S]*?^}', source, re.M)
update = re.findall(r'^    struct BMUpdate\n    \{[\s\S]*?^    };', header, re.M)
if len(body) != 1 or len(update) != 1:
    raise ValueError('expected one production action and one update declaration')
fixture = Path(__file__).with_suffix('.cpp').read_text()
# Use the production clock carrier introduced alongside the scheduling arithmetic.
timer = root / 'Code/BF2/AI/AIInterface/BFKnowledge/BFTimer.h'
fixture = f'#include "{timer}"\nusing dice::hfe::ai::UpdateTimeScalar;\n' + fixture
Path(sys.argv[1]).write_text(fixture.replace('// UPDATE_DECLARATION', update[0])
                           .replace('// ACTION_DEFINITION', body[0]))
