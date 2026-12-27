"""Подключение к BLE-регистратору и вывод GATT-структуры."""

import argparse
import asyncio
from datetime import datetime
import struct
import time
import zlib
from zoneinfo import ZoneInfo

from bleak import BleakClient, BleakScanner
from bleak.exc import BleakError


DEFAULT_ADDRESS = "2AD5EDBC-3CB9-DBD5-4EBD-741601F354C0"
CHANNEL_FROM_DEVICE_UUID = "8f9b0101-4019-4554-892a-3c3aff338e1c"
CHANNEL_TO_DEVICE_UUID = "8f9b0100-4019-4554-892a-3c3aff338e1c"
TIME_SYNC_CHARACTERISTIC_UUID = "8f9b0006-4019-4554-892a-3c3aff338e1c"

RECORD = struct.Struct("<IBHIIHHIBB3sBBI")

EVENT_NAMES = {
    1: "WORK_START", 2: "WORK_END", 3: "POWER_OFF", 4: "POWER_ON",
    5: "CASE_OPEN", 6: "OVERLOAD", 7: "LOW_BATTERY", 10: "SESSION_START",
    11: "SESSION_END", 12: "SETTINGS_CHANGED", 13: "CLEARED", 15: "MICROCYCLES",
}
DISPLAY_TIMEZONE = ZoneInfo("Europe/Moscow")


async def send_journal_read(client: BleakClient, request_id: int = 2, offset: int = 0) -> None:
    """Запрашивает передачу журнала с указанного смещения."""
    frame = bytes((
        0x00,
        0x02,
        request_id,
        0x04,
        *offset.to_bytes(4, byteorder="little"),
    ))
    await client.write_gatt_char(CHANNEL_TO_DEVICE_UUID, frame, response=True)
    payload = " ".join(f"{byte:02X}" for byte in frame)
    print(f"[BLE TX] {payload}")


async def send_clear(client: BleakClient, request_id: int = 3) -> None:
    """Запрашивает очистку журнала через прикладной BLE-протокол."""
    frame = bytes((0x00, 0x12, request_id, 0x00))
    await client.write_gatt_char(CHANNEL_TO_DEVICE_UUID, frame, response=True)
    print(f"[BLE TX] {' '.join(f'{byte:02X}' for byte in frame)}")


async def send_time_sync(client: BleakClient, unix_time: int | None = None) -> None:
    """Передаёт текущее UNIX-время через публичную характеристику синхронизации."""
    timestamp = int(time.time()) if unix_time is None else unix_time
    payload = timestamp.to_bytes(4, byteorder="little", signed=False)
    await client.write_gatt_char(TIME_SYNC_CHARACTERISTIC_UUID, payload, response=True)
    print(f"[BLE TX] sync_time UNIX={timestamp}")


