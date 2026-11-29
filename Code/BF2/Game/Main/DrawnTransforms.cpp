// [CHOSEN, not recovered] Last-drawn soldier transforms for openbf2.effects.bloodSync 2. See
// DrawnTransforms.h.

#include "DrawnTransforms.h"

#include <vector>

namespace dice {
namespace hfe {
namespace drawn_transforms {

namespace {

struct Record
{
    const world::IObject* object;
    Mat4                  drawn;
};

std::vector<Record>& records()
{
    static std::vector<Record> value;
    return value;
}

} // namespace

void beginFrame()
{
    records().resize(0);
}

void record(const world::IObject* object, const Mat4& drawn)
{
    Record entry;
    entry.object = object;
    entry.drawn = drawn;
    records().push_back(entry);
}

const Mat4* find(const world::IObject* object)
{
    std::vector<Record>& list = records();
    for (std::vector<Record>::const_iterator it = list.begin(); it != list.end(); ++it)
    {
        if (it->object == object)
            return &it->drawn;
    }
    return 0;
}

} // namespace drawn_transforms
} // namespace hfe
} // namespace dice
