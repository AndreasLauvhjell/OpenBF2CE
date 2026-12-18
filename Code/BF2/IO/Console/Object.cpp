// Object.cpp is attested by the ELF FILE symbols. Directory [INFERRED].
#include "Object.h"
namespace dice { namespace hfe { namespace console {
// ELF 0x08458EE0 / 0x08458EF0.
Object::~Object() = default;
// ELF 0x08458F10 and 0x08458F20 return zero without touching their arguments.
int Object::executeBinary(unsigned char*, int, std::string*, void*) const { return 0; }
int Object::compile(std::string*, int, unsigned char*) const { return 0; }
// ELF 0x08458DC0 uses a fixed 256-byte argument buffer and ignores both byte counts.
std::string Object::execute(std::string* args, int count, void* object) const
{
    std::string result;
    unsigned char data[256];
    if (count > getMaxNumArgs()) return "ERROR, To many args";
    if (count < getMinNumArgs()) return "ERROR, To few args";
    compile(args, count, data);
    executeBinary(data, count, &result, object);
    return result;
}
// ELF 0x08458F30 / 0x08458F40 / 0x08458F50.
void* Object::applyConverter(void* object) const { return object; }
void* Object::getReturnObjectPtr(void*) const { return nullptr; }
const char* Object::getReturnObjectName() const { return nullptr; }
} } }
