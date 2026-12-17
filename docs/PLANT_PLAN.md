# SONGS / PWRSite plant layout plan

Frame: +x toward the Pacific, +y along the coast (Unit 3 / +y, Unit 2 / −y). Plant grade z = 10 m (30 ft MSL). Sea z ≈ 0.9.

This document is the living plan for where every major system lives so later changes stay cheap. The separate `/Game/ControlRoom/ControlRoom` map is **not** touched by the level builder; the walkable control room shell lives in PWRSite.

## Site blocks

| Block | Blender centre / extent | Notes |
|-------|-------------------------|-------|
| Unit 3 containment | (−20, +65.88) | Dome + annulus + polar crane |
| Unit 2 containment | (−20, −65.88) | Mirror of Unit 3 |
| Aux buildings | east of each containment | CCW / CV / SI / CS pumps, HX, tanks, MCC |
| Turbine halls | HX = 73, parallel to shore | HP + 3×LP + generator + condensers below |
| Shared control building | (−35, 0) | Lobby L0, switchgear/battery L0, cable spreading L1, **main control room L2** |
| Fuel handling | (27, ±(DY+44)) | Spent fuel pool + cooling |
| Diesel | (−49, ±(DY+70)) | EDG rooms |
| Switchyard | (−131.5, 5) on mesa PAD2 | 230 kV |
| ISFSI | (−3, −314) | Dry casks |
| Intake / pump houses | overhanging shore at ±DY | Circulating water |
| Arrival plaza / spawn | (−53, −178) | Concrete apron, monument, visitor lots inland of rail |

## Primary systems (generators → coolant)

### Nuclear steam supply (per unit)
1. **Reactor vessel** — containment centreline, operating deck ~z+22.
2. **Steam generators (2)** — loop A/B; main steam to turbine hall via insulated lines at z≈26.
3. **RCPs (2)** — cold-leg side of each SG.
4. **Pressurizer** — surge line to hot leg.
5. **CVCS** — letdown / charging in aux (planned: L0 valve gallery + charged header).
6. **Safety injection / RHR / containment spray** — aux pump rooms + RWST interface.

### Secondary / turbine
1. Main steam headers → HP turbine → MSR → 3× LP → generator → exciter.
2. Condensers under the table → circulating water from intake → outfall.
3. Condensate / feedwater pumps → heaters → SGs (feed lines already stubbed in `build_all.py`).

### Electrical
1. Generator → iso-phase bus → unit transformer → switchyard.
2. Station / reserve transformers → 4.16 kV / 480 V switchgear in control building L0.
3. EDGs → 4.16 kV emergency buses.
4. 125 VDC batteries + inverters (control building battery room).

### Cooling water
1. Circulating water: intake → pump house → condensers → outfall.
2. Component cooling / saltwater systems in aux (HX rooms).
3. Spent fuel pool cooling in fuel building.

## Control room (PWRSite shell — current)

- Exterior: `CONTROL BUILDING` / `UNITS 2 & 3` signs.
- L0: lobby, 480 V / 4.16 kV switchgear, battery room (labelled).
- L1: cable spreading + relay/computer (labelled).
- L2 main control room: carpet, false ceiling, horseshoe board (Unit 2 south / Unit 3 north), RPS/ESFAS cabinets, overview wall, RO desks, shift supervisor glass office, kitchenette, yellow hazard stripe.
- `PWRGo control` teleports into L2 looking at the horseshoe. The detailed interactive panel map remains `/Game/ControlRoom/ControlRoom` and must not be overwritten.

## Roads / rail / traffic

- OSM roads and rails are **stamped** into the height field before terrain meshing so asphalt/ballast sit on graded benches (no origami stacking).
- Plant spur is a single cleaned inland track (OSM yard fragments skipped).
- Highway traffic: `APWRTraffic` ISMs on OSM lanes.
- Plant loop: turnaround bulbs + `plant_routes` in the manifest; every 4th parked lot car is an `APWRVehicle` AI driver. All lot cars are drivable (E to enter).

## Vehicles

- Bodies: `carb_<color>_<kind>` lofted meshes; wheels: `wheel_<kind>` (separate, spun by suspension).
- Kinds: sedan, hatch, suv, pickup, van.
- Physics: `APWRVehicle` raycast suspension + longitudinal/lateral tire forces; hits ragdoll players/NPCs ~6 s.

## Characters (open)

Still mannequin-based. Next: varied materials / MetaHuman / Blender humanoids on the same skeleton. Not alien hats forever.

## Open realism gaps

1. Switchyard transformers: fins, bushings, conservator, bus work (siteb).
2. Structure gap / consistency audit.
3. Poly Haven industrial props for interiors (no vehicles/humans there).
4. Fab / Megascans / MetaHuman when the user drops them in — wire only, do not invent assets.
