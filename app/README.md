# MotoLink Companion

App React Native 0.74.0 con quattro schede: Home, Naviga, Viaggi e Altro. Il profilo iniziale è Core. In **Altro → Configurazione** puoi selezionare Advanced. La scelta è salvata localmente e riletta all’avvio.

Le schede aprono 14 Demo con un esempio e un’azione locale. In Core non compaiono le Demo Track Mode, Analisi guida e Smartphone e action camera. Questa assegnazione vale per il catalogo Demo. La matrice hardware è ancora da definire. In **Naviga → Anteprima GPX locale** puoi incollare il contenuto di un file GPX e calcolare punti, segmenti e distanza approssimata. L’analisi avviene sul telefono. Selettore file, esportazione GPX, pairing, GPS e servizi esterni rimangono da implementare. L’app Demo funziona con dati inclusi nel progetto e mostra il dispositivo come non connesso.

## Android

Prerequisiti: Node.js 18 o successivo, npm, JDK 17, Android SDK Platform 34, Build Tools 34.0.0, NDK 26.1.10909125 e Platform Tools. Configura `ANDROID_HOME` e avvia un emulatore o collega un dispositivo con il debug USB attivo.

Dalla directory `app/`:

```sh
npm ci
npm start -- --port 3000
```

In un secondo terminale:

```sh
npm run android -- --port 3000
```

Su un dispositivo USB, se necessario, esegui `adb reverse tcp:3000 tcp:3000`.

Per assemblare l’APK debug usa `npm run build:android -- -PreactNativeDevServerPort=3000`. L’artefatto atteso è `android/app/build/outputs/apk/debug/app-debug.apk`. Per avviare questa variante serve Metro.

## iOS

Su macOS con Xcode, Ruby/Bundler e CocoaPods:

```sh
npm ci
bundle install
bundle exec pod install --project-directory=ios
npm run ios
```

## Verifiche

```sh
npm run lint
npm run typecheck
npm test -- --runInBand
```

La suite usa il navigatore effettivo, React Native Testing Library e lo storage simulato in memoria. Per gli esiti di build e avvio consultare [HANDOFF](../docs/HANDOFF.md).
