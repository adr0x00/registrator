## 6. Спецификация на прикладной протокол поверх BLE

Для регистратора используется собственный прикладной протокол поверх BLE GATT.
BLE отвечает за транспорт: соединение, характеристики, запись, чтение и
уведомления. Прикладной протокол отвечает за смысл сообщений, команды, ответы,
ошибки, идентификаторы и проверку целостности данных. Путь данных выглядит примерно следующим образом

После установления BLE-соединения всегда выполняется начальный обмен для
создания прикладной сессии:

```text
MASTER → SLAVE: COMMAND / SESSION_START, session_id = 0
SLAVE  → MASTER: RESPONSE / SESSION_START, status = ACCEPTED, session_id = N
```

Устройство назначает новый `session_id` и возвращает его мастеру. Все следующие
кадры в рамках этого BLE-подключения используют полученный `session_id`. При
разрыве BLE-соединения сессия завершается; при следующем подключении создается
новая сессия. Кадры до успешного ответа `SESSION_START` не обрабатываются как
рабочие команды.

Начальный кадр мастера:

```text
direction:      0x00        // MASTER → SLAVE
message_type:   0x00        // COMMAND
operation_code: SESSION_START
request_id:     1
session_id:     0
packet_id:      0
flags:          0x00
status:         0x08        // NONE
payload_length: 0
payload:        []
crc32:          0x........
```

Ответ устройства:

```text
direction:      0x01        // SLAVE → MASTER
message_type:   0x01        // RESPONSE
operation_code: SESSION_START
request_id:     1
session_id:     1
packet_id:      0
flags:          0x00
status:         0x07        // ACCEPTED
payload_length: 0
payload:        []
crc32:          0x........
```

```text
Смартфон (BLE GATT)
   │  
   ▼
RX-очередь команд
   │
   ▼
Обработчик команд приложения
   │
   ▼
TX-очередь ответов и уведомлений
   │ 
   ▼
BLE-транспорт → смартфон
```
### 6.1 Базовая структура сообщения

Все сообщения используют единый кадр. Направление передачи определяется полем
`direction`, поэтому для телефона и устройства не требуются разные форматы кадров.

| Поле | Размер | Формат / диапазон | Назначение |
|---|---:|---|---|
| `version` | 3 байта | `MAJOR.MINOR.PATCH`, по 1 байту на часть | Версия прикладного протокола. Разные несовместимые версии не обрабатываются. |
| `direction` | 1 байт | `0x00` — `MASTER → SLAVE`; `0x01` — `SLAVE → MASTER` | Направление передачи кадра. |
| `message_type` | 1 байт | `0x00` — `COMMAND`; `0x01` — `RESPONSE`; `0x02` — `DATA`; `0x03` — `ACK`; `0x04` — `EVENT` | Назначение сообщения. |
| `operation_code` | 1 байт | `0x00–0xFF` | Код операции: чтение, запись конфигурации, выгрузка журнала, самотестирование и т. п. |
| `request_id` | 2 байта | `0–65535` | Номер запроса. Назначается смартфоном и возвращается в связанных ответах. |
| `session_id` | 2 байта | `0–65535` | Номер текущей BLE-сессии. Для простых сообщений может быть равен `0`. |
| `packet_id` | 2 байта | `0–65535` | Номер части длинного сообщения. Для неделимого сообщения равен `0`. |
| `flags` | 1 байт | `0x00` — обычный пакет; `0x01` — `LAST_PACKET` (последний пакет); остальные биты зарезервированы | Дополнительные признаки сообщения. |
| `status` | 1 байт | `0x00` — `OK`; `0x01` — `INVALID_FORMAT`; `0x02` — `INVALID_PACKET`; `0x03` — `INVALID_ARGUMENT`; `0x04` — `NOT_AUTHORIZED`; `0x05` — `BUSY`; `0x06` — `INTERNAL_ERROR`; `0x07` — `ACCEPTED`; `0x08` — `NONE` | Результат выполнения. Для исходной команды используется `NONE`. |
| `payload_length` | 2 байта | `0–BLE_MAX_LEN` байт | Размер поля `payload`. Значение не должно превышать максимальный размер полезной нагрузки BLE. |
| `payload` | `0–BLE_MAX_LEN` байт | Произвольные данные операции | Параметры команды, результат или часть длинного сообщения. |
| `crc32` | 4 байта | `CRC-32/ISO-HDLC` | Проверка целостности всех полей кадра до `crc32`. |

