# MotoLink · checkpoint 005

Ramo remoto di ripresa: `origin/test/android-catalog-smoke`, nel repository privato `Pietrorocchi21/motolink`. Base verificata localmente e sul remoto: `feat/android-debug` a `a0688be9c9d75e949fded2be01386f31f09b4b63`. [Checkpoint 004](https://github.com/Pietrorocchi21/motolink/blob/a0688be9c9d75e949fded2be01386f31f09b4b63/HANDOFF.md)

## Smoke Android

- `.github/workflows/companion.yml` archivia l’APK debug verificato dopo il typecheck, Jest e la build. Il job successivo lo scarica su un runner pulito tramite `needs: test`, installa le dipendenze API dal lockfile e prepara un emulatore AOSP API 30 x86_64, immagine revisione 11, emulatore build 16970787. Le azioni sono fissate per SHA. Sul runner GitHub temporaneo l’ACL di KVM è assegnata all’utente del job.
- `app/smoke/android_catalog.py` avvia API e Metro su loopback, installa l’APK e apre `com.motolink/.MainActivity` con l’intent del launcher. Cerca il pulsante nella gerarchia nativa del package, ne tocca il centro e verifica la voce «Turn-by-Turn» e lo stato «Pianificata». Confronta il request ID del GET del catalogo con il 200 dell’API.
- Le prove del run sono nell’artefatto `android-catalog-smoke` (conservazione 7 giorni). Dopo l’avvio dello script sono disponibili, per le fasi raggiunte, log API/Metro/logcat, output del launcher, gerarchie XML e screenshot. Per un errore precedente all’avvio dell’AVD consultare il passaggio di preparazione e il log dell’azione.
- Per riprodurre su un emulatore di test già avviato, installare le dipendenze con `npm ci` in `api/` e in `app/`, quindi compilare l’APK con `./gradlew :app:assembleDebug` da `app/android/`. Dalla radice eseguire `CI=true ANDROID_SERIAL=emulator-5554 RUNNER_TEMP=/tmp python3 app/smoke/android_catalog.py` con `adb` nel PATH e le porte 3000 e 8081 libere.

## Verifiche del checkpoint

La sintassi Python è stata controllata nel computer Cloud; la prova nativa usa GitHub Actions. Il confronto con il checkpoint 004 conferma che i sorgenti del companion, i manifest Android e la CI API sono invariati.

Il primo run ha superato la build e i controlli dell’APK. Sullo stesso runner restavano 5,8 GiB prima dell’installazione dell’AVD. L’emulatore ha segnalato spazio disco insufficiente e ADB ha atteso il boot per 480 secondi. Lo script di installazione e navigazione non è partito. Il commit `603f65c78d9de3f7665eac01e428e8fe70ebf03a` separa build e smoke su due runner sequenziali. [Run #4 e diagnostica](https://github.com/Pietrorocchi21/motolink/actions/runs/47101524393)

**Build del run #5.** Sul commit `603f65c78d9de3f7665eac01e428e8fe70ebf03a` sono passati typecheck, test, assemblaggio e verifica dell’APK. Il job successivo ha scaricato l’artefatto prodotto dallo stesso run. [Job di build](https://github.com/Pietrorocchi21/motolink/actions/runs/47104228697/job/144245616908)

**Smoke del run #5.** Il controllo generale del disco è passato, poi il processo emulatore è terminato durante la creazione di `userdata`: 7.123,90 MB disponibili nella directory AVD, 7.372,80 MB richiesti. Il successivo timeout di ADB è durato 480 secondi. Il comando di installazione dell’APK non è stato raggiunto. Prima del boot anche il controllo su `source.properties` era uscito con codice 1 e l’azione aveva proseguito. [Log di avvio](https://github.com/Pietrorocchi21/motolink/actions/runs/47104228697/job/144248369562)

**Correzione.** `616ce62130928d9b97854c1db0fa64e9464a288a` modifica `.github/workflows/companion.yml`: il job effimero che riceve l’APK libera il disco dell’NDK preinstallato con `sdkmanager --uninstall`, installa l’immagine API 30 e verifica la revisione 11 nell’inventario di `sdkmanager` prima di avviare l’azione dell’emulatore. L’inventario e lo spazio prima del boot sono inclusi nella diagnostica del run.

**Build del run #6.** Typecheck, Jest, assemblaggio e verifica dell’APK sono passati sul commit `616ce62130928d9b97854c1db0fa64e9464a288a`. Lo stesso APK debug archiviato dal job di build è stato scaricato dal job su emulatore. [Run #6](https://github.com/Pietrorocchi21/motolink/actions/runs/47156064523) · [APK](https://github.com/Pietrorocchi21/motolink/actions/runs/47156064523/artifacts/15751427658)

**Smoke del run #6.** Prima del boot erano disponibili 9,0 GiB. Android ha completato il boot in 31 secondi. ADB ha installato l’APK e il launcher ha aperto `com.motolink/.MainActivity` con `Status: ok`. Dalla dashboard lo smoke ha toccato «Catalogo funzioni» e rilevato «Turn-by-Turn» e «Pianificata» nella UI nativa. Il log Fastify ha confermato `GET /features/catalog` con risposta 200 per la stessa richiesta. Il job è verde. Screenshot, XML delle schermate e log sono archiviati fino al 10 dicembre 2026. [Log del job](https://github.com/Pietrorocchi21/motolink/actions/runs/47156064523/job/144433454885) · [Prove dello smoke](https://github.com/Pietrorocchi21/motolink/actions/runs/47156064523/artifacts/15753155028)

## Prossimi passi

1. Estendere lo smoke Android al caso di API temporaneamente indisponibile: mostrare l’errore, ripristinare il servizio, toccare «Riprova» e verificare il catalogo nella stessa sessione.
2. Ripristinare il progetto iOS per React Native 0.74 e compilare la variante debug su macOS con Xcode.
3. Provare il percorso dashboard → catalogo su simulatore iOS contro l’API locale.
4. Inventariare separatamente i prerequisiti per compilare il firmware MotoLink offline.
