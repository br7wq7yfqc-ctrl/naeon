# Cybernex interceptor — «Кречет» (concept)

**Status:** concept / reference pending. No plate in `s3://neon/generations`. No locked UUID.  
**Slot:** `cybernex_interceptor` (ledger chat-lock, `file_id` null). Do not mint a slug.  
**Display name:** «Кречет» (Kréchet, gyrfalcon). Approved by owner 29.11.2026.  
**Faction:** Cybernex. Avian is the existing character form, not a ship faction.  
**Catalog:** [`ASSET_CATALOG.md`](../ASSET_CATALOG.md) v1.26. `QdM8V` stays `grot_medium_drone`.

S3 Index `generations/catalog.json` and `approved_sketches.json` stay untouched until a plate is approved.

## Class

| | |
|--|--|
| Class | Light interceptor / scout, single-seat |
| Role order | Intercept first. Recon and wing spotting second |
| Pure recon | `cybernex_scout_single_seat_recon_light` |
| Stealth role | `cybernex_stealth` |
| Era | Post-Schism play era. Absent from novel cycle 1 |
| Crew, lore | One Avian-form carrier on a neural jack, plus an unnamed nav core |
| Crew, game | Any Cybernex player. Same interceptor numbers for every pilot |

Faster and lighter-armored than `cybernex_fighter`. Lighter than multicrew `cybernex_heavy_fighter`. Smaller task than a corvette (`cybernex_corvette_CNX-77`).

## Silhouette

Arrow / dart hull, pointed nose, layered segmented plates. Swept stabilizers at the rear, one ventral keel. Three engines on a flat stern; exhaust into open space (ship-design: no niche). Stabilizers fold for atmospheric entry. The keel stays fixed. Fold is a mesh state, not a flight mode and not a stat.

Two pulse cannons sit under the nose. They are one weapon module drawn twice. Damage does not stack per barrel.

## Palette

Near-black hull, gunmetal panel breaks, cyan / turquoise seam lights, blue engine glow. Exhaust guidance from the owner still: about `#3FA9FF`. Seam accent already used on the live placeholder: emission `Color(0.15, 0.75, 1.0)` on the faction skin and `Color(0.15, 0.95, 1.0)` on `NoseMarker`.

This is the Avian form's dark recon livery of the Cybernex palette. Cyan seams stay. White / silver plates with cyan seams remain the default for other Cybernex hulls (`rules/03`: cyan / white / green emission). gROT red-purple is not this hull. `grot_interceptor` (`l6zkI`) is a separate locked plate.

Absorbent coating and lights-off (seam and engine emission at 0) are cosmetic. They do not move the stealth role off `cybernex_stealth`.

## Scale

| | |
|--|--|
| Length | ~24 m |
| Stabilizer span, open | ~16 m |
| Seat | Single |
| Against heavy fighter | Lighter than `cybernex_heavy_fighter`. That hull has no published metre length |
| Live placeholder | `HullMesh` prism `Vector3(2.0, 0.9, 3.2)`, `HullGLB` scale `1.2`, nose on local −Z |

The 3.2 m prism is the current gameplay proxy in `ShipController`, not this length. When a mesh is ingested, fit ~24 m along local Z with the nose on −Z. Do not treat 24 m as a new stat.

## Balance

Sidegrade inside the existing interceptor. No new stat row, no form-exclusive number, no pay wall. Story does not grant power.

Today the shared single-seat defaults are `ShipModule.make_engine` thrust `18` and `ShipModule.make_weapon` DPS `14`. This brief does not replace them. "Faster and lighter than the fighter" is the class read for a later data pass, not a Krechet-only thrust or hull value.

| Read | Uses |
|------|------|
| Intercept | Existing interceptor / single-seat weapon and engine numbers |
| Spotting | `ShipRoleProfile.make_scout`: `allows_scan` true, siege off. SCAN op-mode. Scout scanner numbers, not a new sensor |
| Frequency hearing | Lore and cosmetic only |
| Decoys that mimic a gROT frequency | Standard countermeasures. No new countermeasure stat |
| Two nose cannons | One `WEAPON` module. Visual only on two mounts |
| Avian pilot | Identity and animation. Any Cybernex player flies the same numbers |

Interior pocket stays `scout_single` (cockpit and airlock). No hangar.

## Godot

One Tripo generation, then Blender LOD. Budgets match `TRIPO_ASSET_MANIFEST.md` (tris, not a second cap):

| LOD | Budget | Use |
|-----|--------|-----|
| 0 | ≤ 12k tris | Close |
| 1 | ≤ 5k tris | Play |
| 2 | ≤ 1.5k tris | Far |

Class **A**, same band as `ships/scout_hull/`. Path when a mesh exists, and not before:

`ships/cybernex_interceptor/cybernex_interceptor_cybernex_lod{0,1,2}.glb`

Do not kitbash this plate onto `grot_interceptor`.