Все многобайтные числовые поля передаются в порядке `little-endian`. Это
относится к `version`, `request_id`, `session_id`, `packet_id`,
`payload_length` и `crc32`.

`session_id` и `packet_id` не являются обязательными по смыслу для каждого
сообщения. Для коротких команд, ответов и событий они передаются нулевыми. При
передаче длинного результата `session_id` связывает пакеты с BLE-сессией, а
`packet_id` — с конкретной частью одной операции через общий `request_id`.

### 6.2 Идентификаторы

- `request_id` назначает смартфон. Регистратор возвращает его в ответе без
  изменения, чтобы приложение могло сопоставить ответ с командой. Для
  уведомлений, которые не являются ответом на запрос, используется значение `0`.
- `session_id` назначает устройство при установлении BLE-сессии. Он используется
  для сложных операций, которые должны быть однозначно связаны с конкретным
  подключением.
- `packet_id` назначает отправитель для частей длинного сообщения, например при
  выгрузке журнала или обновлении ПО. Нумерация начинается с `0` или `1` после
  отдельного утверждения формата.
Идентификаторы `session_id` и `packet_id` не являются обязательными
для каждого сообщения. Для короткой команды, простого ответа или уведомления
температуры/напряжения они не используются и заполняются нулевыми значениями.
Они становятся необходимыми, когда операция передает длинный пакет, разбитый на
несколько частей.

### 6.3 Очереди и обработка команд

- BLE callback не выполняет бизнес-операции, не читает Flash и не обрабатывает
  журнал напрямую.
- После базовой проверки сообщение помещается в RX-очередь.
- Основной цикл приложения или отдельный обработчик извлекает команды из очереди
  и выполняет их.
- Результат выполнения помещается в TX-очередь.
- BLE-транспорт передает ответы через notification или read-характеристику.
- Для каждой команды возвращается статус: успех, ошибка формата, нет авторизации,
  недопустимое значение, занято или внутренняя ошибка.

### 6.4 Длинные данные

Журнал и образ прошивки не передаются одним сообщением. Они разбиваются на
пакеты типа `DATA`, содержащие `request_id`, `packet_id`, размер данных,
полезную нагрузку, `flags` и CRC32. После успешного получения каждого пакета
смартфон отправляет подтверждающий кадр типа `ACK`. Устройство передает
следующий пакет только после получения соответствующего подтверждения или
повторяет текущий пакет после таймаута ограниченное число раз.

### 6.5 Задачи реализации протокола

- [x] Утвердить числовые значения `message_type` и статусов ошибок.
- [x] Утвердить размеры полей и порядок байт.
- [x] Утвердить алгоритм и область расчета CRC32: `CRC-32/ISO-HDLC`, расчет по
  всем полям кадра до `crc32`.

- [ ] Реализовать кодирование и декодирование сообщений.
- [ ] Реализовать RX- и TX-очереди.
- [ ] Реализовать обработчик команд приложения.
- [ ] Добавить защиту от переполнения очередей, поврежденных и дублированных
  сообщений.
- [ ] Добавить unit-тесты протокола.

### 6.6 Примеры общения между мастером и устройством

#### Сценарий 1. Успешная отправка и выполнение команды

```mermaid
sequenceDiagram
    autonumber
    participant Host as Мастер
    participant Dev as Устройство

    Host->>Dev: SESSION_START, session_id=0
    Dev-->>Host: SESSION_START, ACCEPTED, session_id=1
    Host->>Dev: FRAME 1 — команда
    Dev->>Dev: Проверка формата и CRC32
    Dev->>Dev: RX-очередь → выполнение WRITE_SETTINGS
    Dev-->>Host: FRAME 2 — ответ OK
```

**FRAME 1 — команда мастера**

```text
version:        0.1.10
direction:      0x00        // MASTER → SLAVE
message_type:   0x00        // COMMAND
operation_code: 0x02        // WRITE_SETTINGS
request_id:     12345
session_id:     1
packet_id:      0
flags:          0x00
status:         0x08        // NONE
payload_length: 2
payload:        [0x01, 0x02]
crc32:          0x........
```

**FRAME 2 — ответ устройства**

```text
version:        0.1.10
direction:      0x01        // SLAVE → MASTER
message_type:   0x01        // RESPONSE
operation_code: 0x02        // WRITE_SETTINGS
request_id:     12345
session_id:     1
packet_id:      0
flags:          0x00
status:         0x00        // OK
payload_length: 0
payload:        []
crc32:          0x........
```

