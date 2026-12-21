"""BLE-сканер для поиска регистратора."""

import argparse
import asyncio
import sys

from bleak import BleakScanner
from bleak.exc import BleakBluetoothNotAvailableError


async def scan_devices(scan_time: float) -> None:
    """Сканирует BLE-устройства и выводит имя, адрес и рекламируемые сервисы."""
    print(f"BLE scan started for {scan_time:.1f} seconds...")
    devices = await BleakScanner.discover(timeout=scan_time, return_adv=True)

    if not devices:
        print("No BLE devices found.")
        return

    for device, advertisement in devices.values():
        name = advertisement.local_name or device.name or "<unnamed>"
        print(f"\nName:    {name}")
        print(f"Address: {device.address}")
        print("Service UUIDs:")

        if advertisement.service_uuids:
            for service_uuid in advertisement.service_uuids:
                print(f"  {service_uuid}")
        else:
            print("  <none in advertisement>")


def parse_arguments(arguments: list[str] | None = None) -> argparse.Namespace:
    """Разбирает аргументы команды BLE-сканирования."""
    parser = argparse.ArgumentParser(description="Scan nearby BLE devices")
    parser.add_argument("--time", type=float, default=5.0)
    return parser.parse_args(arguments)


def main(arguments: list[str] | None = None) -> None:
    """Запускает BLE-сканирование."""
    if len(sys.argv) > 1 and sys.argv[1] == "connect":
        from registrator_tools.ble_connect import main as connect_main

        connect_main(sys.argv[2:])
        return

    try:
        asyncio.run(scan_devices(parse_arguments(arguments).time))
    except BleakBluetoothNotAvailableError as error:
        print("BLE adapter is not available to CoreBluetooth.")
        print("Check that Bluetooth is enabled and Terminal has Bluetooth permission.")
        print(f"Details: {error}")
