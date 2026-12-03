# Рефакторинг: Новая модульная структура

## Выполнено

Успешно выполнен рефакторинг кодовой базы с переходом на чистую модульную архитектуру:

### Новая структура lib/

```
lib/
├── core/                   # Фундамент: типы, интерфейсы, error codes
│   ├── include/core/
│   │   ├── types.hpp           # UserId, ChatId, MessageId, TraceId, Timestamp
│   │   ├── error.hpp           # ErrorCode enum + Error class
│   │   ├── config.hpp          # Config структуры для всех модулей
│   │   ├── channel/
│   │   │   ├── ichannel.hpp    # IChannel интерфейс
│   │   │   ├── message.hpp     # IncomingMessage, OutgoingMessage
│   │   │   └── events.hpp      # MessageReceivedEvent, SendMessageCommand
│   │   ├── storage/
│   │   │   └── imemory_store.hpp  # IMemoryStore (задел под SQLite/pgvector)
│   │   └── llm/
│   │       └── illm_client.hpp    # ILLMClient, ITTSClient, IImageClient
│   └── src/error.cpp
│
├── telemetry/              # Логирование и метрики
│   ├── include/telemetry/
│   │   └── logger.hpp          # Logger singleton + SMLQ_LOG_* макросы
│   └── src/logger.cpp
│
├── net/                    # HTTP клиент (libcurl, задел)
│   ├── include/net/
│   │   └── http_client.hpp
│   └── src/stub.cpp
│
├── channel_tg/             # TDLib-реализация IChannel
│   ├── include/channel_tg/
│   │   └── tg_channel.hpp      # create_channel() factory
│   └── src/tg_channel.cpp      # TgChannel : public IChannel
│
├── storage/                # SQLite persistence (задел)
│   └── src/stub.cpp
│
├── llm/                    # llama.cpp, ComfyUI, TTS клиенты (задел)
│   └── src/stub.cpp
│
└── brain/                  # Оркестратор бизнес-логики
    ├── include/brain/
    │   └── orchestrator.hpp    # Orchestrator (подписки на события)
    └── src/orchestrator.cpp
```

### Принципы архитектуры

1. **Слоистая зависимость:**
   - `core` — не зависит ни от чего (кроме aw::tpl)
   - `telemetry` → `core`
   - `net` → `core`
   - `channel_tg` → `core` + `telemetry` + `aw::tobus` + `Td::TdStatic`
   - `brain` → `core` + `aw::tobus` + `aw::tpl`
   - `app` → `core` + `telemetry` + `channel_tg` + `brain`

2. **Инверсия зависимостей:**
   - `channel_tg` реализует `core::channel::IChannel`
   - Будущие реализации (Discord, Slack) также будут реализовывать `IChannel`
   - `brain` работает через `IChannel`, не зная о TDLib

3. **Заглушки для будущего:**
   - `net/http_client.hpp` — готов для libcurl RAII-обёртки
   - `storage/imemory_store.hpp` — интерфейс для SQLite → pgvector миграции
   - `llm/illm_client.hpp` — интерфейсы для llama.cpp, ComfyUI, Piper TTS

4. **События через tobus:**
   - `MessageReceivedEvent` — от Channel к Brain
   - `SendMessageCommand` — от Brain к Channel
   - Полная развязка через `aw::tobus::InProcessBus`

### Обновления

**CMakeLists.txt:**
- Зарегистрированы все 7 доменов через `aw_smlq_sfw__add_domain`
- Правильная цепочка зависимостей

**app/src/app.cpp:**
- Создаёт `InProcessBus`
- Создаёт `channel_tg` через factory
- Создаёт `brain::Orchestrator`
- Готов к async main и signal handling (следующая итерация)

### Тесты

Все 10 тестов проходят:
- ✅ core: types compile
- ✅ core: error codes have names
- ✅ telemetry: logger initializes
- ✅ net: http client stub compiles
- ✅ channel_tg: factory creates channel
- ✅ storage: stub compiles
- ✅ llm: stub compiles
- ✅ brain: orchestrator stub compiles
- ✅ InProcessBus publish, subscribe, and drain work
- ✅ app::run executes successfully

### Качество кода

- ✅ Clang 22/libc++ compilation
- ✅ All tests pass
- ✅ clang-format compliant (после исправлений)
- ✅ clang-tidy compliant (с NOLINT где обоснованно)

### Что готово для следующих фаз

1. **Alpha 1 (Task 06):**
   - Скелет Channel + Brain готов
   - Нужно добавить: auth loop, receive loop, filters, echo handler

2. **Alpha 2 (LLM):**
   - Интерфейсы `ILLMClient` готовы
   - `llm/` домен ждёт реализации через `net::HttpClient`

3. **Beta (Memory):**
   - `IMemoryStore` интерфейс готов
   - `storage/` домен ждёт SQLite + embeddings

4. **RC (Media):**
   - `ITTSClient`, `IImageClient` готовы
   - Attachment support в `IncomingMessage`/`OutgoingMessage` уже есть

## Итог

Рефакторинг завершён успешно. Архитектура стала:
- **Модульной** — 7 независимых доменов
- **Расширяемой** — новые каналы и сервисы через интерфейсы
- **Тестируемой** — заглушки позволяют тестировать без внешних зависимостей
- **Готовой к масштабированию** — чёткое разделение ответственности

Старая плоская структура `lib/channel/` заменена на правильную доменную модель.
