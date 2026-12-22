# Latin-1 names and chat

Branch: `delta/ce/feature/latin-1-names-chat` (based on `f8cd6928e`).

## What the feature does

- Chat input accepts the Latin-1 characters 0xA0-0xFF (for example the Nordic letters).
- Menu text fields and profile/account names accept the same range.
- Bytes that are not valid UTF-8 are decoded by the menu text code as Latin-1 / Windows-1252
  instead of U+FFFD, so names that arrive as single bytes are shown correctly.
- Windows-1252 bytes 0x80-0x9F (euro sign, curly quotes, S/Z caron, ...) are mapped to the
  glyphs the fonts store under their Unicode code points. A font that has the raw byte code
  keeps using it.
- The server keeps player names up to 31 characters (the base keeps 27, retail keeps 23).
  31 is the most `CreatePlayerEvent` and `ChangePlayerNameEvent` carry.
- The scoreboard/list-box fix: `DifFont::getGlyphMetrics` and `DifFont::getKerning` convert
  negative (sign-extended) chars with `static_cast<unsigned char>`, so bytes above 0x7F are
  measured with the right glyph.

## How to use it

1. Build client and server from this branch. Both must run this code.
2. Type the characters in chat or in a name field (for example the Nordic letters).
3. Typing 0x80-0x9F directly is still refused in chat, menu fields and names (the check is
   `>= 0xA0`). Those bytes are only mapped when they are drawn.
4. Bot names: `aiSettings.addBotName` takes exactly 2 arguments. Quote words that contain
   spaces: `aiSettings.addBotName [B] "Jorgen Brink"`.
5. Save the `.ai` / `.con` file as ANSI (Windows-1252), not UTF-8, or the bytes will not
   match.

## Limits

- A font without a glyph shows blank. The language "Local" fonts lack 0x80-0x9F, including
  the euro sign. The main fonts have them under Unicode codes.
- Tested only with this build on both client and server. Not compiled or run by the person
  who wrote this page; see the branch report for what was checked.
- Behaviour towards retail clients with names longer than 23 characters is UNTESTED.
- The ASP/stats server needs separate changes. They live in another repository
  (bf2statsCE) and are not in this branch.

## Combining with other branches

Files touched:

- `Code/BF2/Menu/BF2HudManagerChatInput.cpp`
- `Code/BF2/Menu/MainMenuLogic.cpp`
- `Code/BF2/Menu/SwiffHost.cpp`
- `Code/BF2/Menu/Font.cpp`
- `Code/BF2/External/base/utf8.cpp`
- `Code/BF2/External/base/utf8.h`
- `Code/BF2/External/base/cp1252.h` (new)
- `Code/BF2/Game/GameServer/GameServer.cpp`

`Font.cpp` is the likeliest merge conflict, mainly with font or SDF work. Keep both sides:
the `static_cast<unsigned char>` conversion in `getKerning` and `getGlyphMetrics`, and
`findGlyphCp1252` (raw code first, then Unicode via `cp1252ByteToUnicode`) in
`getGlyphMetrics` and `drawCharacter`. In `GameServer.cpp` the name limit constant is the
other likely conflict (27 in the base, 31 here).
