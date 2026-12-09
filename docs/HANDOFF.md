# MotoLink — HANDOFF per nuovo account ChatGPT / Codex

**Ultimo aggiornamento:** 9 dicembre 2026  
**Repository:** https://github.com/Pietrorocchi21/motolink  
**Branch:** master

> Questo è il documento da leggere per primo quando si riprende MotoLink con un altro account. Descrive lo stato osservato nel repository e le decisioni di prodotto da non perdere.

## 1. Istruzioni immediate per il nuovo agente

Leggi in quest'ordine:
1. AGENTS.md
2. docs/HANDOFF.md (questo file)
3. README.md
4. docs/development_os.md
5. docs/functional_spec.md
6. docs/architecture.md
7. docs/roadmap.md
8. docs/decisions.md

Poi ispeziona il branch `master` e il working tree. Confronta la sezione sullo stato effettivo con i file presenti.

## 2. Visione prodotto da preservare

MotoLink è un ecosistema per motociclisti formato da dispositivo circolare e app companion. Moduli previsti:
- Home e dashboard;
- navigazione, anteprima percorso e GPX;
- telemetria e Track Mode;
- viaggi e analisi guida;
- gruppi e condivisione posizione;
- sicurezza;
- Waveify e controlli multimediali;
- smartphone e action camera;
- meteo;
- dispositivo, firmware, account e garage.

### Decisioni vincolanti
- MotoLink e il dispositivo hanno identità circolare.
- L'app deve essere semplice, con la direzione di navigazione Home / Naviga / Viaggi / Altro.
- Core/Advanced è la struttura di prodotto: la scelta deve persistere; in Core le opzioni Advanced devono essere nascoste.
- V1 deve permettere di esplorare tutti i moduli previsti almeno in modalità Demo. Demo e dati reali devono essere inequivocabilmente distinti.
- Non usare l'inclinazione del telefono come sensore di piega.
- Telemetria: velocità protagonista; requisito visivo discusso: bianco fino a 60 km/h, rosso oltre 60 km/h.
- UI pulita: niente testi decorativi, “SCORRI…” o layer duplicati.
- Prezzi discussi (Core 149 €, Advanced 199 €, add-on/servizi fino a ~20 €/mese) sono ipotesi, non listino approvato.
- Waveify è previsto nell'ecosistema; non promettere streaming finché API, sorgente e diritti non sono chiariti.

## 3. Stato effettivo del repository al 9/12/2026

**Base verificata:** `master`, commit `c551e4e90961982ee3316e4d4c45ff1e01891a18`. La base mobile e API è nel commit `4b1030d` del branch `codex/motolink-mobile-baseline`.

### App

- React Native 0.74.0 e React 18.2.0. Il template ufficiale della stessa versione fornisce i progetti Android/iOS. `app/index.js` registra `MotoLink`. Il lockfile fissa le dipendenze.
- React Navigation gestisce Home, Naviga, Viaggi e Altro. AsyncStorage salva il profilo. Core è il default e resta selezionato se il primo salvataggio fallisce. In caso di errore di lettura l’app avvia Core e mostra un avviso in Altro.
- Naviga include un’anteprima GPX locale da testo incollato. Valida XML e coordinate e calcola punti, segmenti e distanza approssimata. Selettore file, mappa ed esportazione GPX restano da implementare.
- Il catalogo in `app/src/demo/catalog.ts` contiene 14 Demo con un esempio e un’azione locale. Ogni dettaglio indica **Demo · Dati simulati**. Home mostra lo stato reale «Dispositivo non connesso». La Demo Telemetria mostra 60 km/h in bianco e 78 km/h in rosso.
- La matrice Demo riserva ad Advanced Track Mode, Analisi guida e Smartphone e action camera. È una scelta provvisoria per verificare il filtro. La matrice hardware resta aperta.
- SetupWizard, FeatureManagerScreen, FeatureToggle e i servizi BLE, FeatureManager, Group, Navigation, Safety, Telemetry e Waveify rimangono stub. L’app non li usa. La dipendenza BLE inattiva è stata rimossa dal manifest. Restano da implementare pairing, GPS, import da file/export GPX, telemetria live e i servizi collegati.

### API e firmware

- L’API ha un manifest, un lockfile e uno script di avvio. `GET /health` è verificato via HTTP. Le route feature restano placeholder scollegati, con risposta HTTP 404 sui relativi URL.
- `firmware/src/main.cpp` contiene setup/loop vuoti. `motolink/firmware/src/motocan.cpp` è parziale e il suo header `motolink/motocan.hpp` non è nel tree. La scelta del percorso canonico e la build firmware restano aperte.

## 4. Development OS installato

