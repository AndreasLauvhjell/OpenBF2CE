// [CHOSEN, not recovered] OpenBF2 mod: size of the in-game chat and kill feed text. Not retail.
//
// Client console (object openbf2, bound in Game/Main/OpenBF2ChatFontConsole.cpp):
//   openbf2.hud.chatFontSize <n>         Chat font size. 12 (default) is retail. Another value makes the
//                                        chat nodes use the size-<n> files of the chat fonts: a listed
//                                        font "<stem>_<digits>.dif" is swapped for "<stem>_<n>.dif"
//                                        (for example Fonts/ingameChatFontSdf_8.dif ->
//                                        Fonts/ingameChatFontSdf_16.dif). A missing file keeps the font
//                                        the node has. 12 swaps back to the retail files.
//   openbf2.hud.chatFontFiles <a,b,...>  Comma-separated font files that have size variants. Only the
//                                        file name counts, without case. Default: the retail chat fonts
//                                        (ingameChatFontOutline_8, ingameChatFontLocalOutline_8, which
//                                        the Say labels also use) and their SDF versions.
//
// The swap happens when a node paints (chat list, chat input, text nodes through Style and Bf2Style), so
// the value works from the console, from the mod's Init.con, from a client settings file and later from
// a main menu option, at any time. A list node whose first font is a size variant also gets its row
// height scaled by <n>/12, so the 12-unit chat rows become 16 units with the size-16 fonts. Chat and kill feed
// share that list. Lines already in the list keep their old line breaks.
//
// The chat list keeps each message kind in a fixed block of rows (HudChat::rebuildRows). Taller rows
// would push the lower blocks (personal messages, questions) out of the list node, so with taller rows
// the blocks are moved up to about the height they have at 12 (remapChatRows). A size change rebuilds the
// rows once, which clears the chat. The background box behind the chat input (picture node SayBg) grows
// by <n>/12 (scaleChatBox).
#ifndef MENU_CHATFONTSIZE_H
#define MENU_CHATFONTSIZE_H
#include "../Core/BuildConfig.h"
#if !DEDICATED
#include <cstdint>
#include <string>

namespace dice { namespace meme { class System; struct Rect; } }

namespace dice { namespace hfe { namespace menu {
namespace chat_font_size {

const int kRetailSize = 12;
const int kMinSize = 8;
const int kMaxSize = 32;

// The chat font size setting, kMinSize..kMaxSize.
int size();
// Stores the clamped value. Nodes switch their fonts the next time they paint.
void setSize(int value);

// The comma-separated font file list.
std::string fontFiles();
void setFontFiles(const std::string& files);

// Swaps `font` (a font handle of `system`) for the file the setting asks for: the size variant of a
// listed font, or the listed font again at size 12. Answers whether `font` changed. Fonts that are not
// listed and not a variant are left alone.
bool chooseFont(meme::System* system, std::intptr_t& font);

// Called by a list node before it paints, after chooseFont. When the node's first font is a size
// variant, keeps rowHeight at the streamed row height times variant size / kRetailSize; otherwise
// restores the streamed value. The streamed value is remembered per node, so a later re-stream of the
// row height is taken as the new base. spacing is the node's gap between rows; it sets the row pitch
// remapChatRows works with.
void applyRowHeight(const void* node, std::intptr_t firstFont, float& rowHeight, float spacing);
// Drops everything remembered for a node that is being destroyed.
void forgetNode(const void* node);

// Called by HudChat::rebuildRows after the retail block layout. firstRow and capacity are HudChat's
// nine-entry arrays; the blocks are filled in the order 1, 2, 0, 7, 8. When the list node paints taller
// rows than it streamed, each block start moves to its retail start times streamed pitch / current pitch,
// but never into the block above it. node is the list node that shows the chat (null: no change).
void remapChatRows(const void* node, int* firstRow, const int* capacity);
// True when the node's row pitch changed since the last remapChatRows for it, so HudChat must rebuild
// its rows.
bool chatRowsStale(const void* node);

// The row height the chat list node paints with now; before its first paint, the chat font size.
float chatRowHeight(const void* node);

// For a picture node named in the chat box list (SayBg): writes bounds with width and height times
// size / kRetailSize into scaled and answers true while the size is not kRetailSize.
bool scaleChatBox(const char* nodeName, const meme::Rect& bounds, meme::Rect& scaled);

} } } }
#endif
#endif
