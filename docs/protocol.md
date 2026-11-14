# Protocollo Comunicazione Motolink

## BLE GATT Services
- Service UUID: 0x2A56
- Characteristic telemetria: notify
- Characteristic commands: write

## Formato pacchetto
- Header 2 bytes: length
- Type 1 byte
- Payload variabile
- CRC 2 bytes

## Messaggi
- 0x01 RPM
- 0x02 Speed
- 0x03 Temp
- 0x10 Config
