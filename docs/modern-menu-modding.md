# Modding the modern menu

## Key facts / Quick start

### HOT RELOAD: save the file, see the change

- **Loose page files reload live.** Save a `.rml` or `.rcss` file and the menu shows it in about 1 second.
- No restart. No build. Only for loose files (not for a zip).
- Zip files need a game restart. `openbf2.menu.zipOnly 1` turns hot reload off.

Try it in 3 steps:
1. Start the game with `openbf2.menu.modern 1` and open `<game folder>/mods/<mod>/ModernMenu/menu.rcss`
   (copy it from `ModernMenu/` beside `BF2.exe` first) in a text editor.
2. Change a colour, for example `#fcc425` to `#ff0000`, and save.
3. Look at the game: the colour has changed. Nothing else to do.

### Where the files are

| What | Where |
|---|---|
| Source in the repo (edit and commit these) | `Code/BF2/Menu/Modern/pages/` |
| Made by the build, loose | `bin_client/ModernMenu/` beside `BF2.exe` |
| Made by the build, zip | `bin_client/modern_menu_client.zip` (files at the zip root) |
| Your own loose files (per mod) | `mods/<mod>/ModernMenu/` |
| Your own zip (per mod) | `mods/<mod>/modern_menu_client.zip` and this line in the mod's `ClientArchives.con`: `fileManager.mountArchive modern_menu_client.zip ModernMenu` |

```
<game folder>/
  BF2.exe                       (bin_client/)
  ModernMenu/                   default pages, loose, hot reload
  modern_menu_client.zip        the same pages, zipped
  mods/<mod>/
    ModernMenu/                 your loose pages, hot reload (wins over everything)
      mainmenu.rml  loading.rml  endofround.rml  menu.rcss
    modern_menu_client.zip      or your zipped pages (mounted in ClientArchives.con)
    ClientArchives.con
    settings/openbf2-clientsettings.con
```

### Zip or loose folder: your choice

- Both work. Use one or both.
- A loose file wins over the same file in the zip, file by file.
- A mod owner who wants zip only sets `openbf2.menu.zipOnly 1`.


This guide is for mod makers. You need a text editor. You do not need a compiler.

Status: the modern menu is new. It was tested outside the game, with an offscreen test program. It was
not yet verified in a running game.

## 1. What it is, and how to switch it on

