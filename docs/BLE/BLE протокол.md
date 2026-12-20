## 6. Спецификация на прикладной протокол поверх BLE

Для регистратора используется собственный прикладной протокол поверх BLE GATT.
BLE отвечает лишь за транспорт: соединение, характеристики, запись, чтение и
уведомления. Прикладной протокол задаёт правила, что именно программы отправляют друг другу и как понимают ответ.

## 6.1 Транспортный уровень BLE

На транспортном уровне протокол это логический полный дуплекс (full-duplex), 
но поверх физического полудуплекса радиоканала BLE. Работает протокол по приницпу запрос - ответ.

| Канал | Свойство GATT | Направление |
|---|---|---|
| `CHANNEL_TO_DEVICE`   | Write | мастер → устройство | 
| `CHANNEL_FROM_DEVICE` | Notify | устройство → мастер |

1. **Максимальный размер байт в одном пакете определяется настройкой MTU мастером.**
2. **Все многобайтные числовые поля передаются в порядке `little-endian`**


## 6.2 Структура кадра
Кадр протокола имеет фиксированный заголовок размером 4 байта и поле полезной нагрузки (payload) переменной длины. 
Максимальный общий размер кадра ограничен полезной нагрузкой BLE 
(ATT_MTU - 3 байта; при базовом ATT_MTU = 23 байта — не более 20 байт, что оставляет до 16 байт на поле payload).

| Поле | Размер | Формат / диапазон | Назначение |
|---|---:|---|---|
| `message_type`    | 1 бит   | `0 - COMMAND`, `1 - DATA` | Определяет тип сообщения, команда / данные. |
| `status`          | 4 бита  | Перечислены в табилце, доступно 16 разных стаутсов | --  |
| `flags`           | 3 бита  | Доступно 3 флага, функционал пока не определен | -- | 
| `request_id`      | 1 байт  | `0–255` | Номер запроса. Назначается смартфоном и возвращается в связанных ответах. |
| `operation_code`  | 1 байт  | `0–255` Произвольные операции | -- |
| `payload_length`  | 1 байт  | `0–255` байт | Размер поля `payload`. Значение не должно превышать максимальный размер полезной нагрузки BLE 20 байт. |
| `payload`         | 16 байт | Произвольные данные операции | Параметры команды, результат или часть длинного сообщения. |


#### Таблица статусов в ответах
| Код | Статус |
|---|---|
| `0x00` | `OK` |
| `0x01` | `UNSUPPORTED_OPERATION` |
| `0x02` | `INVALID_ARGUMENT` |
| `0x03` | `BUSY` |
| `0x04` | `NOT_READY` |
| `0x05` | `INTERNAL_ERROR` |

## 6.3 Передача длинных данных (в разработке)

Журнал и другие большие объёмы не помещаются в один кадр, поэтому передаются
потоком кадров `DATA` в рамках одного запроса. Отдельного поля номера пакета
в заголовке нет: позицию в потоке задаёт `offset` в начале payload.

### Операции

| Код | Имя | Канал | Тип | Payload |
|---|---|---|---|---|
| `0x10` | `LOG_READ_START` | `TO_DEVICE` | команда | `offset` (4 байта): с какого байта передавать |
| `0x10` | `LOG_READ_START` | `FROM_DEVICE` | данные | `total_size` (4 байта): общий размер журнала |
| `0x11` | `LOG_DATA` | `FROM_DEVICE` | данные | `offset` (4 байта) + данные |
| `0x12` | `LOG_ACK` | `TO_DEVICE` | команда | `offset` (4 байта): следующий ожидаемый байт |
| `0x13` | `LOG_END` | `FROM_DEVICE` | данные | `total_size` (4 байта) + `crc32` (4 байта) |
| `0x14` | `LOG_ABORT` | `TO_DEVICE` | команда | пусто |
| `0x01` | `SIGNATURE` | `TO / FROM_DEVICE` | команда | пусто |

Все числа в payload передаются в порядке `little-endian`. Все кадры одной
передачи используют один `request_id`, взятый из `LOG_READ_START`

### Порядок передачи

1. Мастер отправляет `LOG_READ_START` с `offset` (0 для новой выгрузки).
2. Устройство отвечает `LOG_READ_START` со статусом `OK` и `total_size`.
   Если занято, отвечает `BUSY`, и передача не начинается.
3. Устройство шлёт кадры `LOG_DATA`. В каждом `offset` равен номеру первого
   байта данных в этом кадре.
4. Мастер принимает данные по порядку и периодически шлёт `LOG_ACK`:
   «получил всё до этого `offset`».
5. После последнего куска устройство шлёт `LOG_END` с `total_size` и `crc32`.
6. Мастер сверяет размер и CRC32 всего журнала (от байта 0 до `total_size`)
   и подтверждает последним `LOG_ACK` с `offset = total_size`.
   Передача завершена.

```text
Мастер:      00 10 07 04 [00 00 00 00]        LOG_READ_START, offset=0
Устройство:  80 10 07 04 [00 00 10 00]        OK, total_size=1 МБ
Устройство:  80 11 07 xx [offset][данные]     LOG_DATA
Устройство:  80 11 07 xx [offset][данные]     LOG_DATA
Мастер:      00 12 07 04 [offset]             LOG_ACK
   ...
Устройство:  80 13 07 08 [total_size][crc32]  LOG_END
Мастер:      00 12 07 04 [total_size]         LOG_ACK (финальный)
```
### Размер кадра и окно

