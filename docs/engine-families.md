# Engines and the forms of the games' data

Which engine runs each game, and the forms of the games' data that the packager tells apart, for contributors.
Krolmeister runs every game it supports on one of two engines:

- **Sikes** (`sikes`), the chunk engine: the games whose logic is in chunk scripts, games 1 to 18 and the earliest form
  of the engine. Named for Wayne Sikes, whose name signs the originals' archive, file and video formats (`CIF TREE
  WayneSikes`, `CIF FILE WayneSikes`, `AVF WayneSikes`).
- **Christensen** (`christensen`), the scripted engine: the games whose logic is in Lua scripts, the two Dossier games,
  Secrets Can Kill Remastered and games 19 to 32. Named for Peter Christensen, Lead Programmer in game 32's own credits,
  who brought Lua to the series in 2008.

A package names its engine (the manifest's `engine`); the behaviors its game has and the forms of what it reads (its
features and layouts) are in the engine's game feature table, `krolmeister-engine/core/data/game-features.json`, found
by the game's canonical number (see [spec/package-format.md](spec/package-format.md), "Behavior switches"). Every difference between
the games of one engine is such a named feature or layout, never a test of the game's title or of an engine version.
Engines have no versions and no ranges of games.

The packager tells the games apart by the form of their data, decided from the data alone, never from the title.
A form is named for what sets its data apart. Each game's row below gives its form and its engine; the Evidence
column names each form's engine by a number of its own, which the table "The forms in short" maps to games. Whether
each game is nominally supported is in the Games table of
[krolmeister-engine/README.md](../krolmeister-engine/README.md#games).

## The games

| # | Game | Year | Form | Engine | Confidence | Evidence |
|---|---|---|---|---|---|---|
| 1 | Secrets Can Kill | 1998 | `map_screen` | Sikes | Moderate | The oldest archive form (2.0), minor=0, unique among WayneSikes games; boot summary 520 bytes; 31 boot chunks including FONT, MAP, HINT, SPUZ; conditions are 12-byte blocks (engine 01's own form, not the 16-byte blocks of engines 6 and 11) |
| 2 | Stay Tuned for Danger | 1999 | `clicking_clock` | Sikes | Low | Archive minor=1 like engine 3, but 70-byte entries; 25 ciftree files (CIFTREE.DAT + loose .CIF files + .CAL character archives); character .CAL files named by NPC (Dw, LI, MJ, PMPR, RADR, RHB/RHH, RIB/RIH, RLST); scene numbers start at S1xxx, not S0 |
| 3 | Message in a Haunted Mansion | 2000 | `title_strings` | Sikes | Low | Archive 2.1 (CIF TREE WayneSikes minor=1); BSUM=404 bytes; has FONT, lacks TASK/EVNT/UIIV; scene entries named S0/S1000+; ACT chunk: name zero-padded to 48 bytes, type u8 at offset 48 |
| 4 | Treasure in the Royal Tower | 2001 | `title_strings` | Sikes | Low | As 3; BSUM=404 confirmed |
| 5 | The Final Scene | 2001 | `title_strings` | Sikes | Low | As 3; BSUM=404 confirmed |
| 6 | Secret of the Scarlet Hand | 2002 | `index_table` | Sikes | Moderate | Archive 2.1, FONT in boot, no TASK; boot summary 474 bytes; type 12 is a plain SceneChangeRecord (20 bytes), not the terse MultiframeSceneChange of engine 11 |
| 7 | Ghost Dogs of Moon Lake | 2002 | `index_table` | Sikes | Moderate | As 6; boot summary 480 bytes |
| 8 | The Haunted Carousel | 2003 | `index_table` | Sikes | Moderate | As 6; boot summary 476 bytes; records nearer engine 11's |
| 9 | Danger on Deception Island | 2003 | `index_table` | Sikes | Moderate | As 6; boot summary 496 bytes; records nearest engine 11's of the group |
| 10 | The Secret of Shadow Ranch | 2004 | `inventory_controls` | Sikes | — | Same archive as 11; its boot summary is 11's without the late-night hour and flag (398 bytes against 402); the records both games use have the same sizes, and it has about fifteen of its own (its puzzles, a framed text box); its phone is game 11's form less two words |
| 11 | Curse of Blackmoor Manor | 2004 | `inventory_controls` | Sikes | — | Engine 11 was built from it |
| 12 | Secret of the Old Clock | 2005 | `raycast_maze` | Sikes | — | Engine 12 was built from it |
| 13 | Last Train to Blue Moon Canyon | 2005 | `phone_camera` | Sikes | — | Engine 13 was built from it |
| 14 | Danger by Design | 2006 | `standalone_camera` | Sikes | High | Archive 2.2 and the music table of engine 13's boot data; records the closest to 13's |
| 15 | The Creature of Kapu Cave | 2006 | `two_characters` | Sikes | High | Archive 2.2 as 14's; a 701-byte boot summary (the studio's web address, and three places fewer); three characters to play (Nancy, Frank, Joe), each with a bar of their own, items and money; fonts with two letters more |
| 16 | The White Wolf of Icicle Creek | 2007 | `interface_panels` | Sikes | Moderate | Archive 2.3; a sparse boot file; records with their conditions first; an interface of panels drawn by an emulated interface library at 800 by 600 over a 640 by 480 game |
| 17 | Legend of the Crystal Skull | 2007 | `character_boot_files` | Sikes | Moderate | Engine 16's family, but its data differs, as 14's and 15's did from 13's: a boot summary of 686 bytes (665 in 16; the title and debug fields longer, the inventory's file named), character entries (PCUI) laid out anew, an EVNT chunk where 16 has LVLN, panels of another format, an add-item record 32 bytes longer and 22 record types 16 does not have. It goes further: it runs several scenes at once on named streams (records to begin and end one, to change the scene on one, and to set a flag when one changes), keeps named collections of numbers, names and true/false values (records to make, edit and test them), and makes and reads its records in another way; types 25, 27, 120, 121 and 171 are laid out anew or mean other things, and twelve puzzles are new. Most other records are 16's classes. So it is 16's chunk engine with a model of its own beside it (streams, collections) |
| 18 | The Phantom of Venice | 2008 | `flat_archive` | Sikes | Moderate | Engine 17's records in the later archive format (a flat CIF FILE archive, version 3, with no compiled scripts; the boot file one of its entries). Of 14416 records, 14183 read as game 17's; the boot summary is 17's without the titles and the player's name (575 bytes), and there are no start-up logo films (the splash is a scene). Changed: random films (a third number per clip) and the build puzzle; new: an overlay tinted by chance, a counted text scroll, typewriter text, saves under names of the game's own (its second chances), a U-turn place, and eleven puzzles (telephone, paint, chat, override lock, sentry, Scopa, stake-out, graph, dance, timer meter, sentry pieces). So it is 17's engine in the new archive |
| — | Dossier: Lights, Camera, Curses! | 2008 | `arx_scripts` | Christensen | — | Engine D01 was built from it |
| 19 | The Haunting of Castle Malloy | 2008 | `sequencer_script` | Christensen | High | D01-style Boot script but not ARx, BadgeMatch or Parallax; holds SEQUENCER (absent from D01 and from all later engines); no BOOT_SC or PHASEENGINE_SC |
| — | Dossier: Resorting to Danger! | 2009 | `filter_ar_script` | Christensen | High | BOOT_SC + FILTERAR_SC; no CONVOSYSTEM_SC, AREAMANAGER_SC or PHASEENGINE_SC. Game 20 (Ransom of the Seven Ships, released 2009-07-14) also runs on D02 and was released before this game |
| 20 | Ransom of the Seven Ships | 2009 | `filter_ar_script` | Christensen | High | BOOT_SC + FILTERAR_SC; same engine as Dossier: Resorting to Danger!. Earlier release (2009-07-14) than that game |
| 21 | Warnings at Waverly Academy | 2009 | `phase_engine_script` | Christensen | High | BOOT_SC + PHASEENGINE_SC; no CONVOSYSTEM_SC. The only known game on engine 21 |
| 22 | Trail of the Twister | 2010 | `area_manager_script` | Christensen | — | 4 of engine 22's 5 first identifying scripts, including the enumerations script only 22, Secrets Can Kill Remastered and 23 have. On engine 22 it boots to Nancy's desk and every scene opens but twelve that need earlier play |
| — | Secrets Can Kill Remastered | 2010 | `area_manager_script` | Christensen | — | The same 4 of 5 as 22, and three data scripts (the query table, numbers, texts) that 23 has and 22 lacks. On engine 22 it boots to Nancy's desk and every scene opens but three whose pictures the game was shipped without |
| 23 | Shadow at the Water's Edge | 2010 | `area_manager_script` | Christensen | — | The engine was built from it |
| 24 | The Captive Curse | 2011 | `area_manager_script` | Christensen | — | 4 of 5, with the newer one that 23 to 27 have, but not the enumerations script. On engine 22 every scene opens but three that need earlier play |
| 25 | Alibi in Ashes | 2011 | `area_manager_script` | Christensen | — | As 24 (4 of 5). The stream calls of 24 are the scene's in 25, under other names (`Scene:GetStreamScene` and so on). On engine 22 every scene opens but two that need the player a new game chooses |
| 26 | Tomb of the Lost Queen | 2012 | `autotext_boot_script` | Christensen | High | AUTOTEXTBOOT_SC + BOOT_SC + CONVOSYSTEM_SC; no DICT_SC. 4 of 5 of engine 22's identifying scripts but a fully-scripted interface (no panel files); the earliest game on engine 26 |
| 27 | The Deadly Device | 2012 | `autotext_boot_script` | Christensen | High | AUTOTEXTBOOT_SC + CONVOSYSTEM_SC; no BOOT_SC, no DICT_SC. BRAIN_SC absent (28 and 29 have it). Interface built as 26's |
| 28 | Ghost of Thornton Hall | 2013 | `autotext_boot_script` | Christensen | High | AUTOTEXTBOOT_SC + CONVOSYSTEM_SC + BRAIN_SC; no BOOT_SC, no DICT_SC. Interface built as 26's |
| 29 | The Silent Spy | 2013 | `autotext_boot_script` | Christensen | High | AUTOTEXTBOOT_SC + CONVOSYSTEM_SC + BRAIN_SC; no BOOT_SC, no DICT_SC. Interface built as 26's |
| 30 | The Shattered Medallion | 2014 | `dict_script` | Christensen | High | All 4 of engine 31's identifying scripts: BRAIN_SC, CLASS_SC, DICT_SC, CONVOSYSTEM_SC |
| 31 | Labyrinth of Lies | 2014 | `dict_script` | Christensen | — | Engine 31 is described from it; holds all 4 identifying scripts |
| 32 | Sea of Darkness | 2015 | `loose_scripts` | Christensen | High | CamelCase script names (`AutotextBoot_SC`, `Manager_Main_SC`) instead of ALL_CAPS, loose file layout |

The games after 32 were made in Unity and are out of scope.

## The forms in short

The forms of the games' data, each named for what sets it apart (the packager's names for them), the number the
Evidence column above uses for each, and the engine that runs it.

| Form | Games | Number used above | Engine |
|---|---|---|---|
| `loose_files` | the earliest form of the engine | (its own) | Sikes |
| `map_screen` | 1 | 1 | Sikes |
| `clicking_clock` | 2 | 2 | Sikes |
| `title_strings` | 3 to 5 | 3 | Sikes |
| `index_table` | 6 to 9 | 6 | Sikes |
| `inventory_controls` | 10, 11 | 11 | Sikes |
| `raycast_maze` | 12 | 12 | Sikes |
| `phone_camera` | 13 | 13 | Sikes |
| `standalone_camera` | 14 | 14 | Sikes |
| `two_characters` | 15 | 15 | Sikes |
| `interface_panels` | 16 | 16 | Sikes |
| `character_boot_files` | 17 | 17 | Sikes |
| `flat_archive` | 18 | 18 | Sikes |
| `sequencer_script` | 19 (Castle Malloy) | 19 | Christensen |
| `arx_scripts` | Lights, Camera, Curses! | D01 | Christensen |
| `filter_ar_script` | 20 (Seven Ships), Resorting to Danger | D02 | Christensen |
| `phase_engine_script` | 21 (Waverly Academy) | 21 | Christensen |
| `area_manager_script` | 22, Secrets Can Kill Remastered, 23 to 25 | 22 | Christensen |
| `autotext_boot_script` | 26 to 29 | 26 | Christensen |
| `dict_script` | 30, 31 | 31 | Christensen |
| `loose_scripts` | 32 (Sea of Darkness) | 32 | Christensen |

## How these were measured

From each copy's own data, read only:

- **Games with chunk scripts** (1 to 18): the archive's format and version, the boot data's size and which parts it
  has (task list, inventory, notebook, music table and so on), and how far the game's record layouts match those
  of engines 11, 12 and 13. The record comparison matches records by exact size, which varies with each record's
  conditions, so it is meaningful only from one game to another.
- **Games with Lua scripts** (Dossiers, 19 to 32): which of each built engine's identifying scripts a game holds
  (engine 22's five, D01's four, 31's four), and what share of its script names also appear in Lights, Camera,
  Curses!, Shadow at the Water's Edge and Labyrinth of Lies. Shared names include scene scripts that games reuse
  by number, so the shares overstate kinship somewhat.

The identifying scripts come and go over the years rather than one per game. Of engine 22's five, the
conversation system and the area manager are in every game from 22 to 31; the boot script runs from 22 to 26; the
enumerations script appears only in 22, Secrets Can Kill Remastered and 23; and the group utility runs from 23 to
27. Shadow at the Water's Edge has all five because it sits where the last two overlap.

## How a new game joins an engine

1. Package the game (the packager only reads the installation).
2. Run it on its engine as a probe, outside the repository: its opening, then a sweep of every scene.
3. List what it asks for that the engine lacks (new script objects, methods, record kinds), and whether any of it
   is a difference in a basic model (how scenes, streams or the interface work) rather than an addition.
4. The packager learns to recognize its data's form, and the differences between it and the games before it are
   given as named features and layouts in the engine's game feature table (`krolmeister-engine/core/data/game-features.json`),
   never by its title.
