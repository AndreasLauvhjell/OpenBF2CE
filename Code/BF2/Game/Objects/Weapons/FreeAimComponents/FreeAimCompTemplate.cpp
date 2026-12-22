// Path:     [INFERRED] a FreeAimComponents family beside DeviationComponents.
// Contents: [CHOSEN, not recovered] the FreeAimComp template: the free aim values of one weapon.

#include "FreeAimCompTemplate.h"

#include <istream>
#include <ostream>
#include <sstream>
#include <string>

#include "../../../../Core/Ids.h"
#include "../../../../Core/StringUtil.h"
#include "../../../../IO/Stream/IStream.h"

namespace dice {
namespace hfe {
namespace world {

namespace {

// The Red Orchestra 2 hip values (RO2 limits 11 x 8.2 degrees; cameraShare 1 / 1.35, from its free
// aim scale 0.35), see META/notes/gameplay/free-aim-tweak-design.md. zoomTime follows the zoom of the
// field of view (about 0.08 s in run 20261208-215812); sprintTime is this tree's choice.
const float kDefaultYawLimit    = 11.0f;
const float kDefaultPitchLimit  = 8.2f;
const float kDefaultZoomTime    = 0.08f;
const float kDefaultCameraShare = 0.741f;
const float kDefaultSprintTime  = 0.2f;

// The Red Orchestra 2 iron sight values: limits 2.75 x 1.9 degrees and aim scale 0.4
// (cameraShare 1 / 1.4), see META/notes/gameplay/free-aim-ro2-research.md. The limits are given here
// as seen at hip view (BF2FreeAim scales them by the zoom): 4.6 x 3.2 is 2.75 x 1.9 on a rifle sight.
const float kDefaultAdsYawLimit    = 4.6f;
const float kDefaultAdsPitchLimit  = 3.2f;
const float kDefaultAdsCameraShare = 0.714f;
const float kDefaultAdsZoomTime    = 0.2f;    // Andreas' choice in test round FX5
// [CHOSEN, not recovered] How far recoil may take the weapon past the zoomed box, as seen at hip
// view (about 7 degrees on a rifle sight): far enough for a long burst, well inside the screen.
const float kDefaultAdsRecoilLimit = 12.0f;

void writeSetting(std::ostream& script, const char* name, float value, float defaultValue)
{
    if (value != defaultValue)
        script << "ObjectTemplate.freeAim." << name << ' ' << value << std::endl;
}

} // namespace

std::ostream& operator<<(std::ostream& stream, FreeAimShape shape)
{
    return stream << (shape == FreeAimShape_Ellipse ? "ellipse" : "box");
}

std::istream& operator>>(std::istream& stream, FreeAimShape& shape)
{
    std::string token;
    stream >> token;
    if (equalsIgnoreCase(token, "box"))
        shape = FreeAimShape_Box;
    else if (equalsIgnoreCase(token, "ellipse") || equalsIgnoreCase(token, "circle"))
        shape = FreeAimShape_Ellipse;
    return stream;
}

FreeAimCompTemplate::FreeAimCompTemplate()
    : shape(FreeAimShape_Box)
    , yawLimit(kDefaultYawLimit)
    , pitchLimit(kDefaultPitchLimit)
    , zoomTime(kDefaultZoomTime)
    , cameraShare(kDefaultCameraShare)
    , sprintTime(kDefaultSprintTime)
    , ads(-1)
    , adsYawLimit(kDefaultAdsYawLimit)
    , adsPitchLimit(kDefaultAdsPitchLimit)
    , adsCameraShare(kDefaultAdsCameraShare)
    , adsZoomTime(kDefaultAdsZoomTime)
    , adsRecoilLimit(kDefaultAdsRecoilLimit)
    , sprintCenter(1)
    , crosshair(0)
    , rose(1)
    , hitIndicator(1)
    , hideSights(1)
    , swayOnWeapon(0.0f)
    , recoilOnWeapon(0.0f)
    , adsSwayOnWeapon(1.0f)
    , adsRecoilOnWeapon(1.0f)
    , recoilCounter(1.0f)
    , bipod(0)
    , m_refCount(1)
{
}

FreeAimCompTemplate::~FreeAimCompTemplate()
{
}

void FreeAimCompTemplate::addRef() { ++m_refCount; }
int FreeAimCompTemplate::getRef() { return m_refCount; }

int FreeAimCompTemplate::release()
{
    const int remaining = --m_refCount;
    if (remaining == 0)
        delete this;
    return remaining;
}

void* FreeAimCompTemplate::queryInterface(unsigned int iid) const
{
    FreeAimCompTemplate* const self = const_cast<FreeAimCompTemplate*>(this);
    if (iid == IID_IBase || iid == IID_IObjectTemplateComponent || iid == IID_IWeaponCompTemplate)
        return static_cast<IWeaponCompTemplate*>(self);
    if (iid == io::IID_IConsoleSaveable)
        return static_cast<io::IConsoleSaveable*>(self);
    return 0;
}

unsigned int FreeAimCompTemplate::getClassID() const
{
    return CID_FreeAimCompTemplate;
}

unsigned int FreeAimCompTemplate::getInterfaceID()
{
    return IID_IWeaponFreeAimCompTemplate;
}

IObjectComponent* FreeAimCompTemplate::createComponent()
{
    return 0;
}

void FreeAimCompTemplate::objectCreated(IObject*) {}
void FreeAimCompTemplate::objectDestroyed(IObject*) {}
void FreeAimCompTemplate::setTemplate(IObjectTemplate*) {}

void* FreeAimCompTemplate::queryImplementation(unsigned int classId)
{
    return classId == CID_FreeAimCompTemplate ? this : 0;
}

// Writes the authored values back as console script.
bool FreeAimCompTemplate::makeScript(io::IStream* stream)
{
    std::ostringstream script;
    if (shape != FreeAimShape_Box)
        script << "ObjectTemplate.freeAim.shape " << shape << std::endl;
    writeSetting(script, "yawLimit", yawLimit, kDefaultYawLimit);
    writeSetting(script, "pitchLimit", pitchLimit, kDefaultPitchLimit);
    writeSetting(script, "zoomTime", zoomTime, kDefaultZoomTime);
    writeSetting(script, "cameraShare", cameraShare, kDefaultCameraShare);
    writeSetting(script, "sprintTime", sprintTime, kDefaultSprintTime);
    writeSetting(script, "ads", static_cast<float>(ads), -1.0f);
    writeSetting(script, "adsYawLimit", adsYawLimit, kDefaultAdsYawLimit);
    writeSetting(script, "adsPitchLimit", adsPitchLimit, kDefaultAdsPitchLimit);
    writeSetting(script, "adsCameraShare", adsCameraShare, kDefaultAdsCameraShare);
    writeSetting(script, "adsZoomTime", adsZoomTime, kDefaultAdsZoomTime);
    writeSetting(script, "adsRecoilLimit", adsRecoilLimit, kDefaultAdsRecoilLimit);
    writeSetting(script, "sprintCenter", static_cast<float>(sprintCenter), 1.0f);
    writeSetting(script, "crosshair", static_cast<float>(crosshair), 0.0f);
    writeSetting(script, "rose", static_cast<float>(rose), 1.0f);
    writeSetting(script, "hitIndicator", static_cast<float>(hitIndicator), 1.0f);
    writeSetting(script, "hideSights", static_cast<float>(hideSights), 1.0f);
    writeSetting(script, "swayOnWeapon", swayOnWeapon, 0.0f);
    writeSetting(script, "recoilOnWeapon", recoilOnWeapon, 0.0f);
    writeSetting(script, "adsSwayOnWeapon", adsSwayOnWeapon, 1.0f);
    writeSetting(script, "adsRecoilOnWeapon", adsRecoilOnWeapon, 1.0f);
    writeSetting(script, "recoilCounter", recoilCounter, 1.0f);
    writeSetting(script, "bipod", static_cast<float>(bipod), 0.0f);

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