The modern menu replaces the Flash menu. Its pages are text files: RML (like HTML) and RCSS (like CSS).
The library that draws them is [RmlUi](https://mikke89.github.io/RmlUiDoc/). It works only in the
Windows client of this fork. It is off by default.

Switch it on in the console, or with a line in `mods/<mod>/settings/openbf2-clientsettings.con`:

    openbf2.menu.modern 1

| Switch | Default | Effect |
|---|---|---|
| `openbf2.menu.modern` | 0 | 1 = modern menu, 0 = Flash menu |
| `openbf2.menu.zipOnly` | 0 | 1 = read the pages only from a mounted zip, never from a loose folder |
| `openbf2.menu.creditsPhotoSeconds` | 0.8 | seconds between two new photos in the credits |
| `openbf2.menu.leaderboardScroll` | 1 | leaderboard as one list that loads more while scrolled; 0 = FIRST/PREVIOUS/NEXT pages |
| `openbf2.menu.openDelay` | 0 | seconds from the menu key to the menu (retail: 2) |
| `openbf2.menu.closeDelay` | 0.5 | seconds before Escape can close the menu again (retail: 3) |

The two delays also apply to the Flash menu. The environment variable `OPENBF2_MODERN_MENU` (1 or 0)
sets the value of `openbf2.menu.modern` at start. The console command `openbf2.menu.modern 0` sets it to 0.

## 2. Files and folders

The game looks for the pages in this order:

1. `mods/<mod>/ModernMenu/`, only when that folder has a `mainmenu.rml`.
2. `ModernMenu/` beside `BF2.exe` (the standard pages).

**Copy the whole standard folder into your mod, then edit the copy.** The game takes all pages from one
folder. It does not mix the two folders.

    mods/<mod>/ModernMenu/
        mainmenu.rml       the main menu: all its pages are in this one file
        loading.rml        the loading screen
        endofround.rml     the score screen
        menu.rcss          the style of all three
        fonts/*.ttf        optional, your own fonts
        background.mp4     optional, your own background movie (or background.wmv)
        *.png *.jpg ...    your pictures

These are **client files**. A server does not need them. Keep them as loose files in the mod folder. Do
not put menu files or `.con` files for the menu into a server zip.

Pictures can be `png`, `jpg`, `tga` or `dds`:

- A file in the page folder: `<img src="logo.png"/>`.
- A file of the game or its archives: `<img src="game:Menu/External/FlashMenu/images/ranks/front/rank_3.png"/>`.

Sounds are not files of the menu. The buttons use sound names of the game (`Menu/MenuSounds.con`).

## 3. RML and RCSS in short

A page is a tree of elements. `id` names one element. `class` puts elements in a group.
This is a tab button from `mainmenu.rml`:

```html
<button class="tab top" style="left: 857dp;" onclick="quit">QUIT</button>
```

- `class="tab top"` gives it the look of a top tab.
- `style="left: 857dp;"` places it.
- `onclick="quit"` runs the command `quit`.

This is the rule for that place on the screen, from `menu.rcss`:

```css
button.tab { position: absolute; width: 160dp; height: 32dp; padding: 7dp 0dp; font-size: 17dp; font-family: "bf2-bold"; }
button.top { top: 3dp; }
```

RCSS differs from web CSS in some ways:

- There are no default styles. A `div` is inline until a rule says `display: block`. `menu.rcss` sets this
  for the common elements.
- A border is `border: 1dp #775d00;` (width and colour, no `solid`).
- Colours can have alpha: `#00000099` is black, 60 % opaque.

## 4. Change the look, step by step

Do these once first:

1. Find `ModernMenu/` beside `BF2.exe`.
2. Copy it to `mods/<mod>/ModernMenu/`.
3. Start the game with `openbf2.menu.modern 1`.

Then edit the copy and save. The game loads `.rml` and `.rcss` changes again within one second.

### Colour of the buttons

Find the two rules at the top of `menu.rcss`:

```css
button { ... background-color: #3d3d3dba; border: 1dp #d8a90059; color: #fcc425; ... }
button:hover { background-color: #4a4a4ad0; color: #ffe391; }
```

Change `color` for the text, `background-color` for the face, `border` for the frame.

### Size and place of a button

Change `width` and `height` in `button.tab`, or `left` in the `style` of one button in `mainmenu.rml`.

### Window colour and frame

Change `background-color` and `border` in the `.panel` rule.

### Fonts

The pages use three families. The game builds them from the outlines in the retail `mainMenu.swf`:

| Family | Typeface | Used for |
|---|---|---|
| `bf2-text` | Helvetica Condensed | normal text |
| `bf2-bold` | TradeGothic LT BdCondTwenty | tabs, buttons, headers |
| `bf2-dynamic` | Helvetica | small text |

When the movie cannot be read, Arial is used under the same names.

For your own font:

1. Put the `.ttf` file in `ModernMenu/fonts/`.
2. Write its family name (the name inside the font) in the rule: `font-family: "My Font";`
3. Start the game again. Fonts are read only at start.

### Background

A plain colour or picture:

```css
body.main { background-color: #666666; }
```

A movie covers this colour. See section 6.

## 5. Add a page, and connect buttons

### A page

The pages of the main menu are `div` elements with the class `panel` in `mainmenu.rml`. Only one is open.

```html
<div class="panel" id="rules">
    <h2>SERVER RULES</h2>
    <p>Play as a team.</p>
</div>
```

Open it with `onclick="show rules"`. The `body` then has the class `p-rules`. Use it to mark the tab:

```css
body.p-rules .t-rules { border-color: #d8a900; background-color: #504530d0; }
```

`show <id>` opens one `panel`. You cannot add a fourth page file: the game loads only the three `.rml`
files of section 2.

### Commands

Write a command in `onclick`. Several commands are separated by `;`, for example
`onclick="show multiplayer;browse lan"`. You cannot add new commands without changing the program.

**General**

| Command | Effect |
|---|---|
| `show <id>` | open the panel with this id |
| `confirm <command>` | the first click shows "Sure?", the second runs the command |
| `reload` | load the pages again |
| `classic` | back to the Flash menu |
| `quit` | leave the game program |
| `resume` | close the menu (in a game) |
| `disconnect` | leave the running game |

**Start and join a game**

| Command | Effect | Reads |
|---|---|---|
| `instant` | instant battle against bots | |
| `pickmap <n>` | choose map `n` on the singleplayer page (the rows are made by the game) | |
| `startbattle` | start the chosen map against bots | `skill-easy`, `skill-veteran`, `skill-expert` |
| `hostgame` | start your own game with the chosen maps | the `setup-*` fields |
| `availmap <n>`, `chosenmap <n>` | select a map on the Create local page (the game makes the rows) |
| `addmap`, `removemap`, `mapup`, `mapdown` | change the map rotation |
| `connectbox show` / `hide` | open or close the Connect to IP dialog | |
| `join` | join the address of that dialog | `address`, `port`, `joinpassword` |
| `joinselected` | join the selected server; a locked server opens the password dialog | |
| `passwordbox show` / `hide`, `joinpassword` | the password dialog | `password` |
| `joingame` | "Join game" on the loading screen | |

**Server list**

| Command | Effect |
|---|---|
| `browse internet` / `lan` / `favourites` / `history` | show that list |
| `refresh` | ask for the current list again |
| `select <n>` | select row `n` (the rows are made by the game) |
| `sort name` / `map` / `players` / `ping` | sort; a second time turns the order around |
| `applyfilters` | use the check boxes of the filter tab | `f-ranked`, `f-autorecord`, `f-voip`, `f-nopassword`, `f-sameversion`, `f-populated`, `f-notfull`, `f-samemod`, `f-punkbuster`, `f-novehicles`, `f-size16`, `f-size32`, `f-size64` |
| `lowertab filters` / `players` | tab under the server list |
| `rent`, `rentyes`, `popupclose` | the Rent server question and closing a message dialog |
| `punkbuster` | say that PunkBuster is not there |
| `favourite` | add or remove the selected server |
| `favouriteaddress` | save the typed address as a favourite |
| `clearhistory` | empty the history list |

The column filters are the fields `search`, `maxping`, `minplayers`, `mapfilter` and the select `modefilter`. They work at once.

**Profile and account**

| Command | Effect | Reads |
|---|---|---|
| `pick <n>` | choose profile `n` (a second click logs in) | fills `loginpassword`, `loginremember` |
| `login` | log in with the chosen profile | `loginpassword`, `loginremember` |
| `create` | make an offline profile | `profilename` |
| `newbie` | first profile and instant battle | |
| `deleteprofile <n>` | delete profile `n` | |
| `accounttab manage` / `retrieve` / `create` / `createsp` | tab of the account page | |
| `pickaccount <n>`, `deletepicked` | choose an account, delete it | |
| `createoffline` | make an offline profile | `spnick` |
| `forgot` | show that password recovery is not there | |
| `logout` | log out | |
| `loginonline` | log in to an online account | `onlineid`, `onlinepassword`, `onlineremember` |
| `createonline` | make an online account | `newnick`, `newemail`, `newpassword`, `newpassword2`, `newcountry`, `newremember` |

**Settings**

| Command | Effect |
|---|---|
| `apply <panel id>` | write the changed values of that panel |
| `revert <panel id>` | read the values again |
| `preset 0` / `1` / `2` | video quality Low, Medium, High (not written before `apply video`) |
| `overall` | the same, from the `select` with id `overall`; use it in `onchange` |
| `controlmap <name>` | choose the control map of the controls page |
| `bind <n> <0 or 1>` | wait for a key for action `n`, first or second key |
| `reset <panel id>` | the game defaults for that panel |
| `army 1` / `-1`, `kit`, `weapon`, `unlockweapon` | move a selector on the kit page |

**Statistics, demos, mods**

| Command | Effect |
|---|---|
| `lbboard <n>`, `lbfirst`, `lbprev`, `lbnext`, `lbjump`, `lbrow <id>` | leaderboard: board, pages, your place, pick a player |
| `compare`, `comparesearch`, `comparepick <id>`, `compareadd`, `compareclose` | the compare dialog (`cmpname`, `cmplabel`, `cmpresults`) |
| `compared -1` / `1` | go between your own account and the compared ones |
| `statlines teamwork` / `combat`, `statupper played` / `army` / `maps`, `statlower weapons` / `vehicles` / `kits` | tabs of the statistics page |
| `award <medal, badge, ribbon or latest> <n>`, `latest -1` / `1` | show an award; page the latest awards |
| `pickmod <n>` | show a custom game |
| `mictest` | start or stop the microphone test |
| `unlock <n>` | unlock a weapon |
| `playdemo <n>`, `deletedemo <n>` | demo row |
| `download <n>`, `removebookmark <n>`, `canceldownload` | server bookmarks |
| `activatemod <n>`, `modhome <n>` | mod row |
| `resulttab list` / `players` / `scores` | tab of the score screen |

### A setting on a page

A control with `setting="group.name"` inside a panel with `settings="group"` shows that setting:

```html
<div class="panel column" id="audio" settings="audio">
    <div class="option"><label>Music volume</label><input type="range" min="0" max="1" step="0.05" setting="audio.musicVolume"/></div>
    <button onclick="apply audio">APPLY</button>
</div>
```

| Group | Names |
|---|---|
| `video` | `resolution`, `antialiasing`, `viewDistance`, `terrain`, `effects`, `geometry`, `texture`, `lighting`, `dynamicShadows`, `dynamicLighting`, `textureFiltering` |
| `audio` | `effectsVolume`, `musicVolume`, `helpVoiceVolume`, `provider`, `soundQuality`, `eax`, `englishOnlyVoices`, `voip`, `voipPushToTalk`, `voipBoost`, `voipPlayback`, `voipCapture`, `voipThreshold` |
| `game` | `crosshairRed`, `crosshairGreen`, `crosshairBlue`, `crosshairAlpha`, `connectionType`, `hudTransparency`, `minimapTransparency`, `mapIconTransparency`, `minimapRotate`, `introMovie`, `confirmQuit`, `outOfVoting`, `autoReady`, `autoReload`, `reverseItems` |
| `controls` | `mouseSensitivity`, `invertMouse`, `yawFactor`, `pitchFactor`, `keyboardSensitivity` |

A slider or check box can have `invert="N"` (the slider shows `N - value`) or `invert="1"` (check box).
Radio buttons with the same `setting` and `name` pick one `value`. A `<span class="readout" of="id"
scale="1" unit="%" digits="0">` shows the number of the slider with that id.

### Ids that the game fills

Keep these ids. You can move and style the elements freely.

| Where | Ids |
|---|---|
| All main menu | `player`, `version` |
| Dialogs | `popup`, `popuptitle`, `message`, `connectbox`, `passwordbox` |
| Login | `prefix`, `profiles`, `loginpassword`, `loginremember`, `firstprofile` (shown while there is no profile) |
| Account | `accounts`, `deletebutton`, `acchead`, `newcountry` |
| Singleplayer | `levels`, `spmap`, `spname`, `spsize`, `spinfo` |
| Kit page (panel `unlocks`) | `kitplayer`, `rankbox`, `personal`, `latest`, `armyname`, `soldier`, `kitname`, `kitdesc`, `weaponname`, `weaponimage`, `weapondesc`, `unlockname`, `unlockimage`, `unlockdesc`, `unlockaction` |
| Create local | `setup-mode`, `setup-available`, `setup-chosen`, `selmapimage`, `selmap`, `selmapinfo`, `setup-name`, `setup-password`, `setup-players`, `setup-rounds`, `setup-time`, `setup-tickets`, `setup-spawn`, `setup-revive`, `setup-ff`, `setup-balance`, `setup-infantry` |
| Server list | `listtitle`, `servers`, `browsing`, `details`, `servermap`, `players1`, `players2`, `detailteam1`, `detailteam2` (and the column filter fields) |
| Panels filled when opened | `controls` (`bindcol0`, `bindcol1`, `bindcol2`), `demos` (`demolist`, `bookmarklist`, `download`), `mods` (`modlist`, `modinfo`), `credits` (`creditlist`) |
| Statistics (panel `statistics`) | `statplayer`, `statglobals`, `statrank`, `statfoes`, `statlines`, `statupper`, `statlower` |
| Leaderboards (panel `leaderboard`) | `lbplayer`, `lbcategory`, `lbboards`, `lbdesc`, `lbtitle`, `lbtotal`, `leaders`, `lbupdated`, `lbown` |
| Awards (panel `awards`) | `awplayer`, `awselected`, `awdesc`, `awlatest`, `awmedals`, `awbadges`, `awribbons` |
| Game options preview | `rotate-on`, `ch0`..`ch3`, `barl`, `barltop`, `barr`, `barrtop`, `mmworld`, `mmmap`, `mmicons`, `mmframe`, `mmtickets` |
| Microphone test | `mictest`, `miclevel` |
| Loading screen | `mapname`, `mapimage`, `mapdesc`, `mapmode`, `server`, `welcome`, `bar_fill`, `percent`, `file` |
| Score screen | `winner`, `map`, `resultmode`, `team1name`, `team2name`, `team1`, `team2`, `commander1`, `commander2`, `topplayers`, `kitleaders`, `vehicleleaders` |

### Classes that the game sets

| Class | Meaning |
|---|---|
| `body.ingame` | a game is running |
| `body.loggedout` | no profile is chosen |
| `body.video` | a background movie is drawn |
| `body.ready` | loading screen: the game can be joined |
| `body.p-<id>` | this panel is open |
| `body.b-inet`, `b-lan`, `b-favourites`, `b-history` | the server list that is shown |
| `.row.selected`, `.row.local` | selected row; your own row |

`menu.rcss` uses `ingame-only`, `account-only` and `loggedout-only` to hide elements. Put one of these
classes on your own buttons to get the same behaviour.

## 6. Movie, sounds, music, fonts

### Background movie

The movie is drawn behind the main menu, not over a running game.

1. Name the file `background.mp4` or `background.wmv`.
2. Put it in your page folder.
3. Save a `.rml` or `.rcss` file, or start the game again.

Without your file, the game plays `Movies/menu_loggedin.bik` of your mod, else of `mods/bf2`.

- Windows decodes the file (Media Foundation). H.264 in `mp4` is a safe choice.
- **Your movie has no sound.** Only the picture is used.
- The movie repeats.
- The menu area is 4:3. Make the movie 4:3 (for example 1440x1080).
- The `body` then has the class `video`. Keep this rule, or the colour hides the movie:

```css
body.main.video { background-color: #00000000; }
```

### Button sounds

A button plays `toggleFieldPress` under the mouse and `buttonPress` on a click. Change the click sound:

```html
<button onclick="startbattle" sound="playNow">START SINGLEPLAYER</button>
```

`sound=""` makes the click silent. The name must exist in `Menu/MenuSounds.con`.

### Music

The menu music is the music of the game. The pages cannot change it.

### Your own fonts

See section 4, "Fonts".

## 7. Test and find errors

**Live reload.** The game checks the `.rml` and `.rcss` files each second. It does not check pictures,
fonts or movies: start the game again after you change those. `reload` in `onclick` loads the pages at once.

**Logs**, beside `BF2.exe`:

| File | Contents |
|---|---|
| `modernmenu.log` | errors in your pages, pictures that cannot be read, unknown commands |
| `menutiming.log` | one line per opened menu, with the time it took |

The environment variable `OPENBF2_MODERN_MENU_LOG` gives `modernmenu.log` another path.

| Problem | Cause and action |
|---|---|
| The Flash menu shows | The switch is 0, or a page or the fonts did not load. Read `modernmenu.log`. |
| Your changes do not show | Your folder has no `mainmenu.rml`, or you edit the folder beside `BF2.exe`. |
| A button does nothing | A wrong command: `unknown page command` in the log. |
| A picture is missing | Wrong path. `cannot read image` in the log. |
| Text is in one long line | A new element needs `display: block`. |
| A button is not visible | It has `account-only` and no profile is chosen. |

## 8. Size and resolution

The page is a 1024x768 screen, like the Flash menu. `1dp` is one pixel of that screen. The game draws it
in a centred 4:3 area and scales it: at 1920x1080, `1dp` is 1.4 pixels. The sides are black.

Use `dp` for all sizes. Text and lines stay sharp. Pictures are scaled, so make them large enough
(1.9 times the `dp` size is sharp at 1440 lines).

## 9. Hello world

This adds one tab with one page.

1. Copy `ModernMenu/` beside `BF2.exe` to `mods/<mod>/ModernMenu/`.
2. Open `mods/<mod>/ModernMenu/mainmenu.rml`.
3. Find the line `<div class="footer"></div>`. Add this line **above** it:

```html
<button class="tab account-only t-hello" style="left: 857dp; top: 45dp;" onclick="show hello">HELLO</button>
```

4. Find the line `<div class="overlay" id="connectbox">`. Add this block **above** it:

```html
<div class="panel" id="hello">
    <h2>HELLO WORLD</h2>
    <p>This page is from my mod.</p>
    <button onclick="show statistics">BACK TO STATS</button>
</div>
```

5. Open `menu.rcss`. Add this at the end:

```css
body.p-hello .t-hello { border-color: #d8a900; background-color: #504530d0; }
```

6. Start the game with `openbf2.menu.modern 1` and your mod.
7. Choose a profile. Click HELLO.

## 10. Limits

- Windows client only. The dedicated server and the Linux client have no modern menu.
- Three page files. No new page files and no new commands without changing the program.
- No scripts in the pages.
- The renderer has no clip masks (rounded clipping), layers, filters or shaders. `box-shadow`,
  `filter` and gradient shaders do not work.
- Movies are silent.
- The server list shows at most 200 rows.
- A server that does not answer can make the menu stand still for a few seconds after a click on it.
- There is no friends list.

## Zip or loose folder

The menu reads each page file in this order. The first source that has the file wins, for every file on its own:

1. `mods\<active mod>\ModernMenu\` (loose folder).
2. `ModernMenu\` beside `BF2.exe` (the default pages, copied by the build).
3. `ModernMenu/` in the game's file system: a zip that is mounted at the name `ModernMenu`.

So you can override one file and keep the rest. Loose files reload live: save the file and the menu rebuilds itself in about one second.
Zip files do not reload. Restart the game.

The build makes `modern_menu_client.zip` beside `BF2.exe` (`out\menu\<arch>\client\bin_client\`).
It holds `mainmenu.rml`, `menu.rcss` and the other page files at its root. It is a client zip. Never put it in a server zip.
To use it, copy it into the mod folder (`mods\<mod>\`) and add this line to the mod's `ClientArchives.con`:

```
fileManager.mountArchive modern_menu_client.zip ModernMenu
```

The second word is the mount point. The files of the zip then appear as `ModernMenu/mainmenu.rml` and so on.
The line has the same form as `fileManager.mountArchive Menu_client.zip Menu`. Put it after the last `Menu` line.

Mod owners can lock the menu to the zip. Put this in `mods\<mod>\settings\openbf2-clientsettings.con`:

```
openbf2.menu.zipOnly 1
```

With `zipOnly 1` no loose folder counts and live reload is off. The client log (`...-modernmenu.log`) says at start where every page came from.
Not zipped: `fonts/*.ttf` and `background.mp4/.wmv` are read from loose folders only.
