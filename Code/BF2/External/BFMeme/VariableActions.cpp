#if defined(_MSC_VER) && !defined(_M_IX86)
#include "../../Platform/NumericPolicyCheck.h"
#endif

// Path [INFERRED] beside the BFMeme SetVariableAction family.
#include "VariableActions.h"
#if !DEDICATED
#include "Data.h"
#include "NativeSavedDispatch.h"
#include "Stream.h"
#include "System.h"
#include "TypeDescriptor.h"
#include "../../Platform/X87Compat.h"
namespace dice { namespace meme {
// BF2.exe 0x00832EE0
SetStringAction::SetStringAction() : m_variable(nullptr), m_data(nullptr) {}
// BF2.exe 0x00832F00
ToggleVariableAction::ToggleVariableAction() : m_variable(nullptr) {}
// BF2.exe 0x00832F20
ModifyVariableAction::ModifyVariableAction() : m_variable(nullptr), m_modify(0.0f), m_limit(0.0f) {}
// BF2.exe 0x008331F0
SetVariableArrayAction::SetVariableArrayAction() : m_index(nullptr) {}

// BF2.exe 0x00832F90; descriptor 0x0094CCEC derives from Action, not SetVariableAction.
TypeDescriptor* SetStringAction::getClassType()
{
    // BF2.exe 0x00832EE0 create; BF2.exe 0x00832D90 addInstance;
    // BF2.exe 0x00832DA0 removeInstance; BF2.exe 0x00832DB0 getInstanceCount.
    static ClassTypeDescriptor<SetStringAction, Action> type("dice::meme::SetStringAction");
    return &type;
}
// BF2.exe 0x00832F90
TypeDescriptor* SetStringAction::getType() { return getClassType(); }
// BF2.exe 0x00834800
unsigned int SetStringAction::getObjectSize() { return sizeof(SetStringAction); }
// BF2.exe 0x00832FD0; descriptor 0x0094CD0C.
TypeDescriptor* ToggleVariableAction::getClassType()
{
    // BF2.exe 0x00832F00 create; BF2.exe 0x00832DC0 addInstance;
    // BF2.exe 0x00832DD0 removeInstance; BF2.exe 0x00832DE0 getInstanceCount.
    static ClassTypeDescriptor<ToggleVariableAction, Action> type("dice::meme::ToggleVariableAction");
    return &type;
}
// BF2.exe 0x00832FD0
TypeDescriptor* ToggleVariableAction::getType() { return getClassType(); }
// BF2.exe 0x00834A10
unsigned int ToggleVariableAction::getObjectSize() { return sizeof(ToggleVariableAction); }
// BF2.exe 0x00833010; descriptor 0x0094CD2C.
TypeDescriptor* ModifyVariableAction::getClassType()
{
    // BF2.exe 0x00832F20 create; BF2.exe 0x00832DF0 addInstance;
    // BF2.exe 0x00832E00 removeInstance; BF2.exe 0x00832E10 getInstanceCount.
    static ClassTypeDescriptor<ModifyVariableAction, Action> type("dice::meme::ModifyVariableAction");
    return &type;
}
// BF2.exe 0x00833010
TypeDescriptor* ModifyVariableAction::getType() { return getClassType(); }
// BF2.exe 0x008346F0
unsigned int ModifyVariableAction::getObjectSize() { return sizeof(ModifyVariableAction); }
// BF2.exe 0x00833130; descriptor 0x0094CDAC.
TypeDescriptor* SetVariableArrayAction::getClassType()
{
    // BF2.exe 0x008331F0 create; BF2.exe 0x00832EB0 addInstance;
    // BF2.exe 0x00832EC0 removeInstance; BF2.exe 0x00832ED0 getInstanceCount.
    static ClassTypeDescriptor<SetVariableArrayAction, SetVariableAction> type("dice::meme::SetVariableArrayAction");
    return &type;
}
// BF2.exe 0x00833130
TypeDescriptor* SetVariableArrayAction::getType() { return getClassType(); }
// BF2.exe 0x008346F0
unsigned int SetVariableArrayAction::getObjectSize() { return sizeof(SetVariableArrayAction); }
// BF2.exe 0x008330F0; descriptor 0x0094CD8C; factory BF2.exe 0x00833220 calls Sine's constructor.
TypeDescriptor* SetVariableSinusAction::getClassType()
{
    // BF2.exe 0x00833220 create; BF2.exe 0x00832E80 addInstance;
    // BF2.exe 0x00832E90 removeInstance; BF2.exe 0x00832EA0 getInstanceCount.
    static ClassTypeDescriptor<SetVariableSinusAction, SetVariableSineAction> type("dice::meme::SetVariableSinusAction");
    return &type;
}
// BF2.exe 0x008330F0
TypeDescriptor* SetVariableSinusAction::getType() { return getClassType(); }
// BF2.exe 0x00828D50
unsigned int SetVariableSinusAction::getObjectSize() { return sizeof(SetVariableSinusAction); }
namespace {
// BF2.exe 0x00870E80, BF2.exe 0x00870ED0, BF2.exe 0x00870F20,
// BF2.exe 0x00871010, BF2.exe 0x00871060: shared eager/lazy descriptors.
TypeDescriptor* const registeredSetStringActionType = SetStringAction::getClassType();
TypeDescriptor* const registeredToggleVariableActionType = ToggleVariableAction::getClassType();
TypeDescriptor* const registeredModifyVariableActionType = ModifyVariableAction::getClassType();
TypeDescriptor* const registeredSetVariableSinusActionType = SetVariableSinusAction::getClassType();
TypeDescriptor* const registeredSetVariableArrayActionType = SetVariableArrayAction::getClassType();
}
// BF2.exe 0x00832780: folded with SetVariableAction's identical visitor.
bool SetStringAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_variable, "Variable", nullptr)) return false;
    return stream->streamData(system, m_data, "Data", nullptr) != false;
}
// BF2.exe 0x00832820
bool SetStringAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_variable && m_data)
    {
        char buffer[1024];
        m_data->getString(system, buffer, 1024);
        m_variable->setString(system, buffer);
    }
    return false;
}
// BF2.exe 0x00832870
bool ToggleVariableAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    return stream->streamData(system, m_variable, "Variable", nullptr) != false;
}
// BF2.exe 0x008328B0
bool ToggleVariableAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_variable)
    {
        const float value = m_variable->getFloat(system);
        m_variable->setFloat(system, value == 0.0f ? 1.0f : 0.0f);
    }
    return false;
}
// BF2.exe 0x00832900
bool ModifyVariableAction::streamProperties(System* system, Stream* stream)
{
    if (!Action::streamProperties(system, stream)) return false;
    if (!stream->streamData(system, m_variable, "Variable", nullptr)) return false;
    if (!stream->streamFloat(&m_modify, "Modify value")) return false;
    return stream->streamFloat(&m_limit, "Limit value") != false;
}
// BF2.exe 0x00832970
bool ModifyVariableAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    using namespace bf2x87;
    if (m_variable)
    {
        const float current = m_variable->getFloat(system);
        const Real sum = add(wide(current), wide(m_modify));
        float value = store(sum);
        if (m_modify < 0.0f)
        {
            if (sum < wide(m_limit)) value = m_limit;
        }
        else if (m_modify > 0.0f)
        {
            if (sum > wide(m_limit)) value = m_limit;
        }
        m_variable->setFloat(system, value);
    }
    return false;
}
// BF2.exe 0x00832CB0
bool SetVariableArrayAction::streamProperties(System* system, Stream* stream)
{
    if (!SetVariableAction::streamProperties(system, stream)) return false;
    return stream->streamData(system, m_index, "Index", nullptr) != false;
}
// BF2.exe 0x00832CF0
bool SetVariableArrayAction::execute(System* system, const Rect*, const NodeState*, const NodeInputEvent*)
{
    if (m_variable && m_data && m_index)
    {
#if defined(_MSC_VER)
        // MSVC's single-destructor Data table: capture +40 before either callback.
        // This is an intra-image call; the native arm uses its compiler-derived member slot.
        using Setter = bool (__thiscall*)(Data*, System*, int, float);
        void* const* const methods = *reinterpret_cast<void* const* const*>(m_variable);
        const Setter setter = reinterpret_cast<Setter>(methods[0x40 / 4]);
#else
        // [CHOSEN, not recovered] Native ABI selection for the PE's saved Data table.
        native_dispatch::SavedVirtual<decltype(&Data::setFloatElement)> setter(m_variable, &Data::setFloatElement);
#endif
        Data* const indexData = m_index; // Retained across the source callback.
        const float value = m_data->getFloat(system);
        const int index = bf2x87::toIntTruncate(bf2x87::wideExact(indexData->getFloat(system)));
        setter(m_variable, system, index, value); // Reload receiver, preserve captured implementation.
    }
    return false;
}
// BF2.exe 0x00832C50
bool SetVariableSinusAction::onCreate(System* system)
{
    systemPrintf(system, "Meme: Warning: DEPRECATED, SetVariableSinusAction should be replaced with SetVariableSineAction\r\n");
    return Object::onCreate(system);
}
// BF2.exe 0x00832C80
bool SetVariableSinusAction::visit0x34(System* system, Stream* stream)
{
    systemPrintf(system, "Meme: Warning: DEPRECATED, SetVariableSinusAction should be replaced with SetVariableSineAction\r\n");
    return Object::visit0x34(system, stream);
}
#if defined(_M_IX86)
static_assert(sizeof(SetStringAction) == 12, "client SetStringAction storage");
static_assert(sizeof(ToggleVariableAction) == 8, "client ToggleVariableAction storage");
static_assert(sizeof(ModifyVariableAction) == 16, "client ModifyVariableAction storage");
static_assert(sizeof(SetVariableArrayAction) == 16, "client SetVariableArrayAction storage");
static_assert(sizeof(SetVariableSinusAction) == 20, "client SetVariableSinusAction storage");
#endif
} }
#endif
