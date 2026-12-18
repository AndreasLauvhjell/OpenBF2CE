// Descriptor-attested class; source path [INFERRED].
#ifndef BFMEME_ACTIONFUNCTION_H
#define BFMEME_ACTIONFUNCTION_H
#include "Function.h"
#if !DEDICATED
namespace dice { namespace meme {
class Action;
// Complete 17-slot primary table 0x0094B930; action link is borrowed.
class ActionFunction : public Function
{
public:
    ActionFunction();
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool call(System*) override;
    static TypeDescriptor* getClassType();
protected:
    Action* m_action; // +08
};
} }
#endif
#endif
