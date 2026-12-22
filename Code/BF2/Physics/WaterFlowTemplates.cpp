// [CHOSEN, not recovered] See WaterFlowTemplates.h.

#include "WaterFlowTemplates.h"
#include "WaterFlow.h"
#include "../Game/Objects/IObject.h"
#include "../Game/Objects/IObjectTemplate.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <vector>

namespace dice {
namespace hfe {
namespace world {
namespace water_flow {

namespace {

const int kMaxTemplates = 16;
const unsigned kMaxPending = 64;

struct Entry
{
    std::string name;      // lower case
    float radius, speed, sink;
};

Entry g_entry[kMaxTemplates];
int g_entryCount = 0;
std::vector<const IObject*> g_pending;

std::string lower(const std::string& s)
{
    std::string out(s);
    for (size_t i = 0; i < out.size(); ++i)
        out[i] = static_cast<char>(std::tolower(static_cast<unsigned char>(out[i])));
    return out;
}

} // anonymous namespace

bool addTemplate(const std::string& templateName, float radius, float speed, float sink)
{
    if (g_entryCount >= kMaxTemplates || templateName.empty() || !(radius > 0.0f) || !std::isfinite(speed)
        || !std::isfinite(sink))
        return false;
    Entry& e = g_entry[g_entryCount++];
    e.name = lower(templateName);
    e.radius = radius; e.speed = speed; e.sink = sink;
    return true;
}

void clearTemplates()
{
    g_entryCount = 0;
    g_pending.clear();
}

int templateCount() { return g_entryCount; }

void noteObject(const IObject* object)
{
    if (g_entryCount == 0 || !object || g_pending.size() >= kMaxPending)
        return;
    const IObjectTemplate* const templ = object->getTemplate();
    if (!templ)
        return;
    const std::string name = lower(templ->getName());
    for (int i = 0; i < g_entryCount; ++i)
    {
        if (g_entry[i].name == name)
        {
            if (std::find(g_pending.begin(), g_pending.end(), object) == g_pending.end())   // added to the grid twice: one volume
                g_pending.push_back(object);
            return;
        }
    }
}

void forgetObject(const IObject* object)
{
    if (!g_pending.empty())
        g_pending.erase(std::remove(g_pending.begin(), g_pending.end(), object), g_pending.end());
}

void resolvePendingObjects()
{
    if (g_pending.empty())
        return;
    std::vector<const IObject*> pending;
    pending.swap(g_pending);
    for (size_t p = 0; p < pending.size(); ++p)
    {
        const IObject* const object = pending[p];
        const std::string name = lower(object->getTemplate()->getName());
        const Vec3& position = object->getAbsolutePosition();
        for (int i = 0; i < g_entryCount; ++i)
        {
            if (g_entry[i].name != name)
                continue;
            if (!addFall(position.x, position.z, g_entry[i].radius, g_entry[i].speed, g_entry[i].sink))
                std::fprintf(stderr, "[openbf2.waterFlowTemplate] %s: volume table full or position invalid\n",
                             name.c_str());
            break;
        }
    }
}

} // namespace water_flow
} // namespace world
} // namespace hfe
} // namespace dice
