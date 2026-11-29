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
