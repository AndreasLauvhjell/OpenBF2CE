// Header placement [INFERRED]; Wrapper.cpp is attested by ELF FILE symbols.
#ifndef IO_CONSOLE_WRAPPER_H
#define IO_CONSOLE_WRAPPER_H
#include "../../Core/ConsoleObject.h"
#include "Object.h"
namespace dice { namespace hfe { namespace console {
// Owns an Object published through the legacy ConsoleObjects registry.
// ELF vtable 0x088DCFA0; allocation is two pointers (8 bytes on ia-32).
class Wrapper : public ConsoleObject
{
public:
    explicit Wrapper(Object* object) : m_object(object) {}
    ~Wrapper() override;
    void* getObject() const override;
    const char* getObjectName() const override;
    const char* getFunctionName() const override;
    int getType() const override;
    int getAccess() const override;
    unsigned char getCategory() const override;
    const char* getReturnType() const override;
    const char* getArgType(int) const override;
    int getMinNoArgs() const override;
    int getMaxNoArgs() const override;
    bool isActive() const override;
    bool hasRange() const override;
    std::pair<const void*, const void*> getRange() const override;
    std::pair<std::string, std::string> getRangeAsString() const override;
    std::string getDeltaAsString() const override;
    bool hasReturnValue() const override;
    bool isDynamic() const override;
    bool isSetGet() const override;
    bool hasBundledType() const override;
    std::string getTypeDescription() const override;
    std::string execute(std::string*, int) override;
    void* getActiveObject() const;
private:
    Object* m_object; // ELF +4, owned
};
} } }
#endif
