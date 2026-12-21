# Protocollo Comunicazione Motolink

## Banco BLE OMNIRIQ OS

La [tabella GATT](../firmware/os/src/ble.cpp) registra quattro attributi
(servizio primario, dichiarazione, valore IMU e descrittore CCCD).
Gli [UUID](../firmware/os/include/motolink/ble.hpp) sono riportati come byte
nell'ordine degli array ESP-IDF. Il commento con soli zeri è un segnaposto.
L'advertising non include esplicitamente l'UUID del servizio. Per il banco
verificare i servizi scoperti dopo la connessione.

| Elemento | Byte UUID o tipo | Uso |
|---|---|---|
| Servizio | `4D 4F 54 4F 4C 49 4E 4B 00 00 00 00 00 00 00 00` | Servizio primario |
| IMU | `49 4D 55 00 00 00 00 00 00 00 00 00 00 00 00 02` | Notifica dal firmware al client |
| CCCD | `0x2902` | Il client legge o scrive la sottoscrizione IMU (`01 00` attiva, `00 00` disattiva) |
| NAV | `4E 41 56 00 00 00 00 00 00 00 00 00 00 00 00 01` | Solo dichiarata come notifica, assente dalla tabella |

IMU invia 18 byte little-endian senza intestazione o CRC aggiunti.
Al timestamp in ms (uint32) seguono sette int16 per accelerazione XYZ
(mg), velocità angolare XYZ (mdps) e temperatura (centesimi di °C).
L'accettazione locale da GATT non dimostra la ricezione sul telefono.

### Limite della navigazione BLE

`notify_nav` non trasmette e manca una sottoscrizione NAV operativa.
`NavPayload` descrive tempo, coordinate E7, velocità in decimi di km/h,
qualità del fix e satelliti. Non definisce una svolta o una distanza.
Anche CMD, CFG e INFO sono assenti dalla tabella. L'import GPX locale
richiesto via USB è separato da BLE.

Nel [servizio BLE mobile](../app/src/services/BleService.ts) e nel
[servizio di navigazione](../app/src/services/NavigationService.ts)
(controllati anche a `585f681`) mancano scoperta, mappatura UUID e
scambio di istruzioni. Prima di un test tra app e firmware occorre
concordare chi produce le indicazioni, la direzione e il formato del messaggio.

## Mock storico

Le sezioni seguenti descrivono il vecchio simulatore. Non usarle per
identificare il servizio o decodificare le notifiche del banco.

### BLE GATT Services
- Service UUID: 0x2A56
- Characteristic telemetria: notify
- Characteristic commands: write

### Formato pacchetto
- Header 2 bytes: length
- Type 1 byte
- Payload variabile
- CRC 2 bytes

### Messaggi
- 0x01 RPM
- 0x02 Speed
- 0x03 Temp
- 0x10 Config
