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

![Site overview](docs/screenshots/site-overview.png)
![Site road](docs/screenshots/site-road.png)

The site is a coastal two-unit plant inspired by Fukushima Daiichi (seawall, intake and outfall basins, rubble breakwaters, quay) and Southern California (hills, palms, a small town with strip mall, gas station, apartments, billboards):

- Two reactor containment buildings with hollow, walkable interiors laid out like a Combustion Engineering 2x4 plant (San Onofre style): crane wall with SG compartments, operating deck, helical stair, reactor cavity with RPV head, two steam generators (channel head, tubesheet, lagged shells, steam dome, snubbers), four reactor coolant pumps (volute, seal housing, blue motor, flywheel), hot/cold legs with lagging and supports, pressurizer with surge line, four safety-injection tanks, polar crane, personnel airlock and equipment hatch. Equipment is modelled in 	ools/site-generator/blender/equip.py and ce_nsss.py.
- Auxiliary, fuel (spent-fuel pool), control (full main control room), turbine, diesel-generator, intake pump-house and radwaste buildings; stack, tanks, steam and feedwater pipe bridges.
- Security: double protected-area fence with razor wire, guard towers, SAF, main gate; plus offices, training, EOF, warehouses, fire station, tank farm, ISFSI with casks, 500 kV switchyard, helipad, met tower, sirens, parking with solar carports.
- Coast highway, plant roads with markings, rail, transmission towers, harbour with gantry crane and a ship, ~16k instanced trees, shrubs, grass, rocks, cars and props, ~500 interior lights.
- Full Lumen, virtual shadow maps, Nanite on structures, sky atmosphere, volumetric clouds and fog.

Spawn is at the main gate on the west side of the plateau, facing the plant.

### Controls

| Key | Action |
| --- | --- |
| WASD / mouse | Move / look |
| Shift | Sprint |
| Space | Jump; near a wall or ledge (up to ~2.9 m) it climbs / vaults automatically (hold Space in the air to grab ledges) |
| C / Ctrl | Crouch |
| V | Toggle first / third person |
| E | Talk to the nearest worker |
| `  ` | Console: `PWRGo gate/control/cont1/cont2/turb1/turb2/fuel1/fuel2/switchyard/beach/aerial`, `PWRTp x y z` (plant metres), `PWRTpv x y z yaw pitch`, `PWRCam 0/1`, `PWRFly`, `PWRPos` |

### Workers

About 40 plant workers (APWRNPC) with job routes: security patrols and gate checks, reactor operators and shift supervisor in the control room, auxiliary operators, radiation protection, chemistry, maintenance, fire brigade, engineers, commuters and visitors. Each shows a name tag with role and current activity. They use the mannequin until MetaHuman / Fab characters are wired in (see 	ools/site-generator/ue/ue_npcs.py).

### Honest scope note

The layout follows a generic Combustion Engineering 2x4 PWR (two hot legs, two steam generators, four pumps, 150 ft containment). It is **not** a drawing-accurate copy of any real plant: real plant designs are proprietary, and the geometry is stylised procedural modelling. Interiors are walkable but only lightly dressed and have not been fully visually QA'd. Expect rough spots (inside-out faces, floating props, lighting that needs tuning).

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

The generated assets are already committed under `unreal/PWRControlRoom/Content/PWRSite`, so rebuilding is optional. Ground and surface textures in `tools/site-generator/tex` are CC0 (Poly Haven) plus procedurally generated PNGs.

## Control room

`unreal/PWRControlRoom/Play-ControlRoom.bat` opens the empty architectural control-room shell (`/Game/ControlRoom/ControlRoom`). Built by `BuildControlRoom.py`.
