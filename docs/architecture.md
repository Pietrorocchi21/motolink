# Architettura Motolink Companion

## Stack proposto
- App mobile: React Native + TypeScript
- Backend: Node.js + Fastify, WebSocket
- DB: PostgreSQL
- Firmware: BLE GATT, protocollo binario

## Flussi
1. Pairing BLE
2. Streaming telemetria
3. Configurazione profili
4. OTA updates

## Sicurezza
- Auth JWT
- Crittografia BLE
