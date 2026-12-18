// Descriptor-attested locale aggregation family; source placement and field names [INFERRED].
#ifndef MENU_BFLOCALEDATA_H
#define MENU_BFLOCALEDATA_H
#include "../External/BFMeme/Data.h"
#include "../External/BFMeme/Node.h"
#if !DEDICATED
#include <string>
namespace dice { namespace meme {
class BfLocaleNode;
class BfLocaleStringData;
class BfLocaleData : public Data
{
    friend class BfLocaleNode;
    friend class BfLocaleStringData;
public:
    BfLocaleData();
    ~BfLocaleData() override;
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    void resetLocale(System*);
    std::wstring localize(const std::string& key);
    static TypeDescriptor* getClassType();
protected:
    std::string m_text;           // retail +08, not read by the inspected bodies
    Data* m_valid;               // +24, borrowed
    int m_translated, m_previous; // +28,+2C
    int m_registered;            // +30
};
class BfLocaleNode : public Node
{
public:
    BfLocaleNode();
    ~BfLocaleNode() override;
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool updateSelf(System*, const NodeState*, const Rect*, float) override;
    static TypeDescriptor* getClassType();
protected:
    Data* m_locale; // retail +08, constrained to BfLocaleData by the stream
    bool m_flag;   // +0C, not read by the inspected bodies
    int m_stable;  // +10; a count change does not reset it
};
// Primary 0x009374A8 retains Data's complete 28-slot interface.
class BfLocaleStringData : public Data
{
public:
    explicit BfLocaleStringData(const char* name = nullptr);
    ~BfLocaleStringData() override;
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool streamProperties(System*, Stream*) override;
    bool setFloat(System*, float) override;
    bool setString(System*, const char*) override;
    float getFloat(System*) override;
    int getCharacter(System*, int) override;
    static TypeDescriptor* getClassType();
protected:
    std::wstring m_text;        // retail +08
    Data* m_valid;              // +24, borrowed
    Data* m_stringId;           // +28, borrowed
    Data* m_locale;             // +2C, constrained to BfLocaleData
    bool m_register, m_counted, m_newline; // +30..32
};
} }
#endif
#endif
