// Header placement [INFERRED]; Object.cpp is attested by the ELF FILE symbols.
#ifndef IO_CONSOLE_OBJECT_H
#define IO_CONSOLE_OBJECT_H
#include <string>
namespace dice { namespace hfe { namespace console {

// Typed command and property interface. Names and registration IDs are borrowed metadata.
// ELF vtable 0x088DCDA0; offsets below are for the original ia-32 object, not native STL.
class Object
{
public:
    virtual ~Object();
    virtual int executeBinary(unsigned char*, int, std::string*, void*) const;
    virtual int compile(std::string*, int, unsigned char*) const;
    virtual std::string execute(std::string*, int, void*) const;
    virtual int getMaxNumArgs() const = 0;
    virtual int getMinNumArgs() const = 0;
    virtual unsigned int getFlags() const = 0;
    virtual const char* getArgTypeName(int) const = 0;
    virtual void* applyConverter(void*) const;
    virtual void* getReturnObjectPtr(void*) const;
    virtual const char* getReturnObjectName() const;

    // Field names [INFERRED]; offsets established by ObjectWrapper and Manager.
    const char* m_name; // ELF +4
    const char* m_type; // ELF +8; null selects the global completion group
    unsigned int m_id; // ELF +0xC; written by Manager::registerObjects
};
} } }
#endif
