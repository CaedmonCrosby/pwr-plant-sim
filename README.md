# pwr-plant-sim

A pressurised-water-reactor (PWR) simulator project: control room, plant model and a walkable plant site.

## What is here

| Path | What it is |
| --- | --- |
| `unreal/PWRControlRoom/` | Unreal Engine 5.8 project (C++ module PWRControlRoom + content). Contains the control-room shell map and the **PWR site map**. |
| `tools/site-generator/` | Blender 5.3 + Unreal Python pipeline that generates the site meshes, materials and level. |
| `src/` | Early C# console plant simulator (visual state, rod control, scram). |
| `control-room-3d.html`, `pwr-mcr-panel-bodies.html` | Browser (Three.js) first-person control room prototype. |
| `docs/screenshots/` | Screenshots of the Unreal site map. |

## PWR site map (Unreal)

Map: `/Game/PWRSite/PWRSite`. Open with `unreal/PWRControlRoom/Play-PWRSite.bat` (first launch compiles shaders and takes a few minutes), or open `PWRControlRoom.uproject` in UE 5.8 and load the map.

![Main Menu](docs/screenshots/site-menu.png)
![Multiplayer Shift](docs/screenshots/site-multiplayer.png)
![Site overview](docs/screenshots/site-overview.png)
![Coastal twilight](docs/screenshots/site-twilight.png)
![Main Control Room](docs/screenshots/site-mcr.png)
![Containment Operating Deck](docs/screenshots/site-containment.png)
![Turbine Hall](docs/screenshots/site-turbine.png)

The site is laid out on the **real San Onofre Nuclear Generating Station (SONGS) footprint**, using OpenStreetMap and a terrain model for the coast, roads, rails, power lines, buildings and tanks, all transformed into one plant frame (+x toward the Pacific / SSW, +y along the coast toward Unit 3; Unit 2 at y = -65.9 m, Unit 3 at y = +65.9 m, 131.8 m apart). Data and scripts: `tools/site-generator/geo/` and `blender/geo_world.py`.

- Terrain from a 4 m DEM, graded into the 30 ft MSL plant pad, the ~30 m (100 ft) mesa bench for the 230 kV switchyard, the ISFSI pad and the access-road cut down the bluff; the Pacific on the real coastline.
- Real surroundings: Interstate 5 (lanes, bridges, markings, traffic), Old Pacific Highway, local roads with parked cars, the BNSF/Metrolink coast line and the plant rail spur, transmission towers and lines, OSM buildings (gable/flat roofs, windows), tanks and fences, instanced scrub, trees, tufts, rocks and street palms.
- Two reactor containment buildings with hollow, walkable interiors laid out like a Combustion Engineering 2x4 plant (San Onofre style): crane wall with SG compartments, operating deck, helical stair, reactor cavity with RPV head, two steam generators, four reactor coolant pumps, hot/cold legs, pressurizer with surge line, four safety-injection tanks, polar crane, personnel airlock and equipment hatch.
- Auxiliary, fuel, control (full main control room), diesel-generator and radwaste buildings, turbine halls rotated parallel to the shore with steam and feedwater lines from the aux buildings, seawater intake structures, demineralized water tanks. There is no tall stack (SONGS has none).
- Security: protected-area fence with razor wire, SAF, vehicle sally port with gate house and jersey chicane, parking, fire station, warehouse, training building, fuel-oil tank farm, sirens, the north ISFSI with casks, 230 kV switchyard on the mesa bench.
- Full Lumen, virtual shadow maps, sky atmosphere, volumetric clouds and fog; weather and day/night cycle.

Spawn is in the north parking lot by the access road, facing the Unit 2 dome.
### Controls

