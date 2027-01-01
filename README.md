# NAEON

Многопользовательская онлайн-игра во вселенной Aexion (Cybernex vs gROT).

**Репозиторий:** https://github.com/br7wq7yfqc-ctrl/naeon  
**Концепция:** [CONCEPT.md](CONCEPT.md)  
**План разработки:** [DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md)  
**Бар OPEN SPACE:** [docs/design/OPEN_SPACE_SC_BENCHMARK.md](docs/design/OPEN_SPACE_SC_BENCHMARK.md)  
**Локальный сетап:** [docs/LOCAL_SETUP.md](docs/LOCAL_SETUP.md)  
**Handoff:** [docs/HANDOFF.md](docs/HANDOFF.md)  
**Агентам:** [docs/agents/NAEON_AGENT_HANDOFF.md](docs/agents/NAEON_AGENT_HANDOFF.md)

## Unreal Engine 5

По решению от 14.12.2026 игра делается заново на Unreal Engine 5.9. Проект лежит в `unreal/`.

- [Архитектурный план и этапы](docs/ue5/ARCHITECTURE.md)
- [Установка и запуск](docs/ue5/SETUP.md)

## Прежний прототип (Godot 4.7.2)

Не развивается, в новую версию не переносится.

```bash
git clone https://github.com/br7wq7yfqc-ctrl/naeon.git
cd naeon
# Открыть папку godot/ в Godot 4.7.2
# Main scene: scenes/test/TestArena.tscn
```

### Что уже playable

P0.6 на RTX 3090 (17 Aug 2026): OPEN SPACE — посадка / EVA / взлёт, hold-S 770→0, 6 мин / 60 FPS. Не FPS PASS на llvmpipe. Галактику не открывали.

| Сцена | Содержание |
|-------|------------|
| `OpenSpace` | ARK, один пад, петля land / EVA / takeoff (игрушечный масштаб ~770 м) |
| `TestArena` | Clash sandbox (`Tab`). Не карта галактики |
| `SpaceTest` | Semi-Newtonian ship, modules, fire, land → TestArena |

**Управление (TestArena):** WASD, мышь, Space, Shift, Q/E/R/F, Tab → космос  
**Управление (Ship):** WASD + Space/Shift, Q огонь, E посадка, R модуль

## Структура

```
naeon/
├── unreal/                 # Проект на Unreal Engine 5.9
├── godot/                  # Прежний прототип на Godot 4.7.2
├── assets/                 # Тяжёлые ассеты (gitignore)
├── pipeline/               # Tripo → Blender → dual-theme
├── docs/                   # Документация + handoff
├── scripts/                # Sync utilities
├── CONCEPT.md
└── DEVELOPMENT_PLAN.md
```

## Asset pipeline

```bash
export TRIPO_API_KEY=tsk_...
./pipeline/scripts/run_pipeline.sh "cybernex canine robot, dark neon" canine_scout B
```

См. [docs/ASSET_PIPELINE.md](docs/ASSET_PIPELINE.md).

## Правила

- Тяжёлые ассеты **никогда** не коммитятся (`assets/`)
- Секреты только в `.env` / GitHub Secrets
- Клиент: **macOS + Windows**
