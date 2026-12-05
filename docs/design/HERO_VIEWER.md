# Hero viewer (пятёрка героев NAEON)

Просмотрщик 3D-моделей пяти героев: Эгида, Медоед, Феликс, Авиан, Урсус.
Сцена: `godot/scenes/tools/hero_viewer.tscn`, скрипт: `godot/scripts/tools/hero_viewer.gd`.
Sci-fi шоурум: пол/стены/потолок из CC0 PBR-текстур ambientCG, пять поворотных подиумов
с циановой подсветкой, линейка роста у каждого, key/fill/rim + прожектор на выбранного героя,
WorldEnvironment (ACES, glow, SSAO, SSR, туман), ReflectionProbe.

## Запуск (macOS)

```
scripts/hero_viewer.sh import        # первый раз: импорт ассетов (headless)
scripts/hero_viewer.sh run           # интерактивно
scripts/hero_viewer.sh check         # headless-загрузка сцены, выход
scripts/hero_viewer.sh shots <dir>   # скриншоты viewer_<hero>.png и viewer_overview.png
```

Управление: `1-5` / `←→` герой, ЛКМ/ПКМ — орбита, колесо — зум, `Space` — турнтейбл, `L` — LOD0/LOD1, `A` — смена анимации idle/walk/run (для героев с ригом: GLB с AnimationPlayer).

## Где лежат ассеты (не в git)

Тяжёлые файлы в репозиторий не коммитятся (`*.glb`, `local/`, `/assets/` в `.gitignore`).

| Что | Путь |
|---|---|
| GLB героев | `godot/local/heroes/hero_{egida,medoed,felix,avian,ursus}_lod{0,1}.glb` |
| PBR-текстуры зала (1K, CC0 ambientCG) | `godot/local/heroes/tex/{MetalPlates006,MetalPlates001,DiamondPlate008C,Metal049A,Metal032}/{Color,NormalGL,Roughness,Metalness}.jpg` |
| Исходники Tripo | `pipeline/inbox/hero_<id>_storm/model.glb` (+ `meta.json` с task_id) |
| Референсы / концепты | `assets/heroes/storm/` (кропы «Буря в горах» + изолированные фронтальные кадры) |

Если GLB нет — на подиуме стоит капсула с именем героя («нет GLB»). Если нет текстур — нейтральный металл.
Текстуры зала: скачать с ambientCG `<Id>_1K-JPG.zip`, разложить как в таблице.

## Пайплайн моделей

1. Фронтальный кадр героя: кроп с обложки «Буря в горах» (основной канон анфаса),
   изолирован на нейтральном фоне с сохранением дизайна; «Битва за Ковчег» — для цветов/деталей.
2. Tripo image-to-model v2.5, PBR, `--quality high --face-limit 50000`:
   `python3 pipeline/scripts/generate_tripo.py --image <img> --name hero_<id>_storm --quality high --face-limit 50000`.
3. Blender 4.5 headless: `pipeline/scripts/run_hero_blender.sh` → `hero_blender_process.py`
   (поворот лицом к +Z Godot, масштаб под канонический рост, origin в ногах, чистка мелких островов,
   проверка нормалей, непрозрачные материалы, текстуры ≤2048, LOD0 40k / LOD1 10k треугольников, превью Eevee).

Рост: Эгида 185, Медоед 150, Феликс 183, Авиан 190, Урсус 225 см.

## Риггованные герои (v2, Tripo v3)
- Клиент: `pipeline/scripts/tripo_v3.py` (ключ из `.env`, не печатается; лог в `pipeline/local/tripo_v3/log.jsonl`, gitignored).
- Пайплайн: multiview-to-model (v3.1, Ultra, PBR, face_limit 80k) → rig-check → rig (biped, mixamo, v3.0-20260909) → retarget idle/walk/run in place.
- Blender: `pipeline/scripts/hero_rigged_process.py` — масштаб и поворот через корень арматуры (кривые анимаций не трогаются),
  центрирование горизонтального смещения Hips (Tripo in-place оставляет константный сдвиг у run), LOD1 ~15k с весами.
- Первым так сделана Эгида (`hero_egida_lod0/1.glb`); v1 лежит в `local/heroes/v1/`.

## Глаза (открытые веки + 3D-глазные яблоки)
`pipeline/scripts/hero_eyes.py` вызывается из `hero_rigged_process.py`, если 7-м аргументом передан JSON (пример: `pipeline/scripts/eyes_egida.json`):
локально уплотняет сетку вокруг глаза, вырезает миндалевидный разрез (a, b_up, b_low, tilt), выравнивает край век по кривой,
делает «гнездо» (экструзия края внутрь до яблока — в профиль не видно пустоты головы), рисует тёмную кромку век и
обесцвечивает старый циановый оттенок щели в Color, делает веки матовыми в ORM; добавляет эллипсоидные яблоки
(янтарная радужка, зрачок, лимбальное кольцо, roughness 0.08 + clearcoat → KHR_materials_clearcoat), 100% вес на `mixamorig:Head`.
Вершины век защищены от децимации LOD1. Рендеры до/после: `{name}_face_{front,34,profile}_{before,after}.png`, `{name}_eye_macro_*`.
В Godot режим shots сохраняет `viewer_<id>_face_{front,34,profile}.png`.