| Key | Action |
| --- | --- |
| WASD / mouse | Move / look |
| Shift | Sprint |
| Space | Jump; near a wall or ledge (up to ~2.9 m) it climbs / vaults automatically (hold Space in the air to grab ledges) |
| C / Ctrl | Crouch |
| V | Toggle first / third person |
| E | Talk to the nearest worker |
| Enter | Station Radio chat (multiplayer text chat) |
| `  ` | Console: `PWRGo gate/control/cont1/cont2/turb1/turb2/fuel1/fuel2/switchyard/isfsi/beach/aerial`, `PWRHost`, `PWRJoin ip:7777`, `PWRChat msg`, `PWRTp x y z` (plant-frame metres), `PWRTpv x y z yaw pitch`, `PWRCam 0/1`, `PWRFly`, `PWRPos` |

### Multiplayer (Zero-Backend)

Open **MULTIPLAYER** from the Title Screen or Pause Menu (`Esc`):
- **Host Shift**: Starts a native Unreal Engine 5.8 Listen Server on UDP `7777` (up to 16 crew) and broadcasts on LAN (UDP `7788`) — zero external servers, accounts, or backend hosting needed.
- **Auto-Discovered LAN Shifts**: Anyone on the same Wi-Fi/LAN (or two windows on the same PC) sees your live shift automatically and joins in one click.
- **Direct IP Connect**: Join over the internet using Tailscale, ZeroTier, Hamachi, or router port-forward `7777/UDP` by entering `<IP>:7777`.
- **Synced World**: Replicated player uniforms, hardhats, held 3D tools, flashlights, overhead `[ROLE] Callsign` nameplates, vehicles, NPCs, SAF security portals, time-of-day/weather, and `[Enter]` Station Radio chat.

### Workers

About 40 plant workers (APWRNPC) with job routes: security patrols and gate checks, reactor operators and shift supervisor in the control room, auxiliary operators, radiation protection, chemistry, maintenance, fire brigade, engineers, commuters and visitors. Each shows a name tag with role and current activity. They use the mannequin until MetaHuman / Fab characters are wired in (see tools/site-generator/ue/ue_npcs.py).

### Honest scope note

The layout follows a generic Combustion Engineering 2x4 PWR (two hot legs, two steam generators, four pumps, 150 ft containment). It is **not** a drawing-accurate copy of SONGS: real plant designs are proprietary. The site plan, terrain and surroundings follow public map and elevation data; building footprints inside the plant are placed to match the real arrangement, but the geometry is stylised procedural modelling. Offsite buildings are OSM footprints extruded to estimated heights. Interiors are walkable but only lightly dressed and have not been fully visually QA'd. Expect rough spots (inside-out faces, floating props, lighting that needs tuning).

## Rebuilding the site from source

Requirements: Windows, Blender 5.3, Unreal Engine 5.8 (paths can be overridden with `$env:BLENDER` and `$env:UE_ROOT`).

```powershell
cd tools\site-generator
powershell -File run_blender.ps1                 # writes out\*.fbx and out\manifest.json
powershell -File run_ue.ps1 ue_materials.py      # textures + master materials + instances
powershell -File run_ue.ps1 ue_import_meshes.py  # imports FBX, assigns materials, collision, Nanite
powershell -File rebuild_level.ps1               # deletes + rebuilds /Game/PWRSite/PWRSite (level, lights, workers)
powershell -File gameshot.ps1 -Name test -Pre "PWRCam 1,PWRTpv -11 79 10.2 -115 -3"   # screenshot to %USERPROFILE%\shots
```

The generated assets are already committed under `unreal/PWRControlRoom/Content/PWRSite`, so rebuilding is optional. Ground and surface textures in `tools/site-generator/tex` are CC0 (Poly Haven) plus procedurally generated PNGs. 3D vehicle models and interiors are adapted from CARLA Simulator 0.9.16 vehicles (CC-BY-4.0), Cozu.xyz vehicles (CC-BY-4.0), and Tevy.dev Golf Cart (CC0-1.0).

## Control room

`unreal/PWRControlRoom/Play-ControlRoom.bat` opens the empty architectural control-room shell (`/Game/ControlRoom/ControlRoom`). Built by `BuildControlRoom.py`.
