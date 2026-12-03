# MotoLink · checkpoint 006

Ripartire da `origin/test/android-catalog-retry` in `Pietrorocchi21/motolink`. La base locale e remota verificata è `d146ea8a3102988bbd6d79e5ac238f5b3faf7535`. [Checkpoint 005](https://github.com/Pietrorocchi21/motolink/blob/d146ea8a3102988bbd6d79e5ac238f5b3faf7535/HANDOFF.md)

## Modifica e riproduzione

Il commit `64cb537a8fb28ff84518b72806d9a1338031ebf3` estende `app/smoke/android_catalog.py`. Dopo il percorso nominale dashboard → catalogo, lo smoke torna alla dashboard, ferma il proprio processo API e verifica che la porta locale rifiuti la connessione. Riapre il catalogo e cerca sia «Impossibile caricare il catalogo.» sia «Riprova». Metro e l’app restano aperti.

Al riavvio dell’API lo smoke attende la health, verifica che il messaggio sia ancora visibile e registra la posizione nel nuovo log. Tocca «Riprova» una volta. Per passare deve ritrovare «Turn-by-Turn» e «Pianificata», associare un nuovo GET del catalogo al suo HTTP 200 tramite request ID e ritrovare lo stesso PID Android del percorso nominale. L’attesa della scrittura del log è limitata a cinque secondi e legge solo il file.

Per riprodurre: installare i lockfile di `app/` e `api/` con `npm ci`, compilare con `./gradlew :app:assembleDebug` in `app/android/`, quindi eseguire dalla radice su un emulatore di test già avviato:

```sh
CI=true ANDROID_SERIAL=emulator-5554 RUNNER_TEMP=/tmp python3 app/smoke/android_catalog.py
```

Servono `adb` nel PATH e le porte locali 3000 e 8081 libere. Le prove sono in `$RUNNER_TEMP/android-smoke/`: log distinti `api.log` e `api-restarted.log`, schermate e XML delle fasi nominale, errore, prima del tocco e recupero, output del launcher, log Metro e logcat. La modifica riguarda il driver di test; il catalogo e i manifest Android corrispondono al checkpoint 005.

## Verifiche eseguite

Nel computer Cloud, due avvii dell’API reale hanno restituito due GET 200 del catalogo nei rispettivi log e due arresti hanno prodotto un rifiuto della connessione TCP sulla porta 3000. Controlli negativi del lettore dei log hanno respinto un 503, due GET e un 200 registrato prima della posizione di lettura. La prima verifica locale ha evidenziato un ritardo fra risposta HTTP e scrittura del record di completamento: lo smoke attende quel record senza ripetere la richiesta.

**Build CI.** Sul commit `64cb537a8fb28ff84518b72806d9a1338031ebf3` sono passati typecheck, 12/12 test Jest e verifica dell’APK debug. Gradle ha completato la build in 4 minuti e 26 secondi. [Job di build del run #7](https://github.com/Pietrorocchi21/motolink/actions/runs/47158211269/job/144438025047)

**Smoke Android CI.** Il percorso nominale ha mostrato «Turn-by-Turn» e «Pianificata» con GET 200. Dopo il rifiuto della connessione, la UI ha mostrato «Impossibile caricare il catalogo.» e «Riprova». L’errore era ancora visibile dopo il riavvio dell’API. Un solo tocco su «Riprova» ha ripristinato il catalogo con un nuovo GET 200 nel log del secondo processo API. Entrambe le istanze Fastify hanno assegnato `req-2`; i file distinti e la posizione di lettura registrata prima del tocco distinguono le due richieste. Il PID di MotoLink era 2352 prima e dopo l’interruzione. Screenshot, XML e log sono disponibili fino al 10 dicembre 2026. [Job su emulatore](https://github.com/Pietrorocchi21/motolink/actions/runs/47158211269/job/144442130495) · [Diagnostica](https://github.com/Pietrorocchi21/motolink/actions/runs/47158211269/artifacts/15752572448)

## Prossimi passi

1. Ripristinare il progetto iOS per React Native 0.74 e compilare la variante debug su macOS con Xcode.
2. Installare la build su simulatore iOS e verificare dashboard → catalogo contro l’API locale.
3. Verificare su iOS il recupero tramite «Riprova» dopo un’interruzione dell’API.
4. Inventariare i prerequisiti per compilare offline il firmware MotoLink.
