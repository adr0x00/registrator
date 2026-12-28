"""Проверка приёма бинарного журнала без подключения к ESP32."""

import unittest
import zlib
from contextlib import redirect_stdout
from io import StringIO

from registrator_tools.ble_connect import JournalReceiver


class JournalTests(unittest.TestCase):
    def setUp(self) -> None:
        self.receiver = JournalReceiver()
        self.output = StringIO()
        self.enterContext(redirect_stdout(self.output))

    def transfer(self, data: bytes, skip_first: bool = False) -> int | None:
        """Передаёт фрагменты с общей CRC, как прошивка при MTU 23."""
        size = len(data).to_bytes(4, "little")
        self.receiver.process(bytes((0, 3, 2, 4)) + size)
        for start in range(0, len(data), 34):
            for offset in (start, start + 12, start + 24):
                if skip_first and not offset:
                    continue
                chunk = data[offset:min(offset + 12, start + 34)]
                header = bytes((0, 4, 2, 4 + len(chunk)))
                self.receiver.process(header + offset.to_bytes(4, "little") + chunk)
        crc = zlib.crc32(data).to_bytes(4, "little")
        return self.receiver.process(bytes((0, 6, 2, 8)) + size + crc)

    def test_empty(self) -> None:
        self.assertEqual(self.transfer(b""), 2)

    def test_archive(self) -> None:
        archive = bytearray()
        for event_id in range(1, 21):
            body = event_id.to_bytes(4, "little") + bytes([10]) + bytes(23) + bytes([6, 5])
            archive.extend(body + zlib.crc32(body).to_bytes(4, "little"))
        self.assertEqual(self.transfer(bytes(archive)), 2)
        self.assertEqual(self.receiver.data, archive)
        self.assertIn("id=20 SESSION_START", self.output.getvalue())
        self.assertIn("object=6 tool=5", self.output.getvalue())

    def test_bad_record_even_with_valid_archive_crc(self) -> None:
        self.assertIsNone(self.transfer(bytes(34)))
        self.assertIn("Invalid record CRC", self.output.getvalue())

    def test_missing_chunk(self) -> None:
        self.assertIsNone(self.transfer(bytes(34), skip_first=True))
        self.assertIn("Invalid offset", self.output.getvalue())

    def test_firmware_record(self) -> None:
        """Побайтовый эталон из теста журнала прошивки, включая объект и инструмент."""
        record = bytes.fromhex(
            "2a000000020000f89d2b6b2c010000d204c409e20400000001000000050979134ad8"
        )
        self.assertEqual(self.transfer(record), 2)
        self.assertIn("object=5 tool=9", self.output.getvalue())

    def test_identifier_corruption(self) -> None:
        """Изменение номера должно нарушать CRC записи даже с верной CRC архива."""
        body = bytes([1, 0, 0, 0, 10]) + bytes(23) + bytes([6, 5])
        record = bytearray(body + zlib.crc32(body).to_bytes(4, "little"))
        record[28] ^= 1
        self.assertIsNone(self.transfer(record))
        self.assertIn("Invalid record CRC", self.output.getvalue())
