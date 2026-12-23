"""Подключение к BLE-регистратору и вывод GATT-структуры."""

import argparse
import asyncio
import struct
import zlib

from bleak import BleakClient
from bleak.exc import BleakError


DEFAULT_ADDRESS = "2AD5EDBC-3CB9-DBD5-4EBD-741601F354C0"
CHANNEL_FROM_DEVICE_UUID = "8f9b0101-4019-4554-892a-3c3aff338e1c"
CHANNEL_TO_DEVICE_UUID = "8f9b0100-4019-4554-892a-3c3aff338e1c"
RECORD = struct.Struct("<IBHIIHHIBB3sI")
EVENT_NAMES = {
    1: "WORK_START", 2: "WORK_END", 3: "POWER_OFF", 4: "POWER_ON",
    5: "CASE_OPEN", 6: "OVERLOAD", 7: "LOW_BATTERY", 10: "SESSION_START",
    11: "SESSION_END", 12: "SETTINGS_CHANGED", 13: "CLEARED", 15: "MICROCYCLES",
}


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


class JournalReceiver:
    """Собирает JOURNAL_DATA и проверяет JOURNAL_END."""

    def __init__(self) -> None:
        self.reset()

    def reset(self) -> None:
        """Очищает состояние текущей передачи журнала."""
        self.request_id: int | None = None
        self.total_size: int | None = None
        self.received = 0
        self.data = bytearray()

    def show_record(self, offset: int) -> bool:
        """Проверяет и выводит одну собранную запись Flash."""
        record = self.data[offset:offset + RECORD.size]
        event_id, code, flags, utc, duration, rms, peak, energy, major, minor, extra, crc = RECORD.unpack(record)
        if zlib.crc32(record[:-4]) != crc:
            print(f"[JOURNAL] Invalid record CRC at offset {offset}")
            return False
        print(
            f"[JOURNAL] id={event_id} {EVENT_NAMES.get(code, 'UNKNOWN')} (0x{code:02X}) "
            f"UTC={utc} duration={duration}s RMS={rms / 100:.2f}A peak={peak / 100:.2f}A "
            f"energy={energy}Wh flags=0x{flags:04X} version={major}.{minor} extra={extra.hex()}"
        )
        return True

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


async def console_loop(client: BleakClient, notification_queue: asyncio.Queue[bytes]) -> None:
    """Принимает команды пользователя и отправляет их устройству."""
    print("Commands: signature, read, help, quit")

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
        elif command == "help":
            print("Commands: signature, read, help, quit")
        elif command in {"quit", "exit"}:
            return
        elif command:
            print(f"Unknown command: {command}. Type 'help'.")


async def process_notifications(
    client: BleakClient,
    notification_queue: asyncio.Queue[bytes],
) -> None:
    """Обрабатывает уведомления и подтверждает проверенный JOURNAL_END."""
    receiver = JournalReceiver()

    while client.is_connected:
        frame = await notification_queue.get()
        request_id = receiver.process(frame)
        if request_id is not None:
            done_frame = bytes((0x00, 0x09, request_id, 0x00))
            await client.write_gatt_char(CHANNEL_TO_DEVICE_UUID, done_frame, response=True)
            print("[BLE TX] 00 09 " + f"{request_id:02X} 00")


async def connect_device(address: str) -> None:
    """Подключается к устройству и печатает его сервисы и характеристики."""
    print(f"Connecting to {address}...")

    async with BleakClient(address) as client:
        print(f"Connected: {client.is_connected}")
        for service in client.services:
            print(f"\nService: {service.uuid}")
            for characteristic in service.characteristics:
                properties = ", ".join(characteristic.properties)
                print(f"  Characteristic: {characteristic.uuid}")
                print(f"    Properties: {properties}")

        notification_queue: asyncio.Queue[bytes] = asyncio.Queue()

        def handle_notification(sender: object, data: bytearray) -> None:
            if len(data) < 2 or data[1] != 0x04:
                notification_handler(sender, data)
            notification_queue.put_nowait(bytes(data))

        await client.start_notify(CHANNEL_FROM_DEVICE_UUID, handle_notification)
        print("Notifications enabled. Press Ctrl+C to disconnect.")

        notification_task = asyncio.create_task(
            process_notifications(client, notification_queue)
        )
        try:
            await console_loop(client, notification_queue)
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
    except BleakError as error:
        print(f"BLE connection failed: {error}")