class JournalReceiver:
    """Собирает JOURNAL_DATA и проверяет JOURNAL_END."""

    def __init__(self) -> None:
        self.reset()
        self.graph_requested = False

    def reset(self) -> None:
        """Очищает состояние текущей передачи журнала."""
        self.request_id: int | None = None
        self.total_size: int | None = None
        self.received = 0
        self.data = bytearray()

    def show_record(self, offset: int) -> bool:
        """Проверяет и выводит одну собранную запись Flash."""
        record = self.data[offset:offset + RECORD.size]
        event_id, code, flags, utc, duration, rms, peak, energy, major, minor, extra, object_id, tool_id, crc = RECORD.unpack(record)
        if zlib.crc32(record[:-4]) != crc:
            print(f"[JOURNAL] Invalid record CRC at offset {offset}")
            return False
        print(
            f"[JOURNAL] id={event_id} {EVENT_NAMES.get(code, 'UNKNOWN')} (0x{code:02X}) "
            f"UTC={utc} duration={duration}s RMS={rms / 100:.2f}A peak={peak / 100:.2f}A "
            f"energy={energy}Wh flags=0x{flags:04X} version={major}.{minor} extra={extra.hex()} "
            f"object={object_id} tool={tool_id}"
        )
        return True

    def plot_graph(self) -> None:
        """Строит график RMS-тока по времени и сохраняет его в PNG."""
        try:
            import matplotlib.pyplot as pyplot
            import matplotlib.dates as dates
        except ImportError:
            print("[GRAPH] Для построения графика установите matplotlib.")
            return

        records: list[tuple[datetime, float, int]] = []
        for offset in range(0, len(self.data), RECORD.size):
            record = self.data[offset:offset + RECORD.size]
            if len(record) != RECORD.size or zlib.crc32(record[:-4]) != RECORD.unpack(record)[-1]:
                continue
            _, event_code, _, unix_time, _, rms_ca, _, _, _, _, _, _, _, _ = RECORD.unpack(record)
            if unix_time:
                records.append((
                    datetime.fromtimestamp(unix_time, DISPLAY_TIMEZONE),
                    rms_ca / 100.0,
                    event_code,
                ))

        microcycles = [point for point in records if point[2] == 15]
        points = microcycles or records

        if not points:
            print("[GRAPH] В журнале нет записей с корректным временем и RMS-током.")
            return

        times = [point[0] for point in points]
        currents = [point[1] for point in points]
        figure, axis = pyplot.subplots(figsize=(12, 6))
        axis.plot(times, currents, linewidth=1.0)
        axis.set_title("Потребление тока по микроциклам")
        axis.set_xlabel("Время, Москва (UTC+3)")
        axis.set_ylabel("Ток RMS, А")
        axis.grid(True, alpha=0.3)
        axis.xaxis.set_major_formatter(dates.DateFormatter("%d.%m %H:%M", tz=DISPLAY_TIMEZONE))

        starts = [point for point in records if point[2] == 1]
        ends = [point for point in records if point[2] == 2]
        if starts:
            axis.scatter(
                [point[0] for point in starts], [point[1] for point in starts],
                color="green", marker="^", s=55, label="Начало работы", zorder=3,
            )
        if ends:
            axis.scatter(
                [point[0] for point in ends], [point[1] for point in ends],
                color="red", marker="v", s=55, label="Конец работы", zorder=3,
            )
        if starts or ends:
            axis.legend()
        figure.autofmt_xdate()
        figure.tight_layout()
        output_file = "journal_current_graph.png"
        figure.savefig(output_file, dpi=150)
        print(f"[GRAPH] Период: {times[0].isoformat()} — {times[-1].isoformat()}")
        source = "MICROCYCLES" if microcycles else "архивные события"
        print(f"[GRAPH] Точек: {len(points)}, источник: {source}, файл: {output_file}")
        pyplot.show()

    def process(self, frame: bytes) -> int | None:
        """Обрабатывает кадр журнала и возвращает request_id для JOURNAL_DONE."""
        if len(frame) < 4:
            return None

        operation_code = frame[1]
        request_id = frame[2]
        payload_length = frame[3]
        payload = frame[4:]

        if len(payload) != payload_length:
            print("[JOURNAL] Invalid payload length.")
            return None

        if operation_code == 0x08:
            status = frame[0] & 0x0F
            reason = {2: "INVALID_ARGUMENT", 3: "BUSY", 5: "INTERNAL_ERROR"}.get(status, status)
            print(f"[JOURNAL] Request {request_id} failed: {reason}")
            if request_id == self.request_id and status != 3:
                self.reset()
            return None

        if operation_code == 0x11 and payload_length == 0:
            status = frame[0] & 0x0F
            names = {0: "OK", 1: "UNSUPPORTED", 2: "INVALID_ARGUMENT", 3: "BUSY",
                     4: "NOT_READY", 5: "INTERNAL_ERROR"}
            print(f"[COMMAND] request={request_id} status={names.get(status, status)}")
            return None

        if operation_code == 0x03 and payload_length == 4:
            self.reset()
            size = int.from_bytes(payload, "little")
            if size % RECORD.size:
                print(f"[JOURNAL] Invalid archive size: {size}")
                return None
            self.request_id = request_id
            self.total_size = size
            print(f"[JOURNAL] Size: {size} bytes, records={size // RECORD.size}")
            return None

        if request_id != self.request_id or self.total_size is None:
            return None

        if operation_code == 0x04 and payload_length > 4:
            offset = int.from_bytes(payload[:4], "little")
            chunk = payload[4:]
            end = offset + len(chunk)
            if offset != self.received or end > self.total_size:
                print(f"[JOURNAL] Invalid offset {offset}, expected {self.received}.")
                self.reset()
                return None
            self.data.extend(chunk)
            self.received = end
            if end // RECORD.size > offset // RECORD.size:
                if not self.show_record(offset // RECORD.size * RECORD.size):
                    self.reset()
            return None

        if operation_code == 0x06 and payload_length == 8 and self.total_size is not None:
            received_size = int.from_bytes(payload[:4], "little")
            received_crc = int.from_bytes(payload[4:8], "little")
            calculated_crc = zlib.crc32(self.data) & 0xFFFFFFFF
            valid = received_size == self.total_size == self.received and received_crc == calculated_crc
            print(
                f"[JOURNAL] End: size={received_size}, "
                f"CRC received=0x{received_crc:08X}, calculated=0x{calculated_crc:08X}"
            )

            if valid:
                print("[JOURNAL] Transfer verified successfully.")
                self.request_id = None
                return request_id

            print("[JOURNAL] Transfer verification failed.")

        return None


def notification_handler(sender: object, data: bytearray) -> None:
    """Печатает входящий BLE-кадр в шестнадцатеричном виде."""
    payload = " ".join(f"{byte:02X}" for byte in data)
    characteristic_uuid = getattr(sender, "uuid", str(sender))
    print(f"\n[BLE RX] characteristic={characteristic_uuid}: {payload}")
    print("ble> ", end="", flush=True)


async def console_loop(
    client: BleakClient,
    notification_queue: asyncio.Queue[bytes],
    receiver: JournalReceiver,
) -> None:
    """Принимает команды пользователя и отправляет их устройству."""
    print("Commands: signature, read, graph, clear, sync, help, quit")

    while client.is_connected:
        try:
            command = (await asyncio.to_thread(input, "ble> ")).strip().lower()
        except EOFError:
            return

        if command == "signature":
            frame = bytes((0x00, 0x01, 0x01, 0x00))
            await client.write_gatt_char(CHANNEL_TO_DEVICE_UUID, frame, response=True)
            print("[BLE TX] 00 01 01 00")
        elif command == "read":
            await send_journal_read(client)
        elif command == "graph":
            receiver.graph_requested = True
            await send_journal_read(client, request_id=4)
        elif command == "clear":
            await send_clear(client)
        elif command == "sync":
            await send_time_sync(client)
        elif command == "help":
            print("Commands: signature, read, graph, clear, sync, help, quit")
        elif command in {"quit", "exit"}:
            return
        elif command:
            print(f"Unknown command: {command}. Type 'help'.")


async def process_notifications(
    client: BleakClient,
    notification_queue: asyncio.Queue[bytes],
    receiver: JournalReceiver,
) -> None:
    """Обрабатывает уведомления и подтверждает проверенный JOURNAL_END."""
    while client.is_connected:
        frame = await notification_queue.get()
        request_id = receiver.process(frame)
        if request_id is not None:
            done_frame = bytes((0x00, 0x09, request_id, 0x00))
            await client.write_gatt_char(CHANNEL_TO_DEVICE_UUID, done_frame, response=True)
            print("[BLE TX] 00 09 " + f"{request_id:02X} 00")
            if receiver.graph_requested:
                receiver.plot_graph()
                receiver.graph_requested = False


async def connect_device(address: str) -> None:
    """Подключается к устройству и печатает его сервисы и характеристики."""
    print(f"Connecting to {address}...")

    device = await BleakScanner.find_device_by_address(address, timeout=15.0)
    if device is None:
        raise TimeoutError(f"BLE device was not found during scan: {address}")
    print(f"BLE device found: {device.name or '<unnamed>'}")

    # На macOS передаём BLEDevice, чтобы Bleak не запускал внутренний повторный scan.
    async with BleakClient(device, timeout=30.0) as client:
        print(f"Connected: {client.is_connected}")
        for service in client.services:
            print(f"\nService: {service.uuid}")
            for characteristic in service.characteristics:
                properties = ", ".join(characteristic.properties)
                print(f"  Characteristic: {characteristic.uuid}")
                print(f"    Properties: {properties}")

        notification_queue: asyncio.Queue[bytes] = asyncio.Queue()
        receiver = JournalReceiver()

        def handle_notification(sender: object, data: bytearray) -> None:
            if len(data) < 2 or data[1] != 0x04:
                notification_handler(sender, data)
            notification_queue.put_nowait(bytes(data))

        await client.start_notify(CHANNEL_FROM_DEVICE_UUID, handle_notification)
        print("Notifications enabled. Press Ctrl+C to disconnect.")

        notification_task = asyncio.create_task(
            process_notifications(client, notification_queue, receiver)
        )
        try:
            await console_loop(client, notification_queue, receiver)
        except asyncio.CancelledError:
            pass
        finally:
            notification_task.cancel()
            await asyncio.gather(notification_task, return_exceptions=True)
            await client.stop_notify(CHANNEL_FROM_DEVICE_UUID)

    print("Disconnected.")


def parse_arguments(arguments: list[str] | None = None) -> argparse.Namespace:
    """Разбирает аргумент BLE-адреса."""
    parser = argparse.ArgumentParser(description="Connect to a BLE device")
    parser.add_argument("address", nargs="?", default=DEFAULT_ADDRESS)
    return parser.parse_args(arguments)


def main(arguments: list[str] | None = None) -> None:
    """Запускает подключение к BLE-устройству."""
    try:
        asyncio.run(connect_device(parse_arguments(arguments).address))
    except (BleakError, TimeoutError) as error:
        print(f"BLE connection failed: {type(error).__name__}: {error!r}")