- Данных в одном `LOG_DATA`: `max_frame_size − 4 (заголовок) − 4 (offset)`.
- Ответа на каждый кадр нет: подтверждается весь принятый диапазон
  одним `LOG_ACK`.
- Мастер отправляет `LOG_ACK` каждые `N FRAME / 2` принятых байт,
  а также после `LOG_END`. период подтверждения настраивается и задается.

### Потери и порядок
- Если мастер получил кадр не по порядку, он отправляет `LOG_ACK`
  с ожидаемым `offset`. Устройство, получив `LOG_ACK` с `offset` меньше
  отправленного, продолжает передачу с этого места.
- Мастер принимает только кадр с `offset`, равным ожидаемому.
  Кадр с другим `offset` отбрасывается.

### Таймауты

| Кто | Условие | Действие |
|---|---|---|
| Устройство | нет `LOG_ACK` 1 с при исчерпанном окне | повторить с последнего подтверждённого `offset` |
| Устройство | 3 повтора без ответа | прекратить передачу, освободить состояние |
| Мастер | нет данных 2 с | повторить `LOG_ACK` с текущим `offset` |
| Мастер | 3 повтора без данных | `LOG_ABORT`, при неудаче разорвать соединение |

## 6.4 Начальный обмен 

После BLE-подключения и подписки на `CHANNEL_FROM_DEVICE` мастер первым
отправляет команду `SIGNATURE`. По ответу он решает, можно ли работать
с этим устройством.

### Порядок работы

1. Мастер подключается, согласует MTU, подписывается на уведомления.
2. Мастер отправляет `SIGNATURE` (без payload).
3. Устройство отвечает `SIGNATURE` с данными о себе.
4. Мастер проверяет версию протокола и размер кадра. Если всё
   совместимо, начинает работу. Если нет, разрывает соединение.

### Ответ устройства (payload)
| Поле | Размер | Назначение |
|---|---|---|
| `protocol_version` | 3 байта | MAJOR.MINOR.PATCH протокола |
| `max_frame_size`   | 2 байта | максимальный размер кадра (ATT_MTU − 3) |
| `firmware_version` | 3 байта | версия прошивки |
| `hardware_version` | 3 байта | версия платы |
| `reserv` | 5 байт | -- |

### 6.5 Отправка простых команд

Простая команда это один кадр от мастера и один кадр-ответ от устройства
с тем же `request_id`. Потоков и подтверждений нет.

| Код | Имя | Канал | Тип | Payload |
|---|---|---|---|---|
| `0x02` | `REBOOT` | `TO_DEVICE`   | команда | пусто |
| `0x02` | `REBOOT` | `FROM_DEVICE` | ответ   | пусто, результат выполнения в `status` |

Возможные статусы: `OK`, `NOT_READY` (не было `SIGNATURE`), `BUSY` (к примеру идёт выгрузка журнала).

#### Операция REBOOT

1. Мастер отправляет `REBOOT` (`payload_length = 0`).
2. Устройство проверяет кадр и состояние (порядок проверок см. ниже).
3. Устройство отправляет ответ со статусом `OK`.
4. Устройство ждёт ~300 мс, чтобы ответ ушёл по радио, затем перезагружается.
5. Мастер получает `OK`, затем разрыв соединения. Это штатное поведение:
   мастер не повторяет команду и переподключается через 2–3 с,
   после чего снова выполняет `SIGNATURE`.

#### Пример в байтах

Формат заголовка: `[метабайт][operation_code][request_id][payload_length]`

```text
Мастер → устройство (CHANNEL_TO_DEVICE), request_id = 5:
  00 02 05 00

Устройство → мастер (CHANNEL_FROM_DEVICE), OK:
  00 02 05 00
```

Кадры совпадают по байтам, различает их канал. Метабайт `0x00`:
тип COMMAND, status = OK (0), флаги 0.

## 6.6 Примеры общения между мастером и устройством

### Сценарий 1. Успешная отправка и выполнение команды

```mermaid
sequenceDiagram
    autonumber
    participant Host as Мастер
    participant Dev as Устройство

    Host->>Dev:  GET SIGNATURE 
    Dev-->>Host: SEND SIGNATURE, STATUS: OK
    Host->>Dev:  FRAME 1 — COMMAND
    Dev-->>Host: FRAME 2 — STATUS: OK
```


**FRAME 1 — команда мастера**

```text
Мастер → устройство (CHANNEL_TO_DEVICE):

00 02 05 00

00             // COMMAND, status = NONE, flags = 0
02             // operation_code: REBOOT
05             // request_id: 5
00             // payload_length: 0 байт
payload: []
```

**FRAME 2 — ответ устройства**

```text
Устройство → мастер (CHANNEL_FROM_DEVICE):

80 02 05 00

80             // DATA, status = OK, flags = 0
02             // operation_code: REBOOT
05             // request_id: 5, возвращен без изменения
00             // payload_length: 0 байт
payload: []
```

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
