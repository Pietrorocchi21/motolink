# MotoLink · checkpoint 004

Ripartire dal ramo remoto `origin/feat/android-debug` del repository privato `Pietrorocchi21/motolink`. La base verificata in locale e su GitHub è il checkpoint 003, `2cb25beff8b1d2f2e1b8ffe0ccf2d73d6205b45a`. [Handoff 003](https://github.com/Pietrorocchi21/motolink/blob/2cb25beff8b1d2f2e1b8ffe0ccf2d73d6205b45a/HANDOFF.md)

## Progetto nativo Android

- `6de84efa87745fd8b01b2bb7e1e99d939e0ee3b2` aggiunge `app/android/` dal template del pacchetto React Native 0.74.0 installato dal lockfile. Il progetto usa Gradle 8.6, SDK 34 e Hermes. Il wrapper verifica lo SHA-256 della distribuzione. Gradle usa la chiave di debug generata nell’ambiente di build.
- `MainApplication.kt` carica il modulo JS `index`. `MainActivity.kt` apre il componente registrato `MotoLink`. Il package Android scelto per il progetto è `com.motolink`. L’entry point JS e il client catalogo in sola lettura corrispondono al checkpoint 003.
- Il manifest principale imposta `usesCleartextTraffic="false"`. Solo il manifest di debug usa `src/debug/res/xml/debug_network_security.xml`, con eccezioni HTTP per `10.0.2.2`, `127.0.0.1` e `localhost` su API 24+. La procedura di build è in [app/README.md](app/README.md).
- `app/react-native.config.js` esclude dall’autolinking Android la dipendenza BLE 2.0.3. Il modulo dichiara AGP 3.1.4 e manca del namespace richiesto da AGP 8. La schermata catalogo non importa il modulo. Il pairing rimane lavoro futuro.
- `.github/workflows/companion.yml` esegue in sequenza installazione dal lockfile, typecheck, test offline e `:app:assembleDebug` con JDK 17. Sull’APK controlla l’ID applicazione, il flag debuggable e la firma. `9b32e1a24c1107d3923f80de80807b3364cb8cb0` corregge i percorsi degli strumenti Android nel runner.

## Verifiche

In locale, `react-native config` ha individuato `app/android`, `com.motolink` e `.MainActivity`. `npm --prefix app run typecheck` e `npm --prefix app test` sono passati (2 suite, 12/12 test). Verificati anche i manifest sorgente, le tre eccezioni HTTP e la corrispondenza fra registrazione JS e activity.

Il primo run remoto si è fermato prima di Gradle: `sdkmanager` era assente dal PATH (exit 127). La correzione usa gli eseguibili sotto `ANDROID_HOME/cmdline-tools/latest/bin`. [Run Companion #2](https://github.com/Pietrorocchi21/motolink/actions/runs/47099884703)

Sul commit `9b32e1a24c1107d3923f80de80807b3364cb8cb0` il run Companion #3 ha completato typecheck, 12/12 test e build nativa. Gradle riporta `BUILD SUCCESSFUL in 3m 35s`, con 43 task eseguiti. Sul file `app-debug.apk` sono passati i controlli del manifest (`com.motolink`, debuggable) e la verifica della firma con `apksigner`. L’APK è stato verificato sul runner; il workflow non lo archivia. [Run Companion #3](https://github.com/Pietrorocchi21/motolink/actions/runs/47100110497)

Nel computer Cloud mancano SDK Android, emulatore e `/dev/kvm`. L’esecuzione della UI Android rimane da provare.

## Prossimi passi

1. Installare l’APK debug su un emulatore Android API 24+ e verificare l’apertura di MotoLink dalla launcher activity con Metro.
2. Dalla dashboard dell’emulatore, aprire il catalogo contro l’API locale e verificare lo stato «Pianificata» e il retry a seguito di un’interruzione di rete.
3. Ripristinare il progetto iOS e verificare lo stesso ingresso su simulatore con macOS e Xcode.
4. Inventariare i prerequisiti per la build offline del firmware MotoLink.
