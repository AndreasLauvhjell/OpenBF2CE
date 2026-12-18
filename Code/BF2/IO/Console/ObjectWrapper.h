// Header placement [INFERRED]; ObjectWrapper.cpp is attested by ELF FILE symbols.
#ifndef IO_CONSOLE_OBJECTWRAPPER_H
#define IO_CONSOLE_OBJECTWRAPPER_H
#include "Object.h"
#include "../../Core/ConsoleObject.h"
namespace dice { namespace hfe { namespace console {
// Owns a legacy binding and adapts its string arguments to the Object interface.
// ELF vtable 0x088DCE00, allocation size 0x14 on ia-32.
class ObjectWrapper : public Object
{
public:
    explicit ObjectWrapper(ConsoleObject*);
    ~ObjectWrapper() override;
    int executeBinary(unsigned char*, int, std::string*, void*) const override;
    int compile(std::string*, int, unsigned char*) const override;
    int getMaxNumArgs() const override;
    int getMinNumArgs() const override;
    unsigned int getFlags() const override;
    const char* getArgTypeName(int) const override;
private:
    ConsoleObject* m_binding; // ELF +0x10, owned
};
} } }
#endif
