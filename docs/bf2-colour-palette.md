# Battlefield 2 colour palette for section-sign colour codes

This list shows the colours the vanilla game uses, so chat and HUD text can match them. The values
come from `Code/BF2/Menu/HudColors.cpp` (read from BF2.exe) and the shipped HUD scripts.

- **RGBA (.con)** is the colour as the HUD `.con` files write it, 0 to 1 per channel.
- **Exact** is the game colour.
- **§C code** is the nearest four-digit colour code, and **§C gives** is the colour that code
  produces. Each digit is one channel (R, G, B, A) from `0` to `F`, so a code can only come close to
  most game colours.

GitHub Markdown cannot colour text, so each colour is shown as a small swatch image.

| Colour | RGBA (.con) | Exact | §C code | §C gives | Used for |
| --- | --- | --- | --- | --- | --- |
| Squad green | `0.447 0.89 0.345 1` | ![#72E358](images/colour-swatches/72E358.svg) `#72E358` | `§C7D5F` | ![#77DD55](images/colour-swatches/77DD55.svg) `#77DD55` | chat lines from your squad; `#PLAYERCOLOR#` for squad mates |
| Commander gold | `0.969 0.827 0.255 1` | ![#F7D341](images/colour-swatches/F7D341.svg) `#F7D341` | `§CFC4F` | ![#FFCC44](images/colour-swatches/FFCC44.svg) `#FFCC44` | commander chat; `#PLAYERCOLOR#` for commanders |
| Chat grey | `0.765 0.729 0.663 1` | ![#C3BAA9](images/colour-swatches/C3BAA9.svg) `#C3BAA9` | `§CBBAF` | ![#BBBBAA](images/colour-swatches/BBBBAA.svg) `#BBBBAA` | ordinary chat text (defaultChatColors) |
| Chat blue | `0.012 0.722 0.949 1` | ![#03B8F2](images/colour-swatches/03B8F2.svg) `#03B8F2` | `§C0BEF` | ![#00BBEE](images/colour-swatches/00BBEE.svg) `#00BBEE` | own team chat (defaultChatColors) |
| Chat red | `1 0.392 0.392 1` | ![#FF6464](images/colour-swatches/FF6464.svg) `#FF6464` | `§CF66F` | ![#FF6666](images/colour-swatches/FF6666.svg) `#FF6666` | enemy chat (defaultChatColors) |
| Vehicle occupant red | `1 0.4 0.4 1` | ![#FF6666](images/colour-swatches/FF6666.svg) `#FF6666` | `§CF66F` | ![#FF6666](images/colour-swatches/FF6666.svg) `#FF6666` | enemy vehicle occupant names (textColors) |
| Vehicle occupant blue | `0.4 0.6 1 1` | ![#6699FF](images/colour-swatches/6699FF.svg) `#6699FF` | `§C69FF` | ![#6699FF](images/colour-swatches/6699FF.svg) `#6699FF` | names of team mates in a vehicle (textColors) |
| Ticket number blue | `0.624 0.843 1 1` | ![#9FD7FF](images/colour-swatches/9FD7FF.svg) `#9FD7FF` | `§C9DFF` | ![#99DDFF](images/colour-swatches/99DDFF.svg) `#99DDFF` | own ticket count at the top of the spawn map (teamTopColors) |
| Ticket number red | `1 0.71 0.71 1` | ![#FFB5B5](images/colour-swatches/FFB5B5.svg) `#FFB5B5` | `§CFBBF` | ![#FFBBBB](images/colour-swatches/FFBBBB.svg) `#FFBBBB` | enemy ticket count at the top of the spawn map (teamTopColors) |
| Control point bar blue | `0.254 0.552 0.89 1` | ![#418DE3](images/colour-swatches/418DE3.svg) `#418DE3` | `§C48DF` | ![#4488DD](images/colour-swatches/4488DD.svg) `#4488DD` | own share of the control point bar on the spawn map (ticketColors) |
| Control point bar red | `0.87 0.094 0.094 1` | ![#DE1818](images/colour-swatches/DE1818.svg) `#DE1818` | `§CD11F` | ![#DD1111](images/colour-swatches/DD1111.svg) `#DD1111` | enemy share of the control point bar on the spawn map (ticketColors) |
| Scoreboard blue | `0 0.38 1 1` | ![#0061FF](images/colour-swatches/0061FF.svg) `#0061FF` | `§C06FF` | ![#0066FF](images/colour-swatches/0066FF.svg) `#0066FF` | own team names on the scoreboard |
| Scoreboard red | `0.992 0 0.004 1` | ![#FD0001](images/colour-swatches/FD0001.svg) `#FD0001` | `§CF00F` | ![#FF0000](images/colour-swatches/FF0000.svg) `#FF0000` | enemy names on the scoreboard |
| Flag names | `1 0.792 0.043 1` | ![#FFCA0B](images/colour-swatches/FFCA0B.svg) `#FFCA0B` | `§CFC1F` | ![#FFCC11](images/colour-swatches/FFCC11.svg) `#FFCC11` | control point names on the spawn and big map (HudElementsMap.con) |
| Minimap grey | `0.54 0.54 0.54 1` | ![#8A8A8A](images/colour-swatches/8A8A8A.svg) `#8A8A8A` | `§C888F` | ![#888888](images/colour-swatches/888888.svg) `#888888` | minimap control points (miniControlPointColors) |
| List box orange | `0.996 0.639 0.169 1` | ![#FEA32B](images/colour-swatches/FEA32B.svg) `#FEA32B` | `§CFA3F` | ![#FFAA33](images/colour-swatches/FFAA33.svg) `#FFAA33` | hardcoded retail `§C` colour in list boxes (chat, kill and server messages) |
| Parchment | `0.827 0.82 0.702 1` | ![#D3D1B3](images/colour-swatches/D3D1B3.svg) `#D3D1B3` | `§CCCBF` | ![#CCCCBB](images/colour-swatches/CCCCBB.svg) `#CCCCBB` | hardcoded retail `§C` colour in menu text |
