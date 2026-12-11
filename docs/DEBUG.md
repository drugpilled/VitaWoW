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
| `.dbg questobj` | puts the quest Milly's Harvest in the log and four of its grape bushes (object 161557) 3-9 yards in front of you: the test for using quest objects with the interact button |
| `.dbg goto <name>` | teleport next to the first spawn of a creature whose name contains the text (trainers, bosses, vendors) |
| `.dbg level N` | raise your level (1-60), with the level-up stats |
| `.dbg money GOLD` | add gold |
| `.dbg item <id or name> [n]` | add an item (name: shortest match) |
| `.dbg learn <spell id>` | learn one spell |
| `.dbg learnall` | every class-trainer spell of your class you could train at your level (ranks included) |
| `.dbg cd` | clear spell cooldowns |
| `.dbg heal` | full health and power |
| `.dbg god` | toggle: health refilled every step |
| `.dbg spellname <id>` | name of a spell |

## last_run.txt (written at start, before anything else)
`sdmc:/3ds/w3dproto/last_run.txt` = build number, compile time, and one line saying whether the perf log files opened
(`perf log writing (csv ok errno 0, events ok errno 0)`, `NOT fully opened ... errno N`, or `OFF by the setting`).
If a log looks old, this file says if the run wrote one. A log whose first lines don't match its run is a stale copy.
