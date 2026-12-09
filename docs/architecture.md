# Architettura MotoLink — stato verificato

**Ultima ispezione:** 9 dicembre 2026  
**Branch:** `master`

Questo documento descrive ciò che è effettivamente visibile nel repository, separandolo dall'architettura desiderata. Gli esiti di build e avvio sono registrati nel [HANDOFF](HANDOFF.md).

## 1. Struttura rilevata

```text
.
├── .codex/
├── api/
│   ├── routes/
│   │   └── features.js
│   ├── routes.md
│   ├── schema.sql
│   └── server.js
├── app/
│   ├── package.json
│   ├── android/
│   ├── ios/
│   └── src/
│       ├── App.tsx
│       ├── components/
│       ├── screens/
│       └── services/
├── docs/
├── firmware/
│   └── src/main.cpp
└── motolink/
    └── firmware/src/motocan.cpp
```

## 2. App mobile

- React Native 0.74.0, React 18.2.0 e TypeScript. `app/index.js` registra `MotoLink` tramite `AppRegistry`.
- React Navigation gestisce le quattro schede. AsyncStorage salva il profilo locale in `motolink:tier`.
- `app/src/demo/catalog.ts` descrive gli esempi locali e il filtro per profilo Demo.
- `app/src/gpx/` valida e riepiloga tracce e rotte GPX incollate in Naviga. Il calcolo della distanza rimane locale e rispetta i confini dei segmenti.
- `TelemetryCard` mostra due campioni di velocità nella Demo. Il colore cambia oltre 60 km/h.
- SetupWizard, FeatureManagerScreen, FeatureToggle e i servizi BLE, FeatureManager, Group, Navigation, Safety, Telemetry e Waveify rimangono stub. Non sono collegati alla shell.

## 3. API

- `api/server.js` crea un server Fastify e registra `GET /health`, verificato via HTTP su loopback con un test automatico.
- `api/routes/features.js` contiene risposte statiche per il catalogo e l’attivazione. Il server lascia tali route scollegate.
- `api/schema.sql` e `api/routes.md` esistono, ma non costituiscono da soli un backend completo.
- Il manifest e il lockfile sono in `api/`. I comandi sono `npm ci`, `npm test` e `npm start`.

## 4. Firmware

Sono presenti due linee distinte:
- `firmware/src/main.cpp`: setup/loop vuoti e include BLEDevice.h.
- `motolink/firmware/src/motocan.cpp`: implementazione parziale MotoCanClient con scansione BLE e copia di una struttura MotoData.

Il file motocan.cpp include `motolink/motocan.hpp`, ma quel percorso non compare nel tree ispezionato. Non risultano configurazione di build (es. PlatformIO/Arduino/ESP-IDF), test firmware o definizione completa del protocollo nel percorso osservato.

**Decisione architetturale aperta:** scegliere un solo percorso firmware canonico, definire target ESP32, toolchain, protocollo e test hardware.

## 5. Flusso logico desiderato (non ancora dimostrato end-to-end)

1. App avvia pairing e connessione al dispositivo.
2. Dispositivo comunica telemetria tramite protocollo documentato.
3. App valida e mostra i dati con stati di connessione espliciti.
4. API/backend, se necessario, gestisce account, sincronizzazione e servizi remoti.
5. Moduli opzionali sono abilitati in base a hardware, piano e configurazione.

Questo flusso è una direzione progettuale, non un'integrazione funzionante verificata.

## 6. Configurazione e sicurezza

- `.env.example` è un template: non contiene valori reali da usare in produzione.
- `.codex/config.toml` contiene configurazione di sviluppo e un placeholder per token; non inserirvi segreti.
- Prima di introdurre backend/cloud, definire autenticazione, autorizzazioni, storage sicuro, privacy e retention.
- Non assumere che Supabase, PostgreSQL, JWT o altri servizi siano già collegati: sono riferimenti/configurazioni preliminari.

## 7. Prossimi passi architetturali

1. Verificare installazione e avvio Android e iOS con la toolchain nativa.
2. Automatizzare i controlli in CI.
3. Definire protocollo BLE e firmware canonico, poi verificare pairing su hardware reale.
4. Implementare API e moduli remoti quando servono ai flussi effettivi.
