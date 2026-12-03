# MotoLink Companion

## Demo Android standalone

Scarica l’artefatto **MotoLink-Demo-Android** dal run Companion verificato in [HANDOFF.md](../HANDOFF.md). Estrai `MotoLink-Demo.apk` dallo ZIP, aprilo sul telefono e avvia **MotoLink Demo**. La prima schermata mostra «Catalogo demo» e le 26 funzioni pianificate. I dati sono inclusi nel bundle, funziona anche in modalità aereo. L’ID `com.motolink.demo` permette l’installazione accanto a MotoLink debug.

Per ricompilare la demo, installa le dipendenze da `app/package-lock.json` e usa `./gradlew :app:assembleDemo` da `app/android/`. L’APK prodotto è `app/build/outputs/apk/demo/app-demo.apk` rispetto a quella directory. La variante usa una chiave di test locale e non richiede il permesso Internet. La CI rende disponibile l’APK nel repository privato dopo la prova su emulatore.

## Catalogo funzioni del companion debug

Dalla radice del repository, avvia l’[API locale](../api/README.md). In un secondo terminale avvia Metro per il companion React Native 0.74.

```sh
npm --prefix app ci --no-audit --no-fund
npm --prefix app start
```

Dalla dashboard, **Catalogo funzioni** carica `GET /features/catalog`. Ogni voce riporta il nome e lo stato **Pianificata**. Se il servizio è irraggiungibile o i dati sono invalidi, **Riprova** ripete la lettura. **Torna alla dashboard** chiude il catalogo.

L’entry point è `index.js` e il componente registrato è `MotoLink`. La configurazione locale usa `127.0.0.1:3000` per il simulatore iOS e `10.0.2.2:3000` per l’emulatore Android standard. Il progetto nativo Android è in `app/android/`. Il progetto iOS è ancora da ripristinare.

## Build Android debug

Dopo `npm --prefix app ci`, usa un JDK 17 e un Android SDK con piattaforma 34, Build Tools 34.0.0 e NDK 26.1.10909125. Dalla radice del repository:

```sh
cd app/android
./gradlew :app:assembleDebug
```

L’APK è `app/build/outputs/apk/debug/app-debug.apk` rispetto ad `app/android/`. Gradle genera la chiave di debug dell’ambiente. La variante debug usa Metro per caricare `index.js`. Per la prova interattiva con l’API locale, usare un emulatore standard API 24 o successiva: la configurazione di rete di debug consente HTTP solo verso `10.0.2.2`, `localhost` e `127.0.0.1`. La release vieta il traffico in chiaro.

La slice catalogo usa solo HTTP. L’autolinking Android di `react-native-ble-plx` 2.0.3 è disabilitato: il modulo legacy usa AGP 3 e non dichiara il namespace richiesto da AGP 8. Il pairing richiederà un modulo Android compatibile.

## Verifica locale

```sh
npm --prefix app run typecheck
npm --prefix app test
```

Il typecheck copre il codice raggiungibile da `index.js`. I test coprono validazione del catalogo, navigazione dalla dashboard, caricamento, errore, retry e catalogo vuoto. Con l’API avviata in locale su `127.0.0.1:3000`, lo smoke apre il componente registrato nel renderer di test e verifica i dati ricevuti via HTTP.

```sh
npm --prefix app run test:catalog:live
```

Per verificare i bundle dalla radice, avvia Metro con `npm --prefix app start -- --host 127.0.0.1 --port 8091` e richiedi le due piattaforme da un altro terminale.

```sh
curl -fsS 'http://127.0.0.1:8091/index.bundle?platform=android&dev=true&minify=false' -o /dev/null
curl -fsS 'http://127.0.0.1:8091/index.bundle?platform=ios&dev=true&minify=false' -o /dev/null
```

## Obiettivi MVP

- Pairing dispositivo
- Dashboard telemetria live
- Profili pilota
- Export GPX
