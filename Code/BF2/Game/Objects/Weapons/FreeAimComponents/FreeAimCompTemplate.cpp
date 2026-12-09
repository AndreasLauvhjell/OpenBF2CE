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

    const std::string text = script.str();
    return stream->write(text.c_str(), static_cast<unsigned int>(text.length())) == text.length();
}

} // namespace world
} // namespace hfe
} // namespace dice
