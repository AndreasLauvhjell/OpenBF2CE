// [TEMP] [CHOSEN, not recovered] Device-free observers for client UI checks.
// Only font metrics, font loading and draw submission are modeled; no device is opened.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <list>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#define private public
#define protected public
#include "../BF2/Menu/Bf2Style.h"
#include "../BF2/Menu/Bf2CompassNode.h"
#include "../BF2/Menu/Bf2HudBuilder.h"
#include "../BF2/Menu/Bf2NewListBoxNode.h"
#include "../BF2/Menu/Bf2EditNode.h"
#include "../BF2/Menu/BfListBoxData.h"
#include "../BF2/Menu/Bf2ActionListAction.h"
#include "../BF2/External/BFMeme/System.h"
#include "../BF2/External/BFMeme/Node.h"
#include "../BF2/External/BFMeme/Data.h"
#undef protected
#undef private
#include "../BF2/Menu/Font.h"
#include "../BF2/Core/Debug.h"
#include "../BF2/Game/HudInformationLayer.h"
#include "../BF2/Game/Main/BF2ClientSeams.h"
#include "../BF2/External/BFMeme/TypeDescriptor.h"
using namespace dice::meme;
using namespace dice::hfe;
using dice::hfe::hud::Bf2HudBuilder;
static int checks, failures;
#define CHECK(value) do { ++checks; if (!(value)) { ++failures; \
    std::fprintf(stderr, "FAIL %d: %s\n", __LINE__, #value); } } while (0)
static int finish()
{
    std::printf("%d checks, %d failures\n", checks, failures);
    std::fflush(nullptr);
    std::_Exit(failures ? 1 : 0);
}
struct UiSystem : dice::meme::System
{
    UiSystem() : System(800, 600), font("fixture") {}
    dice::hfe::menu::Font font;
    FontHandle loaded = 0;
    std::vector<int> glyphs;
    std::vector<float> glyphX;
    std::vector<TextureHandle> textures;
    std::vector<float> textureX;
    float getFontHeight(FontHandle) override { return 12.0f; }
    FontHandle loadFont(const char*) override { return loaded; }
    bool getGlyphMetrics(int, FontHandle, GlyphMetrics* m) override
    { *m = {1.0f, 8.0f, 1.0f, 10.0f, 0.0f}; return true; }
    bool drawCharacter(int c, FontHandle, Quad* q) override
    { glyphs.push_back(c); glyphX.push_back(q->corners[0].x); return true; }
    bool drawTexture(TextureHandle t, Quad* q) override
    { textures.push_back(t); textureX.push_back(q->corners[0].x); return true; }
};
struct CharacterData : Data
{
    std::vector<int> text;
    explicit CharacterData(std::initializer_list<int> value) : text(value) {}
    int getCharacterElement(System*, int, int i) override
    { return i >= 0 && i < static_cast<int>(text.size()) ? text[i] : 0; }
    int getCharacter(System* system, int i) override
    { return i >= 0 && i < static_cast<int>(text.size()) ? text[i] : 0; }
};
