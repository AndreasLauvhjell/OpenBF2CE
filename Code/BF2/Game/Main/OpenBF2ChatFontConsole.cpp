// [CHOSEN, not recovered] Client console properties openbf2.hud.chatFontSize and
// openbf2.hud.chatFontFiles (Menu/ChatFontSize.h). Not a recovered Battlefield 2 1.50 command. Client
// images only; the dedicated server does not register them.
//
// A separate translation unit with its own list, so it does not depend on the rest of openbf2.*.

#include "../../Core/ConsoleObjectMacro.h"

#if !DEDICATED

#include "../../Menu/ChatFontSize.h"

#include <string>

namespace dice {
namespace hfe {

namespace {
const char* const kChatFontConsoleTag = "openbf2.chatfont.console";
}

// Access 1, so the typed in-game console can use them.
BF2_CONSOLE_OBJECT("openbf2", 1, 0)

// openbf2.hud.chatFontSize <n>: chat and kill feed font size, 8, 12 (default) or 16. Another size than 12
// loads the chat fonts of that size (<stem>_<n>.dif) and gives the chat rows that height.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.chatFontSize", int, true, menu::chat_font_size::size(),
                              menu::chat_font_size::setSize, kChatFontConsoleTag)
// openbf2.hud.chatFontFiles <a,b,...>: font files (file name only, any case) that have size variants.
BF2_CONSOLE_PROPERTY_FN_NAMED("hud.chatFontFiles", std::string, true, menu::chat_font_size::fontFiles(),
                              menu::chat_font_size::setFontFiles, kChatFontConsoleTag)

// Handed to the console registry by ModuleBF2::init (Core/ModuleRegistry.cpp).
ConsoleObjectList& openBf2ChatFontConsoleObjects()
{
    return consoleBindingList(kChatFontConsoleTag);
}

} // namespace hfe
} // namespace dice

#endif // !DEDICATED