Il repository ora include:
- AGENTS.md come istruzioni globali e routing delle skill.
- docs/development_os.md per autonomia massima con priorità bilanciata e approval gates.
- docs/agent_workflow.md per il ciclo standard, parallelizzazione e igiene repository.
- Sette skill locali in .agents/skills/: architect, frontend, hardware, testing, security, ui e release.
- scripts/validate_project.py per verifiche strutturali e parsing JSON senza dipendenze esterne.
- .github/workflows/motolink-governance.yml per eseguire la validazione su push, pull request e avvio manuale.

La CI iniziale è deliberatamente limitata: non installa dipendenze React Native, non compila app o firmware e non dichiara test funzionali superati. Serve a proteggere la struttura documentale e la configurazione mentre si rende riproducibile la toolchain applicativa.

## 5. Prossima attività concreta

Avviare il workflow GitHub Actions `.github/workflows/verify.yml` o completare una prova Android in un ambiente con accesso a `repo.reactnative.dev`, JDK 17 e SDK indicato nel [README dell’app](../app/README.md). Da `app/`, eseguire `npm run build:android -- -PreactNativeDevServerPort=3000`, verificare l’APK debug e installarlo su un dispositivo o emulatore con Metro sulla porta 3000. Verificare che Home si apra, che le quattro schede siano navigabili e che Advanced resti selezionato dopo aver chiuso il processo e riaperto l’app.

## 6. Verifiche di questa sessione

| Verifica | Esito |
|---|---|
| `npm install --no-audit --no-fund` e `npm ci --offline --no-audit --no-fund` con cache popolata, in una directory pulita | Riuscite. Il lockfile installa 955 pacchetti. npm segnala deprecazioni e un avviso sul peer ESLint del template |
| `npm run lint` e `npm run typecheck` | Riusciti |
| `npm test -- --runInBand` | 16 test superati. Coperti navigazione, storage simulato, Demo e analisi GPX, inclusi casi limite |
| `npm start -- --port 3000 --host 127.0.0.1 --max-workers 2` | Metro pronto. `GET /status` ha restituito `packager-status:running`; `GET /index.bundle?platform=android&dev=true&minify=false` ha restituito il bundle |
| `react-native bundle --platform <android\|ios> --entry-file index.js --dev false --max-workers 2 --bundle-output <file>` con il binario npm locale | Generati entrambi i bundle JavaScript. Il compilatore Hermes incluso in React Native ha prodotto il bytecode dal bundle Android. AAPT2 ha compilato le risorse Android |
| `npm run build:android -- --no-daemon --max-workers=2 -PreactNativeDevServerPort=3000` | Gradle 8.6 con JDK 17 locale, SDK/Build Tools 34 e NDK 26.1 ha compilato il plugin React Native. La build si è fermata in `:app:checkDebugAarMetadata` |
| Build e avvio nativi | APK assente e avvio Android non verificato. Build e avvio iOS non eseguiti su Linux |

Maven Central (`repo.maven.apache.org` e `repo1.maven.org`) reindirizza gli AAR debug ufficiali di `react-android:0.74.0` e `hermes-android:0.74.0` a `repo.reactnative.dev`. Il proxy ha restituito HTTP 403 e la configurazione pubblicata dell’ambiente ha rifiutato la richiesta di aggiungere il dominio. Per il tentativo Cloud si sono usati un JDK Temurin 17 locale e i certificati di sistema per la connessione tramite proxy.

Al nuovo tentativo Gradle ha restituito lo stesso HTTP 403 per entrambi gli AAR. L’immagine dell’emulatore Android è stata preparata, ma l’AVD si è fermato al controllo dello spazio disco anche in modalità software. Per la prossima prova serve un ambiente con accesso al dominio e un dispositivo Android disponibile o spazio sufficiente per un emulatore.

Nel lavoro successivo sono passati `npm test` in `api/` (2 test) e una richiesta HTTP a `/health` dopo `PORT=3211 npm start`. `actionlint` valida il workflow Android/API. Il workflow non è stato eseguito su GitHub in questa sessione. Metro ha generato un bundle Android con il parser GPX incluso.

## 7. Come continuare in una nuova chat

> Apri `Pietrorocchi21/motolink`, leggi `AGENTS.md` e questo HANDOFF e verifica il working tree. Riprendi da «Prossima attività concreta». Registra l’esito reale della build e della prova su Android prima di introdurre integrazioni live.

## 8. Verifica CI del Development OS

- Workflow: MotoLink governance checks.
- Run GitHub Actions: #5, ID 48312886162.
- Esito: success; job "Validate project structure and agent skills" completato.
- Step di validazione repository: completato con successo.
- Questo risultato certifica solo presenza file, metadati skill e parsing JSON; non certifica build React Native, test funzionali, firmware o APK.
- Ultima verifica dei file OS: 15 file recuperati correttamente dal branch.


- Verifica successiva dopo l'aggiornamento dell'handoff/roadmap: run #7, ID 48313035619, conclusione success.
