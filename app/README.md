# MotoLink Companion

## Catalogo funzioni

Dalla radice del repository, avvia l’[API locale](../api/README.md). In un secondo terminale avvia Metro per il companion React Native 0.74.

```sh
npm --prefix app ci --no-audit --no-fund
npm --prefix app start
```

Dalla dashboard, **Catalogo funzioni** carica `GET /features/catalog`. Ogni voce riporta il nome e lo stato **Pianificata**. Se il servizio è irraggiungibile o i dati sono invalidi, **Riprova** ripete la lettura. **Torna alla dashboard** chiude il catalogo.

L’entry point è `index.js` e il componente registrato è `MotoLink`. La configurazione locale usa `127.0.0.1:3000` per il simulatore iOS e `10.0.2.2:3000` per l’emulatore Android standard. I progetti nativi sono in `app/android/` e `app/ios/`.

## Build Android debug

Dopo `npm --prefix app ci`, usa un JDK 17 e un Android SDK con piattaforma 34, Build Tools 34.0.0 e NDK 26.1.10909125. Dalla radice del repository:

```sh
cd app/android
./gradlew :app:assembleDebug
```

L’APK è `app/build/outputs/apk/debug/app-debug.apk` rispetto ad `app/android/`. Gradle genera la chiave di debug dell’ambiente. La variante debug usa Metro per caricare `index.js`. Per la prova interattiva con l’API locale, usare un emulatore standard API 24 o successiva: la configurazione di rete di debug consente HTTP solo verso `10.0.2.2`, `localhost` e `127.0.0.1`. La release vieta il traffico in chiaro.

La slice catalogo usa solo HTTP. L’autolinking Android di `react-native-ble-plx` 2.0.3 è disabilitato: il modulo legacy usa AGP 3 e non dichiara il namespace richiesto da AGP 8. Il pairing richiederà un modulo Android compatibile.

## Build Debug per simulatore iOS

Su macOS con Xcode 16.2 e CocoaPods, dalla radice del repository:

```sh
npm --prefix app ci --no-audit --no-fund
cd app/ios
export DEVELOPER_DIR=/Applications/Xcode_16.2.app/Contents/Developer
pod install
xcodebuild -workspace MotoLink.xcworkspace -scheme MotoLink -configuration Debug \
  -destination 'generic/platform=iOS Simulator' -derivedDataPath build \
  ARCHS=arm64 CODE_SIGNING_ALLOWED=NO build
```

Il prodotto è `build/Build/Products/Debug-iphonesimulator/MotoLink.app`. L’AppDelegate carica `index` da Metro sul loopback in Debug e il bundle incorporato in Release. La configurazione ATS di Debug consente HTTP per `localhost` e `127.0.0.1`. La Release usa le impostazioni ATS predefinite. Il catalogo non richiede il modulo BLE iOS.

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
