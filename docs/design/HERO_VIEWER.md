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

Управление: `1-5` / `←→` герой, ЛКМ/ПКМ — орбита, колесо — зум, `Space` — турнтейбл, `L` — LOD0/LOD1.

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
