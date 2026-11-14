# Architettura Motolink v1.1

[App Mobile] <--BLE--> [MotoLink Firmware]
     |                      |
     v                      v
[WebSocket API]        [Sensori moto/ECU]
     |                      |
     v                      v
[Backend Node/Fastify] [Black box locale]
     |
     v
[PostgreSQL + Cloud Storage]

Moduli:
- Navigazione offline GPX
- Telemetria real-time
- Gruppi mesh comunicazione
- Sicurezza antifurto/cadute
- Waveify streaming
- Action Cam control
- Setup wizard feature gating
