// ObjectWrapper.cpp is attested by the ELF FILE symbols. Directory [INFERRED].
#include "ObjectWrapper.h"
#include <cstring>
namespace dice { namespace hfe { namespace console {
// ELF 0x08458F60 / 0x08458FB0; preserve the metadata call order and unwritten ID.
ObjectWrapper::ObjectWrapper(ConsoleObject* binding)
{
    const char* name = binding->getFunctionName();
    const char* type = binding->getObjectName();
    m_name = name;
    m_binding = binding;
    m_type = type;
}
// ELF 0x08459000 / 0x08459030 / 0x08459060.
ObjectWrapper::~ObjectWrapper() { delete m_binding; }
// ELF 0x084590A0 uses ten strings and consumes NUL-terminated records without bounds checks.
int ObjectWrapper::executeBinary(unsigned char* data, int count, std::string* result, void*) const
{
    std::string args[10];
    int bytes = 0;
    for (int i = 0; i < count; ++i)
    {
        args[i].assign(reinterpret_cast<char*>(data + bytes));
        bytes += static_cast<int>(args[i].size()) + 1;
    }
    *result = m_binding->execute(args, count);
    return bytes;
}
// ELF 0x084591D0 includes each terminator in the copied byte count.
int ObjectWrapper::compile(std::string* args, int count, unsigned char* data) const
{
    int bytes = 0;
    for (int i = 0; i < count; ++i)
    {
        const unsigned int size = static_cast<unsigned int>(args[i].size()) + 1;
        std::memcpy(data + bytes, args[i].c_str(), size);
        bytes += size;
    }
    return bytes;
}
// ELF 0x08459230 / 0x08459250.
int ObjectWrapper::getMaxNumArgs() const { return m_binding->getMaxNoArgs(); }
int ObjectWrapper::getMinNumArgs() const { return m_binding->getMinNoArgs(); }
// ELF 0x08459270.
unsigned int ObjectWrapper::getFlags() const
{
    unsigned int flags = m_binding->hasReturnValue() ? 0x40 : 0x60;
    const int type = m_binding->getType();
    if (type == 1) flags |= 0x1a;
    else if (type == 2) flags |= 0x0a;
    else if (type == 3) flags |= 0x12;
    return flags;
}
// ELF 0x084592F0: result is index zero, arguments are one-based.
const char* ObjectWrapper::getArgTypeName(int index) const
{
    return index == 0 ? m_binding->getReturnType() : m_binding->getArgType(index - 1);
}
} } }