Устройство проверяет формат и CRC32, помещает команду в RX-очередь и выполняет
её. Телефон сопоставляет ответ с исходной командой по `request_id = 12345`.

#### Сценарий 2. Ошибка передачи или проверки пакета

```mermaid
sequenceDiagram
    autonumber
    participant Host as Мастер
    participant Dev as Устройство

    Host->>Dev: SESSION_START, session_id=0
    Dev-->>Host: SESSION_START, ACCEPTED, session_id=1
    Host->>Dev: FRAME 1 — CRC32 повреждён
    Dev->>Dev: Проверка формата и CRC32
    alt Заголовок и request_id читаемы
        Dev-->>Host: FRAME 2 — INVALID_PACKET
    else Заголовок или request_id повреждены
        Note over Dev: Пакет отброшен без ответа
        Note over Host: Ожидание ответа до таймаута
    end
```

**FRAME 1 — команда с повреждённым CRC32**

```text
version:        0.1.10
direction:      0x00        // MASTER → SLAVE
message_type:   0x00        // COMMAND
operation_code: 0x02        // WRITE_CONFIGURATION
request_id:     23135
session_id:     1
packet_id:      0
flags:          0x00
status:         0x08        // NONE
payload_length: 2
payload:        [0x01, 0x02]
crc32:          0x........  // CRC32 не совпадает
```

Устройство не помещает пакет с неверным CRC32 в RX-очередь.

**FRAME 2 — ответ устройства, если заголовок и `request_id` читаемы**

```text
version:        0.1.10
direction:      0x01        // SLAVE → MASTER
message_type:   0x01        // RESPONSE
operation_code: 0x02        // WRITE_CONFIGURATION
request_id:     23135
session_id:     1
packet_id:      0
flags:          0x00
status:         0x02        // INVALID_PACKET
payload_length: 0
payload:        []
crc32:          0x........
```

Если заголовок или `request_id` невозможно прочитать, устройство отбрасывает
пакет без ответа. Мастер определяет потерю ответа по таймауту и решает, повторять
ли запрос.

#### Сценарий 3. Пакет принят, но команда завершилась ошибкой

```mermaid
sequenceDiagram
    autonumber
    participant Host as Мастер
    participant Dev as Устройство

    Host->>Dev: SESSION_START, session_id=0
    Dev-->>Host: SESSION_START, ACCEPTED, session_id=1
    Host->>Dev: FRAME 1 — команда с недопустимым параметром
    Dev->>Dev: Проверка формата и CRC32 — успешно
    Dev->>Dev: RX-очередь → проверка параметров
    Dev-->>Host: FRAME 2 — INVALID_ARGUMENT
```

**FRAME 1 — корректная команда с недопустимым параметром**

```text
version:        0.1.10
direction:      0x00        // MASTER → SLAVE
message_type:   0x00        // COMMAND
operation_code: 0x02        // WRITE_CONFIGURATION
request_id:     23136
session_id:     1
packet_id:      0
flags:          0x00
status:         0x08        // NONE
payload_length: 2
payload:        [0xFF, 0xFF]
crc32:          0x........
```

Пакет принят и помещён в RX-очередь, но обработчик команды отклоняет параметр.

**FRAME 2 — ответ устройства**

```text
version:        0.1.10
direction:      0x01        // SLAVE → MASTER
message_type:   0x01        // RESPONSE
operation_code: 0x02        // WRITE_CONFIGURATION
request_id:     23136
session_id:     1
packet_id:      0
flags:          0x00
status:         0x03        // INVALID_ARGUMENT
payload_length: 0
payload:        []
crc32:          0x........
```

Передача кадра прошла успешно, но операция завершилась ошибкой проверки
параметра на уровне приложения.

### 6.7 Пример передачи длинного сообщения

При выгрузке журнала все кадры одной операции имеют `request_id = 500` и
`session_id = 1`. Для каждой следующей части данных увеличивается `packet_id`.
Телефон подтверждает каждый пакет; у последней части установлен `LAST_PACKET`.

```mermaid
sequenceDiagram
    autonumber
    participant Host as Мастер
    participant Dev as Устройство

    Host->>Dev: SESSION_START, session_id=0
    Dev-->>Host: SESSION_START, ACCEPTED, session_id=1
    Host->>Dev: FRAME 1 — START_LOG_READ
    Dev->>Dev: Проверка команды и подготовка журнала
    Dev-->>Host: FRAME 2 — ACCEPTED
    Dev-->>Host: FRAME 3 — DATA, packet_id=0
    Host->>Dev: FRAME 4 — ACK, packet_id=0
    Dev-->>Host: FRAME 5 — DATA, packet_id=1
    Host->>Dev: FRAME 6 — ACK, packet_id=1
    Dev-->>Host: FRAME 7 — DATA, packet_id=2, LAST_PACKET
    Host->>Dev: FRAME 8 — ACK, packet_id=2
```

