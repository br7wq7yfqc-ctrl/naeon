# Где лежат секреты

Этот файл говорит агентам, где искать ключи. Значения ключей сюда не пишут.

## Tripo API (Tripo-first 3D)

- Переменные: `TRIPO_API_KEY`, `TRIPO_API_BASE` (формат `.env`, `KEY=VALUE`).
- Бокс Grok Bot (общий Linux-компьютер агентов): `/home/box/.config/grokbot-keys/tripo_api.env` (`chmod 600`). Подключение: `set -a; . /home/box/.config/grokbot-keys/tripo_api.env; set +a`.
- MacBook владельца (`vladmann`): `/Users/vladmann/Documents/naeon/.env` и `/Users/vladmann/naeon/.env`.
- Проверка баланса: `GET $TRIPO_API_BASE/user/balance` (или `https://api.tripo3d.ai/v2/openapi/user/balance`) с заголовком `Authorization: Bearer $TRIPO_API_KEY`.
- Правило проекта: останавливать генерацию в Tripo, если баланс ниже 220 кредитов.
- Ключ не коммитить, не выводить в логи, чаты и CI; `.env` в `.gitignore`.
- Коннектор `tripo-studio` (MCP) привязан к отдельному Studio-аккаунту (ChatGPT), это не тот же баланс, что у API-ключа.
- Актуально на 01.01.2027.
