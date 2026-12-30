# Test mode (offline)

Type these in the chat box. Offline only. `.dbg help` lists them in game.

| Command | What it does |
|---|---|
| `.dbg pos` | map, coordinates, level (for bug reports) |
| `.dbg tele <place>` / `.dbg places` | teleport to a named place (cities, first towns, Deadmines / Wailing Caverns / Blackrock doors); `.dbg tele` or `.dbg places` with no name opens a scrollable list on the touch screen: pick a place, press Teleport (or the interact button) |
| `.dbg skill` | every skill you have to its maximum |
| `.dbg rep <faction id> [n]` | reputation with a faction (default: exalted) |
| `.dbg mount` | riding skill 75 and your race's basic mount spell |
| `.dbg fall <yards>` | the damage of a fall of that height |
| `.dbg home` | to the hearthstone's bind point |
| `.dbg kit` | 4 bags, food, water, potions and the reagents of every spell in your book |
| `.dbg speed N` | run speed x N (1 to 30; `speed 1` is normal) |
| `.dbg fly` | fly: forward goes where the camera looks, jump = up, walls still stop you. Turning it off in the air makes you fall (use `god`) |
| `.dbg noclip` | fly through walls and floors too (toggle again to switch off) |
| `.dbg tele x y z [map]` | teleport (any continent or instance map) |
| `.dbg profiler test` (also `.profiler test`; `.dbg profiler stop`) | a measured flight, about 10 minutes, offline only: teleports to five cities and towns (Goldshire, Stormwind, Ironforge, Undercity, Orgrimmar), then to Stranglethorn, the Barrens, Ashenvale, the Fargodeep Mine and the Deadmines (a place whose map has no pack on the card is skipped, with a note). Add `cities` or `wild` to any profiler command for one half of them. You cannot be hurt during any profiler run, and are taken back to where you started at its end; your own `.dbg god` setting stays as it was. It loads each place, and flies a loop of 20 yd/s through it at 2-6 yd over the ground with fly + noclip on. Auto-detail is off meanwhile, so the full detail is measured. The report goes into perf_events.txt (the run's one log) as `PROFILE ...` lines, per stage (`load X`, `fly X`): frames per second, frame-time percentiles, how much of the frame is waiting (GPU / vsync / pacer) against work, the phases by size, the renderer's counters, the GL layer's counters (draws, program switches, uniform uploads, bind calls, buffer uploads, time inside the draw calls) and the five worst frames with where they were. The first lines are the settings of the run. |
| `.dbg lights` | lighting phase 4: the map's local light catalog (LLIT): load status (absent / loaded / over the 8 MiB cap / read failed / malformed), total and active lights, groups, tile references, memory (pack entry, resident, load peak, tile lists). The same line goes into perf_events.txt at every map load. Client-side, online or offline |
| `.dbg lights near` | the 3 nearest active local lights within 200 yd: id, MOLT type and flag bytes, RGB and alpha, intensity, attenuation start-end, distance and position, how many streamed tiles hold it, its architectural groups (tile x_y:placement index) |
| `.dbg lights furniture` | the 5 placements nearest to you (12 yd): model id, WMO group or doodad, batched or not, whether it has baked vertex colours, the MODD colour and MOHD ambient attached (if any) and which rule the renderer uses: the building's ambient plus the piece's own colour, or the zone's ambient and sun. Use it next to furniture that does not match the baked walls |
| `.dbg charlight [on\|off]` | how many units were drawn, how many of them take a building floor's light, and what the lookup costs a frame |
| `.dbg lights markers` / `radius` / `off` | markers over active lights within 80 yd (a square in the light's colour, `#id type`); `radius` adds the attenuation rings (bright dots: end, dim dots: start). Debug only: a linear scan of the catalog every frame |
| `.dbg questobj2 [quest id or title]` | one quest and its objects around you (5-9 yards, 30 minutes): the quest is force-accepted, its use-object objectives and the chests whose (quest) loot holds its items are placed. Default: Milly's Harvest (quest 3904: 6 grape bushes of object 161557) |
| `.dbg questobj [type] [n]` | puts objects that quests use around you (5-9 yards, 30 minutes) and force-accepts their quests (at most 16): `n` (default 3) of each game object type spread over the whole list, so the obscure ones turn up too. Types: 10 goober, 3 chest, 1 button, 0 door, 9 text, 22 spell caster, 18 ritual. A goober / chest uses the quest in its own data (goober data1, chest data8), the rest the quest whose objective is to use them. `.dbg questobj 10 8` = eight quest goobers. Each object is listed in the chat (type, name, entry, quest). |
| `.dbg goto <name>` | teleport next to the first spawn of a creature whose name contains the text (trainers, bosses, vendors) |
| `.dbg level N` | raise your level (1-60), with the level-up stats |
| `.dbg money GOLD` | add gold |
| `.dbg item <id or name> [n]` | add an item (name: shortest match) |
| `.dbg learn <spell id>` | learn one spell |
| `.dbg learnall` | every class-trainer spell of your class you could train at your level (ranks included) |
| `.dbg ahtest` | the auction house market's automatic audit on a scratch save (your character, auctions, mail and market are untouched): the catalog, weighted stock, stacks and prices, the sale curve, the crafting bonus, the refresh timer, one evaluation per auction per refresh, payment by mail, a save round trip. Failures are listed in chat; it ends with "Auction house market audit: N passed, M failed. Live character, auctions and market unchanged." See docs/AUCTION_HOUSE_DESIGN.md |
| `.dbg jobtest <name>` / `.dbg jobtest all` | fully automatic audit in an isolated world (your character, bags and save are untouched; the last line says so). Names: mining, riding, herbalism, skinning, blacksmithing, engineering, alchemy, leatherworking, tailoring, enchanting, fishing, cooking, firstaid, lockpicking, weaponskills, poisons, smelting. Each covers its ranks, trainer data, cap, save round trip and unlearning, then its own rules (tools, foci, reagents, full pack, interruption, failure and skill-up rates, item use). Failures are listed in chat; each suite ends with "<Name> data and runtime audit: N passed, M failed. Live character unchanged." `all` runs every suite in turn and keeps the game busy until the last line. See docs/PROFESSIONS_CHECKLIST.md |
| `.dbg cd` | clear spell cooldowns |
| `.dbg heal` | full health and power |
| `.dbg god` | toggle true invulnerability: melee, spells, periodic effects, redirected damage, falls and environmental damage cannot reduce your health |
| `.dbg spellname <id>` | name of a spell |

## last_run.txt (written at start, before anything else)
`sdmc:/3ds/w3dproto/last_run.txt` = build number, compile time, and one line saying whether the perf log files opened
(`perf log writing (csv ok errno 0, events ok errno 0)`, `NOT fully opened ... errno N`, or `OFF by the setting`).
If a log looks old, this file says if the run wrote one. A log whose first lines don't match its run is a stale copy.

`.dbg profiler fast`: the same flight with the GL layer's split timers off (their clock reads cost frame time). Use it for the true work/fps; `profiler test` keeps the draw-path split and reports what the timers cost.

`.dbg profiler floor`: stands in each place with drawing, world, HUD, creatures and offline server switched off in turn, and times the graphics chip. `.dbg profiler replay`: writes down one frame's calls to the graphics chip and makes them again without the game or the GL library. `.dbg profiler gpu`: the graphics chip's time with one kind of drawing left out in turn. All print FLOOR lines.

- `HEAP CORRUPT: malloc bin N is broken ... between "A" and "B"` (perf_events.txt, Vita only): every perf mark checks malloc's free-list bins; a broken pointer means something wrote over freed memory in that stretch of the main loop (A = last mark with a sane heap, B = the mark that found it). Read-only, at most 8 lines.
