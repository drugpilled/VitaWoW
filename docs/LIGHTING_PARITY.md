# Lighting parity with the 1.12 client

What the original does, what WoWVita does since data revision 25, how sure each claim about the original is, and what is still
different. Replaces the design notes in `LIGHTING_CHECKLIST.md` (kept as the history of the earlier work).

Sources: [wowdev.wiki WMO](https://wowdev.wiki/WMO) and [WMO/Rendering](https://wowdev.wiki/WMO/Rendering) (documentation of the client),
the [getMaNGOS WMO page](https://www.getmangos.eu/wiki/referenceinfo/clientfiles/wmo-file-r20030/), WoWee's source (a
reimplementation, used as a second opinion only) and the values in real converted data. "Documented": the wiki describes the client's
code. "Data": the files only make sense this way. "Inferred": neither; our best reading.

| What | The original | WoWVita | Certainty |
|---|---|---|---|
| Outdoor light | texture * (ambient + sun * max(0, N.L)), two colours of the zone's Light.dbc curves (LightIntBand 0 the sun, 1 the ambient light; [wiki](https://wowdev.wiki/DB/LightIntBand)) | the same, per channel, in the vertex shaders (`model*.v.pica`, `terrain.v.pica`, `skin.v.pica`); the ground, far shells and horizon meshes bake only N.L | documented |
| Building surfaces | by render batch: baked (int), sun (ext), blend at the portals (trans, AttenTransVerts); material 0x8 and groups without MOCV take the sun | the same, `converter/src/wmo_light.hpp`: the vertex alpha is the share of outdoor light | documented |
| Windows at night (F_SIDN) | glow in the material's colour at night | the same; in between 5:30 to 6:30 and 19:30 to 20:30 | documented, hours inferred |
| Furniture in rooms | MODD colour in place of the sun, MOHD ambient | the same (`common/w3d_doodad_light.h`, placement light record `PLT2`) | documented |
| Units and objects in rooms | the floor's baked colour under them, the same from all sides | the same (`game/source/char_light.hpp`); the floor's alpha blends to daylight at doorways | documented for the lookup, the blend at doorways inferred |
| Lamps (MOLT) | no effect at run time: already in the baked colours | none (the earlier tint is gone) | data and documentation |
| Zone volumes (Light.dbc) | spheres, all inside the inner radius, evenly less to the outer one | the same (`sky.cpp`), height from the last column of `sky.txt` | data; the linear falloff inferred |
| Zone fog | end and start share from LightFloatBand | the same, but never past the draw distance | documented |
| Fog in rooms (MFOG) | the fogs an indoor group names, by the camera's distance to them | the same (`W3dRoomFogTable`), over the zone's fog | fields documented, blending inferred |
| Added light in fog | fades to black | the same | documented |
| Unfogged and unlit materials | flags on M2 and WMO materials | the same (`W3D_SUBF_NOFOG`, `W3D_SUBF_UNLIT`) | documented |
| Storm light | the volume's storm parameters | the same | documented |

## Known differences

- **Black furniture shared by a room and the outside** (the sails over the way into Booty Bay, a transport ship's sails, the oil
  platform's stack and its smoke) takes the daylight by name (`game/source/furniture_light.hpp`): packed as furniture of the room its
  colour and ambient are both black. That the original draws these outdoors is from what players see (#306), not from documentation.
- **Sun direction.** The original's light moves a little over the day (from the client's direction
  table: polar angle 127 degrees at noon and midnight, 110 at 6:00 and 18:00). The ground's share is baked, so one direction serves
  all: noon's, at most 17 degrees off (`common/w3d_sun.h`).
- **Middle of a doorway.** The client moves the vertex colour towards 127 and the batch towards the sun; we mix the two lights. Both ends
  are equal, the middle differs a little.
- **Glowing windows inside rooms** (F_SIDN on an int batch) do not glow: their vertex colour holds the baked light.
- **Ships and zeppelins.** Units in a cabin of a moving building take the outdoor light (the floor lookup covers placed buildings).
- **Water** is the zone's water colour with the texture added to it: `lake_a` holds only the light on the ripples (mean 4 of 255), so
  multiplying made every water black at any hour (#368, `game/source/water_color.hpp`; that the original adds is inferred from the
  texture). Its colour is the original's own curve over the day, shallow and deep, lakes and sea apart (LightIntBand 14..17), and its
  opacity the zone's (LightParams), blended between light volumes and towards the storm set like the sky: the pack's WLIT entry
  (`common/w3d_water_light.h`, data revision 28). How deep the water is at a corner is read back from the baked opacity. Data without the
  entry (Wrath so far) keeps the converter's noon colours, dimmed by the root of the light sum's fall (`sky::liquidLightShare`, #329). Lava
  and slime are never lit, as in the original. The depth at which water counts as deep (6 yd, sea 9 yd) is our estimate. Under water the
  look is still the converter's noon one, from the liquid, not from MFOG's underwater entry.
- **Far tree cards** are pictures with the shading in them; ambient and sun are applied to their mean.
- **Spirit world.** Our own grey look and short sight (option in the settings), not the death parameters of Light.dbc.
- **Draw distance.** Fog that ends past our draw distance is pulled in to it.
- **In-house on purpose:** the clouds, sun and moon, god rays, and the ground's sun shadows.

## Checks

`converter/tests/wmo_light_test.cpp`, `check_wmo_light.py` (batches, doorways, room fog in a pack), `uv_range_test` (furniture),
`game/tests/run_static_batch.sh`, `run_char_light.sh`, `run_sky.sh`. In the game: `.dbg lights furniture`, `.dbg charlight`,
`.dbg lights near`.
