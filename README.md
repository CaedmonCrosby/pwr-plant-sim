# pwr-plant-sim

A pressurised-water-reactor (PWR) simulator project: control room, plant model and a walkable plant site.

## What is here

| Path | What it is |
| --- | --- |
| `unreal/PWRControlRoom/` | Unreal Engine 5.8 project (Blueprint only). Contains the control-room shell map and the **PWR site map**. |
| `tools/site-generator/` | Blender 5.3 + Unreal Python pipeline that generates the site meshes, materials and level. |
| `src/` | Early C# console plant simulator (visual state, rod control, scram). |
| `control-room-3d.html`, `pwr-mcr-panel-bodies.html` | Browser (Three.js) first-person control room prototype. |
| `docs/screenshots/` | Screenshots of the Unreal site map. |

## PWR site map (Unreal)

Map: `/Game/PWRSite/PWRSite`. Open with `unreal/PWRControlRoom/Play-PWRSite.bat` (first launch compiles shaders and takes a few minutes), or open `PWRControlRoom.uproject` in UE 5.8 and load the map.

![Site overview](docs/screenshots/site-overview.png)
![Site road](docs/screenshots/site-road.png)

The site is a coastal two-unit plant inspired by Fukushima Daiichi (seawall, intake and outfall basins, rubble breakwaters, quay) and Southern California (hills, palms, a small town with strip mall, gas station, apartments, billboards):

- Two reactor containment buildings with hollow, walkable interiors: crane wall, operating deck, helical stair, reactor cavity, RPV with CRDMs, four steam generators, four reactor coolant pumps, pressurizer, accumulators, polar crane, personnel airlock and equipment hatch.
- Auxiliary, fuel (spent-fuel pool), control (full main control room), turbine, diesel-generator, intake pump-house and radwaste buildings; stack, tanks, steam and feedwater pipe bridges.
- Security: double protected-area fence with razor wire, guard towers, SAF, main gate; plus offices, training, EOF, warehouses, fire station, tank farm, ISFSI with casks, 500 kV switchyard, helipad, met tower, sirens, parking with solar carports.
- Coast highway, plant roads with markings, rail, transmission towers, harbour with gantry crane and a ship, ~16k instanced trees, shrubs, grass, rocks, cars and props, ~500 interior lights.
- Full Lumen, virtual shadow maps, Nanite on structures, sky atmosphere, volumetric clouds and fog.

Spawn is at the main gate on the west side of the plateau, facing the plant. Controls: WASD, mouse look, Space to jump, Alt+F4 to quit.

### Honest scope note

The layout follows a generic Westinghouse 4-loop PWR (building arrangement, loop count, containment dimensions, equipment). It is **not** a drawing-accurate copy of any real plant: real plant designs are proprietary, and the geometry is stylised procedural modelling. Interiors are walkable but only lightly dressed and have not been fully visually QA'd. Expect rough spots (inside-out faces, floating props, lighting that needs tuning).

## Rebuilding the site from source

Requirements: Windows, Blender 5.3, Unreal Engine 5.8 (paths can be overridden with `$env:BLENDER` and `$env:UE_ROOT`).

```powershell
cd tools\site-generator
powershell -File run_blender.ps1                 # writes out\*.fbx and out\manifest.json
powershell -File run_ue.ps1 ue_materials.py      # textures + master materials + instances
powershell -File run_ue.ps1 ue_import_meshes.py  # imports FBX, assigns materials, collision, Nanite
powershell -File run_ue.ps1 ue_build_level.py    # builds /Game/PWRSite/PWRSite
```

The generated assets are already committed under `unreal/PWRControlRoom/Content/PWRSite`, so rebuilding is optional. Ground and surface textures in `tools/site-generator/tex` are CC0 (Poly Haven) plus procedurally generated PNGs.

## Control room

`unreal/PWRControlRoom/Play-ControlRoom.bat` opens the empty architectural control-room shell (`/Game/ControlRoom/ControlRoom`). Built by `BuildControlRoom.py`.
