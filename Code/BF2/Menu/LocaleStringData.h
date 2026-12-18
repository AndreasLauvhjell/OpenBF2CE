// Descriptor-attested localized string data; source placement [INFERRED].
#ifndef MENU_LOCALESTRINGDATA_H
#define MENU_LOCALESTRINGDATA_H
#include "../External/BFMeme/Data.h"
#if !DEDICATED
#include <string>
namespace dice { namespace meme {
// Primary 0x00939DF8 extends StringData's complete interface by invalidate.
class LocaleStringData : public StringData
{
public:
    LocaleStringData();
    ~LocaleStringData() override;
    TypeDescriptor* getType() override;
    unsigned int getObjectSize() override;
    bool setString(System*, const char*) override;
    bool setFloat(System*, float) override;
    float getFloat(System*) override;
    int getCharacter(System*, int) override;
    bool streamProperties(System*, Stream*) override;
    virtual void invalidate(); // +70, BF2.exe 0x007D4CC0
    static TypeDescriptor* getClassType();
protected:
    std::wstring m_cachedText; // retail +0C, native STL; name [INFERRED]
    int m_stringId;            // retail +28
    bool m_cacheValid;         // retail +2C
};
} }
#endif
#endif