**Materials.** `Hull_Plate` (near-black, metallic, gunmetal breaks). `Seam_Emissive` (cyan). `Engine_Emissive` (blue, about `#3FA9FF`). Lights-off sets `emission_energy_multiplier` to 0 on seams and engines.

**Engines.** Flat transom, +Z. Marker3D `EngineMount_L`, `EngineMount_C`, `EngineMount_R`. Each mount gets a `GPUParticles3D` plume via `NeonParticles.thruster_plume` (node name `ThrusterPlume`) and a long trail via `NeonParticles.trail_attach` (node name `NeonTrail`). The live fallback remains one `ThrusterFX` at local `(0, 0, 2.2)` until the three mounts exist. Do not run both.

**Weapons.** `WeaponHardpoint_L` and `WeaponHardpoint_R` under the nose (−Z). Mesh path already used for the pulse cannon: `props/weapon_pulse_cannon/weapon_pulse_cannon_cybernex_lod1.glb`. Both mounts share one module; the live spawn offset for that module is `(0.75, 0.05, -0.35)`.

**Other markers, already in `ShipController`.** `NoseMarker`. `HatchPoint` (`Marker3D`) with child `HatchDoor`. Shield module offset `(-0.75, 0.15, 0.1)`. Engine-module visual offset `(0, 0, 1.25)`.

**Fold.** `Stabilizer_L`, `Stabilizer_R` rotate in for atmospheric entry. `Keel` does not fold. No new op-mode.

**Decoys.** Reserve `DecoyMount_L` and `DecoyMount_R`. No countermeasure script in this pass.

## Tripo (when the owner approves a plate)

One image-to-model run. Feed the owner's dark arrow-hull still. The file is not in git; do not invent a path. The nebula behind the ship is not part of the asset: crop it or ignore it. Do not upload the still, and do not patch `generations/catalog.json`, until the plate is approved.

Prompt draft:

> Hard-surface adult science-fiction single-seat interceptor, Cybernex, about 24 meters long, open stabilizer span about 16 meters. Near-black arrow or dart hull, layered segmented armor plates, gunmetal panel breaks, thin turquoise-cyan light only in the panel seams. Swept stabilizer wings at the rear, shown open, one ventral keel. Three bright blue engines on a flat stern transom, exhaust into open space, long blue trails, no engine niche. Pointed nose. Two small pulse cannons recessed under the nose. Fast, predatory, planar bird-like plates. Not organic, not biomass, not a brick, not a capital, not a second faction. No deployed landing gear, no nebula, no background, no text, no logo, no people. Neutral studio lighting, full ship in frame, three-quarter rear.

After lock: ortho plus that still, one mesh, Blender LOD and the Cybernex material only, bucket `s3://neon/generations/`, then the catalog row. Not before.

## Лор

**Статус:** черновик. Имя «Кречет» владелец утвердил 29.11.2026. Остальной текст секции ждёт решения владельца. Источник — черновик KNIGA `/workspace/kniga/lore/avian_ship_krechet_draft.md`. Черновик лежит у автора лора, вне репозитория. Пластину в `s3://neon/generations` кладём после утверждения, вместе с UUID. До этого у слота UUID нет.

Имя корпуса — «Кречет». Слаг остаётся `cybernex_interceptor`.

Корабль принадлежит эпохе после Разлома. В томе I романа его нет.

В предании за штурвалом один носитель птичьей формы. Связь с корпусом идёт через нервное гнездо. Второго пилота нет. Рядом работает безымянное навигационное ядро; имени ядру черновик не даёт. В игре тот же корпус ведёт любой игрок Кибернекса, и числа у всех одни.

Задача корпуса — перехват. Разведка и целеуказание звену идут следом. Чистый разведчик остаётся слотом `cybernex_scout_single_seat_recon_light`. Скрытность как роль остаётся у `cybernex_stealth`. Поглощающее покрытие, погашенные огни швов и «слух частоты» остаются обликом борта. Сканер берёт обычные числа разведчика. Ложные цели в предании повторяют частоту гРОТ; в игре это штатные ложные цели.

Длина около 24 м, размах раскрытых стабилизаторов около 16 м. Корпус легче многоместного `cybernex_heavy_fighter` и одноместный. Стабилизаторы складываются на входе в атмосферу. Под носом две импульсные пушки. Они делят один уже существующий модуль оружия, и урон остаётся числом этого модуля.

Тёмная окраска — разведывательная ливрея птичьей линии внутри палитры Кибернекса. Швы остаются циан. Корабль остаётся Кибернексом. В каноне форм Avian — следопыты и вестники, а `cybernex_avian_pathfinder` — персонаж. CX-HELIX остаётся стражем с птичьим уклоном каркаса. Черновик называет пилота только формой, без личного имени. Полярный ястреб и белая сова остаются первыми носителями Пантеона. «Кречет» — имя этого корпуса. Владелец утвердил его 29.11.2026.
