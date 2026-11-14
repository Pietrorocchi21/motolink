# MOTOLINK — Istruzioni per Codex

## Panoramica
MOTOLINK è un ecosistema moto connesso composto da:
- **Core/Advanced**: Hardware ESP32 (CAN bus, GPS, IMU, BLE)
- **Companion App**: React Native (iOS/Android) per pilota
- **API Backend**: Node.js/Fastify per feature flags, telemetria, gruppi
- **Firmware**: C++17 (PlatformIO, target ESP32-S3)

## Stack Tecnologico

| Componente | Tech Stack | Build/Run |
|------------|------------|-----------|
| API | Node.js 20, Fastify, TypeScript | cd api && npm run dev (porta 3000) |
| App | React Native 0.74, TypeScript, react-native-ble-plx | cd app && npm start (Metro) |
| Firmware | C++17, PlatformIO, ESP-IDF, ESP32-S3 | cd firmware && pio run -e esp32s3 |

## Comandi Utili

`ash
# API Backend
cd api
npm install           # Installa dipendenze
npm run dev           # Avvia server sviluppo (http://localhost:3000)
npm run build         # Build TypeScript
npm test              # Test (se configurati)

# Companion App
cd app
npm install
npm start             # Metro bundler
npm run android       # Build + run Android (richiede device/emulatore)
npm run ios           # Build + run iOS (richiede macOS + Xcode)

# Firmware
cd firmware
pio run -e esp32s3    # Compila per ESP32-S3
pio run -e esp32s3 -t upload  # Flash su device connesso
pio device monitor    # Serial monitor
`

## Convenzioni Progetto

### Git & Branch
- **Main branch**: main (protection: required PR review + CI pass)
- **Feature branch**: eat/<short-description> (es. eat/ble-pairing)
- **Fix branch**: ix/<short-description> (es. ix/telemetry-crash)
- **Chore branch**: chore/<short-description> (es. chore/update-deps)

### Commit Messages (Conventional Commits)
`
feat(api): add feature flags endpoint
fix(app): resolve BLE reconnection race condition
docs(firmware): update CAN protocol documentation
chore(deps): update fastify to v4.28
`

### Pull Requests
- Titolo: [SCOPE] Breve descrizione (es. [api] Add /features/catalog endpoint)
- Descrizione: Cosa + Perché + Come testare
- Richiesti: Almeno 1 review + CI verde
- Squash merge su main

## Struttura Cartelle Chiave

`
motolink/
├── api/                    # Backend Fastify
│   ├── src/
│   │   ├── routes/         # Route handlers
│   │   ├── plugins/        # Fastify plugins (auth, db, etc.)
│   │   └── services/       # Business logic
│   ├── package.json
│   └── tsconfig.json
├── app/                    # React Native App
│   ├── src/
│   │   ├── components/     # UI riutilizzabili
│   │   ├── screens/        # Schermate principali
│   │   ├── services/       # BLE, API, Storage, Navigation
│   │   ├── hooks/          # Custom hooks
│   │   └── utils/          # Helpers
│   ├── package.json
│   └── tsconfig.json
├── firmware/               # C++ ESP32
│   ├── src/                # Codice sorgente
│   ├── lib/                # Librerie PlatformIO
│   ├── platformio.ini      # Config build
│   └── board.json          # Definizione board custom (se serve)
├── docs/                   # Documentazione tecnica
│   ├── architecture.md
│   ├── protocol.md         # Protocollo CAN/BLE
│   ├── data_model.md
│   └── ...
├── .codex/config.toml      # Config Codex Cloud (questo repo)
├── AGENTS.md               # Questo file
├── .env.example            # Template variabili d'ambiente
└── README.md
`

## Variabili d'Ambiente (da Secret Manager Cloud)

| Variabile | Descrizione | Esempio |
|-----------|-------------|---------|
| DATABASE_URL | PostgreSQL connection string | postgresql://user:pass@host:5432/db |
| JWT_SECRET | Firma token auth | super-secret-key-32-chars-min |
| SUPABASE_URL | Se usi Supabase | https://xxx.supabase.co |
| SUPABASE_ANON_KEY | Chiave pubblica Supabase | yJ... |
| BLE_SIMULATOR | 	rue per mock BLE in CI | 	rue / alse |

> **MAI** committare .env reale. Usa .env.example come template.

## Tool Preferiti

- **Editor locale**: VS Code + estensioni (ESLint, Prettier, PlatformIO, Thunder Client)
- **Editor Cloud**: Codex Cloud (browser/mobile)
- **Debug API**: console.log + Fastify logger + Postman/Thunder Client
- **Debug App**: React Native Debugger / Flipper / console.log in Metro
- **Debug Firmware**: pio device monitor + JTAG (se disponibile)
- **Database**: Supabase Dashboard / pgAdmin / psql
- **BLE Testing**: nRF Connect (mobile) + BLE simulator in CI

## Cosa NON Fare

- ❌ Non committare file .env, *.log, 
ode_modules/, .dart_tool/, uild/, 	arget/, *.pem, *.key
- ❌ Non pushare chiavi Supabase, JWT secret, API keys reali
- ❌ Non modificare platformio.ini senza testare build su hardware reale
- ❌ Non fare force-push su main (protetto)
- ❌ Non disabilitare ESLint/Prettier/TypeScript strict mode
- ❌ Non aggiungere dipendenze native (C++/Rust) senza aggiornare CI

## Testing

`ash
# API
cd api && npm test

# App (unit + integration)
cd app && npm test

# Firmware (native tests su target)
cd firmware && pio test -e esp32s3
`

## CI/CD (GitHub Actions - da configurare)

Workflow suggeriti:
- ci.yml: lint + typecheck + test su PR
- uild-android.yml: build APK/AAB su tag/release
- uild-firmware.yml: compile firmware su PR + artifact su release
- deploy-api.yml: deploy su Railway/Render/Fly.io su merge to main

---

*Ultimo aggiornamento: 2026-11-14*
*Versione: 1.0*