**FRAME 1 — команда начала выгрузки**

```text
version:        0.1.10
direction:      0x00        // MASTER → SLAVE
message_type:   0x00        // COMMAND
operation_code: 0x10        // START_LOG_READ
request_id:     500
session_id:     1
packet_id:      0
flags:          0x00
status:         0x08        // NONE
payload_length: 0
payload:        []
crc32:          0x........
```

**FRAME 2 — подтверждение принятия команды**

```text
version:        0.1.10
direction:      0x01        // SLAVE → MASTER
message_type:   0x01        // RESPONSE
operation_code: 0x10        // START_LOG_READ
request_id:     500
session_id:     1
packet_id:      0
flags:          0x00
status:         0x07        // ACCEPTED
payload_length: 0
payload:        []
crc32:          0x........
```

**FRAME 3 и FRAME 5 — части данных журнала**

```text
version:        0.1.10
direction:      0x01        // SLAVE → MASTER
message_type:   0x02        // DATA
operation_code: 0x11        // LOG_DATA
request_id:     500
session_id:     1
packet_id:      0 или 1
flags:          0x00
status:         0x08        // NONE
payload_length: 48
payload:        [часть данных журнала]
crc32:          0x........
```

**FRAME 4 и FRAME 6 — подтверждения пакетов данных**

```text
version:        0.1.10
direction:      0x00        // MASTER → SLAVE
message_type:   0x03        // ACK
operation_code: 0x11        // LOG_DATA
request_id:     500
session_id:     1
packet_id:      0 или 1
flags:          0x00
status:         0x00        // OK
payload_length: 0
payload:        []
crc32:          0x........
```

**FRAME 7 — последняя часть данных журнала**

```text
version:        0.1.10
direction:      0x01        // SLAVE → MASTER
message_type:   0x02        // DATA
operation_code: 0x11        // LOG_DATA
request_id:     500
session_id:     1
packet_id:      2
flags:          0x01        // LAST_PACKET
status:         0x08        // NONE
payload_length: 24
payload:        [последняя часть данных журнала]
crc32:          0x........
```

**FRAME 8 — подтверждение последнего пакета**

```text
version:        0.1.10
direction:      0x00        // MASTER → SLAVE
message_type:   0x03        // ACK
operation_code: 0x11        // LOG_DATA
request_id:     500
session_id:     1
packet_id:      2
flags:          0x00
status:         0x00        // OK
payload_length: 0
payload:        []
crc32:          0x........
```

Телефон собирает данные по `request_id`, `session_id` и `packet_id`, проверяет
CRC32 каждого кадра и завершает выгрузку после получения пакета с
`flags = LAST_PACKET` и его подтверждения.

Дополнительные вопросы по протоколу.
1. Решить что происходит при обрыве сообщений Disconect event
2. Решить что делать при событии TIMEOUT ответа

**Обрыв соединения** (disconnect): сессия умирает, всё состояние сбрасывается (активные передачи, блокировки Flash). Журнал не удалять до явного подтверждающего COMMIT/ERASE. При переподключении новая сессия, выгрузка стартует с start_offset последнего подтверждённого байта. Для OTA слот записи остаётся, образ валидируется целиком в конце.

**Таймаут ответа:** на стороне телефона таймаут зависит от операции (простая команда ~1–2 с, с Flash ~5 с), максимум 2–3 повтора с тем же request_id. Для неидемпотентных команд работает кэш ответа на устройстве. Устройство при выгрузке делает аналогично: повтор DATA после ~1 с, 3 попытки, затем abort передачи и событие об ошибке. Если и это не помогло, считаем соединение мёртвым.

Реализация и заголовок протокола должны уложится в 20 байт.
**Полезная нагрузка (Payload):** 20 байт (из 23 байт вычитаются 3 байта на заголовок ATT: 1 байт OpCode + 2 байта Handle характеристики). Именно столько байт за одну операцию Notify или Write передается без предварительного согласования MTU.

Убрать то что нужно согласовать один раз, версия протокола к примеру.

Начать реализацию с простых событий.