## Мех (F) и правки анимации
- `pipeline/scripts/hero_fur_mask.py` пишет вершинный цвет `fur` (RGB=1, A=маска: кости Head/Neck, без тёмного носа/губ и зоны глаз) → glTF COLOR_0.
- `godot/shaders/hero_fur_shell.gdshader` — shell fur: 14 оболочек через `next_pass` базового материала, длина 12 мм, лёгкая гравитация.
  Клавиша **F** включает/выключает мех (только поверхности с маской). В режиме shots: `viewer_<id>_face_{front,34,profile}_fur.png`, `viewer_<id>_fur.png`.
- `pipeline/scripts/hero_anim_fix.py` — `lean_fix` в hero cfg: доворот позвоночника в мировой оси X по кадрам (Эгида, run: наклон корпуса 33° → 15°).
- LOD1: когти (дистальные фаланги пальцев рук и пальцы ног) защищены от децимации.
- Экспорт идёт в POSE-режиме (в REST экспорт с force_sampling запекал плоские анимации).
- `pipeline/scripts/hero_detail_shots.py` — рендеры кистей, стоп/подошв и бега сбоку для проверки LOD.

## Полировка 2 (нос, глаза в профиль, вес)
- `pipeline/scripts/hero_nose.py` (`"nose"` в hero cfg): уплотняет мочку носа, вылепливает ноздри, пишет в Color/ORM/NormalGL
  кожистый «булыжный» рисунок, roughness ≈0.42–0.55, metal 0, AO в ноздрях; снимает глянец/циан на спинке носа.
- Глаза: `a_out` (шире наружный угол), `yaw_out_deg` (ось яблока чуть наружу), `cornea_bulge` (купол роговицы),
  `ruv_ratio`, `rim_percentile` + веки «ложатся» на яблоко (`lid_falloff_m`) — радужка читается в профиль.
- Экспорт текстур JPEG q90 (`HERO_IMG_FMT`/`HERO_IMG_Q`): Эгида LOD0 38.6 → 9.9 МБ, LOD1 14.0 → 3.4 МБ.
- Быстрый предпросмотр лица без экспорта: `HERO_PREVIEW=1`. Shots: добавлен `viewer_<id>_face_nose.png`.

## Eyes v3 (symmetric, converging, non-plastic)
- `hero_eyes.py`: skin around both eyes is mirror-averaged (`sym_inner_m/sym_outer_m`), the left eye frame is
  built from both raycasts and mirrored about the head midline; eye_R / eye_cornea_R are exact mirror copies
  (`mirror_error_mm` = 0). Eye axes aim at a convergence point `gaze_m` (2 m) in front, ~1.35° inward each — no outward yaw.
- Ball apex sits `protrude_m` (3.5 mm) in front of the mean rim plane; lids drape radially; socket faces use `eye_socket_dark`.
- Iris: radial fibres, collarette, dark limbal ring, larger round pupil, top lid-contact AO, recessed under a separate
  cornea dome (`iris_recess`, `cornea_bulge`). Lids: neutral fur colour over the old painted liner, black rim, wet lower-lid line.
- Blender cornea = Add(Transparent, glossy Principled); `finalize_for_export()` converts it to Principled alpha 0.06 for glTF.
- Godot: `HeroEyeMaterials.apply()` (scripts/tools/hero_eye_materials.gd) swaps the cornea for a premultiplied-alpha
  clear-coat StandardMaterial3D, eye roughness 0.42; eye_* surfaces are skipped by the fur shells.
- Viewer shots add `34L`, `profileL`, `eyes` (front close-up).

## Eyes v3 cleanup (artifacts)
- Lid cleanup per eye (`clean_scale` 2.3 — larger values pull in unrelated geometry inside the ball radius, `clean_iter`, `clean_factor`): backfacing skin faces near the eye are flipped,
  the lid annulus is Laplacian-relaxed with the rim pinned, then everything inside the ball is pushed out radially
  (removes the dark inner/outer-corner shards and the folded lower lid).
- Ball + cornea are clipped to the rim cone seen from the ball centre + `ball_clip_margin_deg` (12°): nothing outside the
  lid opening can poke through the skin (dark crescent / white strip under the lower lid, cyan cornea edge).
- Texture pass: full de-tint out to `desat_full` (2.0 ellipse radii) fading over `desat_span`; fur neutral colour
  (`neutral_amt`, `neutral_span`); NormalGL flattened in the same band (the old slit relief caught the cyan rim light).
- `crack_snap_m`: open Tripo flap edges within `crack_radius_m` of an eye are snapped onto the nearest other surface
  (see-through slit under the inner corner).
- Godot cornea: additive premultiplied ShaderMaterial (`HeroEyeMaterials.CORNEA_SHADER`): Blinn highlight per light,
  faded at grazing angles, no env reflection → one small soft highlight, no coloured rim fringe. Shots add `eyesmacro`.
