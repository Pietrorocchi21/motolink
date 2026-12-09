# Architettura MotoLink — stato verificato

**Ultima ispezione:** 9 dicembre 2026  
**Branch:** `master`

Questo documento descrive ciò che è effettivamente visibile nel repository, separandolo dall'architettura desiderata. Non è stata eseguita una build.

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

- Manifest in `app/package.json`.
- React 18.2.0, React Native 0.74.0 e `react-native-ble-plx` dichiarati.
- Entry point `app/src/App.tsx` importa React Navigation e mostra Dashboard.
- Le schermate Dashboard, FeatureManagerScreen e SetupWizard restituiscono attualmente placeholder.
- FeatureToggle e TelemetryCard sono placeholder; TelemetryCard usa un elemento HTML `div`, da correggere per React Native.
- I servizi BLE, FeatureManager, Group, Navigation, Safety, Telemetry e Waveify contengono solo metodi vuoti o valori fissi.

**Gap da risolvere:** `@react-navigation/native` è importato ma non compare tra le dipendenze dichiarate; verificare anche entry point nativo, cartelle Android/iOS e dipendenze peer. Il manifest app non dichiara script test, lint o build web.

## 3. API

- `api/server.js` crea un server Fastify e registra `GET /health`.
- `api/routes/features.js` espone catalogo vuoto e route di attivazione/disattivazione con risposte statiche.
- `api/schema.sql` e `api/routes.md` esistono, ma non costituiscono da soli un backend completo.
- Non è presente un `package.json` per root/API nel tree ispezionato; non sono dichiarati script o dipendenze installabili per il server.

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

1. Definire app mobile canonica e renderla avviabile su Android.
2. Sistemare manifest, dipendenze, entry point e componenti React Native.
3. Implementare una prima UI navigabile e modalità Demo esplicita.
4. Aggiungere test app e CI.
5. Definire protocollo BLE e firmware canonico; verificare pairing su hardware reale.
6. Solo dopo, implementare API e moduli remoti necessari.
