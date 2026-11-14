# Telemetria dettagliata

## Messaggi in arrivo
0x01 RPM: uint16 rpm
0x02 Speed: uint16 kmh
0x03 Temp: int16 celsius
0x04 Battery: uint8 percent
0x05 GPS: lat int32, lon int32

## Messaggi in uscita
0x10 Set profile: uint8 id
0x11 Request config
0x12 Start logging
