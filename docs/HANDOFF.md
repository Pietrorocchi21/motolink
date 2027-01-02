# MotoLink — HANDOFF per nuovo account ChatGPT / Codex

## Scenario di lavoro e prontezza al lancio

Core €149 e Advanced €179, con add-on modulari fino a €20/mese, sono
ipotesi di lavoro. Il listino resta da approvare. Il precedente prezzo
Advanced di €199 è storico e superato.

La [roadmap](roadmap.md) misura la prontezza al lancio dell’intero progetto
separatamente dal completamento software. La baseline documentata è
20/100 e il valore attuale resta 22/100. Questa prova su PC non soddisfa
un nuovo criterio ponderato.

## Secondo itinerario dopo STOP

In `tests/run_bench_host.sh`, `TRIP_CASE=reload` attraversa `app_main`
nello stesso avvio. Dopo il salvataggio del primo viaggio, il comando
`GPX_LOAD 3 LEFT 1` attiva una seconda traccia sintetica. Prima della
correzione un RMC iniziato nel ciclo di attivazione e completato nel
successivo mostrava 45 m. Ora la guida attende un RMC iniziato dopo
l’attivazione e mostra direttamente 60 m. STOP chiude la registrazione,
la selezione della rotta resta esplicita.

Su PC il validatore V1 verifica due file distinti con campioni ai secondi
11 e 13 nel primo e 24 nel secondo. Il tempo del primo byte è quello
osservato dal firmware. Restano da provare ricevitore, microSD e display reali.

## Guida dopo l’ultima svolta

Il [tratto finale](OMNIRIQ_NAV.md#fine-della-rotta-locale) usa la distanza
lungo la traccia anche se restano punti intermedi senza manovre.
In `tests/run_bench_host.sh`, il caso `FINAL_STRETCH` passa da RMC
sintetici ad `app_main` e ai pixel RGB565 su `demo_track.gpx`.
A 60 m dal termine il frame passa da `751f3d6f` (verifica posizione)
a `fd85680f`, poi a `aee097f9` a 20 m. Saltando direttamente al termine
senza un fix interno all’ultimo segmento resta `751f3d6f`.
Da verificare su scheda con ricevitore e pannello reali.

### Conferma di arrivo su curva e RMC diviso

La guida conta la validità dell’avvicinamento dal primo byte RMC,
anche se il poll che rileva la scadenza consegna subito il punto finale.
In `tests/run_bench_host.sh` il caso `CURVED_END` di `app_main` mostra
35 m a 5 s. Al termine a 7 s conferma l’arrivo se il messaggio precedente
è iniziato a 5 s. Con `SPLIT_END` era iniziato a 3,9 s e il quadrante
ora chiede di verificare la posizione. Prima confermava entrambi.
Nel replay temporaneo su PC la distanza lungo la curva è passata da
70 a 69 a 66 m, poi è scomparsa con una proiezione ambigua.
Al banco resta da verificare la consegna UART reale e la resa sul pannello.

## Quale ramo consultare

Confronto puntuale con [master a 6b4757c](https://github.com/Pietrorocchi21/motolink/commit/6b4757c2f4e4b77d9bf47368ef571d6f0333bfb9),
base comune dei due lavori. La [PR mobile #1](https://github.com/Pietrorocchi21/motolink/pull/1)
era aperta e non integrata al momento del confronto.

| Area | Fonte di lavoro | Cosa conserva l’altro ramo |
|---|---|---|
| Firmware | `codex/omniriq-os-audit` a [8c04d04](https://github.com/Pietrorocchi21/motolink/tree/8c04d04cf3e12555a55c6adf2e9cbee0e7c7dc88/firmware/os), 116 commit oltre la base | La PR conserva l’albero firmware di master. I 280 percorsi firmware modificati sul ramo di banco sono tutti in `firmware/os`. |
| Android e iOS | `codex/motolink-mobile-baseline` a [585f681](https://github.com/Pietrorocchi21/motolink/tree/585f681398b421de9e6b6dd3b1abecbe3dda2831/app), 3 commit oltre la base. Consultare `app/android`, `app/ios` e `app/src` insieme. | Qui `app` e `api` coincidono con master. La PR contiene anche modifiche API, CI e gitignore. La presenza dei progetti nativi non certifica una build o la ricezione BLE. |
| Documentazione | Su questo ramo usare le guide `docs/OMNIRIQ_*.md`, [GATT](protocol.md) e [roadmap](roadmap.md). Per la companion seguire la [guida della PR](https://github.com/Pietrorocchi21/motolink/blob/585f681398b421de9e6b6dd3b1abecbe3dda2831/app/README.md). | La PR aggiorna anche `docs/architecture.md` e `docs/decisions.md`. Qui restano le versioni di master. |

I soli file modificati da entrambe le parti rispetto alla base sono
`README.md`, `docs/HANDOFF.md` e `docs/roadmap.md`. In una futura revisione
conservare le evidenze di entrambi i rami. I sorgenti hanno modifiche su
percorsi distinti. La compatibilità operativa tra app e dispositivo resta da provare.

## Profili firmware del ramo codex/omniriq-os-audit

Il percorso mantenuto per il banco è `firmware/os`. Con ESP-IDF 5.4.1
attivo, dalla radice usare `bash firmware/os/tools/build_bench_matrix.sh PROFILO`.

| Uso | Profili mantenuti |
|---|---|
| Primo banco BMI270 e BLE | `imu` senza GNSS o microSD. Non richiede la configurazione N16R8 |
| Banco integrato con [cattura USB unica](#primo-banco-n16r8-nav-con-una-cattura-usb) | `n16r8-nav` con GNSS, BMI270, BLE, registrazione SD e navigazione, senza import locale o LCD |
| Integrazione sperimentale | `n16r8-gpx` aggiunge import USB esplicito da SD e indicatore di registrazione. `n16r8-lcd` aggiunge anche il ponte, senza fornire un pannello |
| Isolamento di moduli N16R8 | `n16r8-async`, `n16r8-ble` |
| Prove separate di moduli e navigazione | `sd`, `gnss`, `gnss-demo`, `gnss-imu`, `gnss-imu-nav`, `gnss-sd`, `gnss-sd-async`, `gnss-sd-nav` |

La matrice richiede ESP32-S3. Se la shell eredita un altro target, lo
rifiuta prima di invocare ESP-IDF. Per la sola build corrente anteporre
`IDF_TARGET=esp32s3` al comando Bash. Il pacchetto precedente resta verificabile
con la revisione originale.

Per il banco minimo compilare dalla radice con
`bash firmware/os/tools/build_bench_matrix.sh imu`. Per impostazione predefinita la matrice verifica la compilazione e
elimina i binari temporanei. Per identificare la scheda serve il rapporto JSON
privato della compilazione che ha prodotto l’immagine installata. Se manca,
l’identità resta da verificare anche ricompilando lo stesso commit.
Per conservare la build minima, dalla radice con ESP-IDF 5.4.1 attivo e
dipendenze già installate, scegliere una destinazione nuova fuori dal checkout.
La matrice usa i sorgenti del commit HEAD, ignorando le modifiche locali.

```bash
rev=$(git rev-parse HEAD)
dest="$HOME/omniriq-imu-$rev"
bash firmware/os/tools/build_bench_matrix.sh --keep-imu "$dest" &&
  python3 -B firmware/os/tools/bench_manifest.py imu "$rev" "$dest/manifest.json" --imu-artifacts "$dest"
```

Su Windows, per la build usare una shell Bash Linux (ad esempio WSL con Git,
tar e ESP-IDF 5.4.1 attivo nello stesso ambiente). Per verificare un bundle
già copiato su Windows basta Python 3. Dalla radice in PowerShell, impostare
`$rev` allo SHA completo della build originale e `$dest` alla cartella del
bundle. Salvare in `bench-info.txt` la sola risposta JSON di `BENCH_INFO`
(UTF-8 o UTF-16 con BOM) e verificare anche il digest ELF con:

```powershell
python -B firmware/os/tools/bench_manifest.py imu "$rev" "$dest/manifest.json" --imu-artifacts "$dest" --bench-info ./bench-info.txt
```

Conservare privatamente il manifesto originale e i quattro artefatti, incluso
l’ELF che può contenere percorsi di compilazione. Per ricontrollarli usare
solo il comando Python con la revisione originale. Una cartella senza manifesto
è incompleta. La verifica presuppone un manifesto fidato e non accede alla scheda.

Verificare il profilo nel rapporto e confrontare `elf_sha256` con la risposta completa di `BENCH_INFO`
della scheda già predisposta. Fermarsi se il digest non coincide.
Controllare `IMU_HEALTH`, `IMU_POLL_STATS` e `IMU_NOTIFY_STATS`.
Per verificare i campioni con `IMU` e `IMU_STATS` seguire solo i punti 2 e 3
della [procedura USB](OMNIRIQ_USB.md#primo-collaudo-usb--n16r8-nav) a banco fermo.
Tenere alimentata la scheda via USB. `notify_queued` conta le accettazioni GATT.
La ricezione richiede frame osservati su iPhone prima e dopo la riconnessione BLE
con nuova sottoscrizione. Il ciclo completo `--usb-cycle` resta riservato a `n16r8-nav`.

All’avvio, dopo aver abilitato il BMI270, il driver rilegge il messaggio
interno Bosch e richiede `BMI2_INIT_OK`. In caso di arresto del sensore
(`BMI2_SNS_STOP`) il profilo esclude l’IMU e rilascia le risorse SPI.
Da `firmware/os`, `python3 -B tools/check_bench_usb.py --imu-init avvio.log`
distingue `sensor_stopped` da chip incompatibile ed errore di comunicazione.
La prova `bash tests/gap_host/run.sh` usa il driver Bosch con SPI e GATT
simulati. Nessun riavvio automatico. Al banco verificare lo stato dopo
l’abilitazione e la durata dell’avvio. La chiamata Bosch richiede una pausa
nominale di 20 ms una sola volta in più, fuori dal ciclo di acquisizione.

Durante il viaggio, `Imu::read` verifica anche il messaggio basso di
`INTERNAL_STATUS` prima di accettare i dati. Il driver usa una lettura SPI
diretta senza la pausa di inizializzazione. In `bash tests/gap_host/run.sh`
con entrambi i bit DRDY presenti e configurazione invariata, iniettando
`BMI2_SNS_STOP` prima passava una notifica aggiuntiva. Ora si conta
`read_failed`. Ripristinando `BMI2_INIT_OK` nel fake, la notifica successiva
contiene il campione nuovo a 520 ms simulati. Nessun reset automatico.

La suite console verifica separatamente la continuità di REC e del quadrante
con letture fallite. In una prova locale aggiuntiva con lo stesso SPI finto
collegato al driver Bosch in `app_main` N16R8 nav, stop ai tick 2–9,
GATT simulato ha accettato i campioni a 1 e 10 s senza invii intermedi.
File V1 identico al riferimento, zero scarti e stessa sequenza RGB565.
Al banco misurare il costo della lettura aggiuntiva e verificare gli stati
effettivi del sensore e la ricezione sul telefono. Il ripristino nel fake
non dimostra un recupero autonomo del chip.

Sul profilo minimo `imu`, acquisire due volte nello stesso avvio, prima e dopo
l’attività IMU con notifiche abilitate, le risposte a questi comandi in ordine:
`BENCH_BOOT`, `BENCH_INFO`, `BENCH_IMU_GROUP`, `BENCH_BOOT`. Salvare solo le sette
righe JSON di ciascuna sequenza in `prima.jsonl` e `dopo.jsonl` (UTF-8 senza BOM).
Dalla radice, con le variabili del pacchetto privato:

```powershell
python -B firmware/os/tools/bench_manifest.py imu "$rev" "$dest/manifest.json" --imu-artifacts "$dest" --imu-snapshots prima.jsonl dopo.jsonl --require-notify
```

Prima di interpretare `poll_delta` e `notify_delta` richiedere `imu.boot_verified=true`.
Un identificativo assente o nullo lascia la continuità indeterminata. Sulle vecchie
immagini il comando può restituire `unknown_command`. Su PC la prova da `app_main`
distingue un invio accettato dallo stack simulato da uno senza connessione e
rifiuta catture di avvii diversi. Resta da ripetere su scheda con riscontro sul telefono.

Per controllare anche la riconnessione sul profilo minimo, ripetere lo
stesso gruppo di sette righe quattro volte nello stesso avvio. Acquisire
`base.jsonl` con notifiche abilitate, `prima.jsonl` dopo nuovi campioni,
`offline.jsonl` dopo altri campioni a telefono disconnesso e `dopo.jsonl`
dopo riconnessione, nuova sottoscrizione e altri campioni. Dalla radice:

```powershell
python -B firmware/os/tools/bench_manifest.py imu "$rev" "$dest/manifest.json" --imu-artifacts "$dest" --imu-cycle base.jsonl prima.jsonl offline.jsonl dopo.jsonl
```

Controllare `imu.reconnect_pattern=true` e `imu.valid_samples_progress=true`.
Il solo codice di uscita zero indica che il rapporto è stato prodotto.
La prova PC di `app_main` in `tests/console_app_host/run.sh` osserva 1, 0, 1
accettazioni GATT simulate nei tre intervalli e rifiuta avvii mescolati o
marcatori assenti. `imu.iphone_receipt` resta `unverified`. Al banco verificare
separatamente i valori ricevuti sul telefono prima e dopo il distacco.

Dopo una disconnessione, il ciclo applicativo può riprovare il riavvio
dell’advertising una sola volta entro i 5 s originali. In ESP-IDF 5.4.1 il
tentativo è condiviso tra rifiuto immediato (`ESP_FAIL`) e controller occupato
(`ESP_BT_STATUS_HCI_CONTROLLER_BUSY` in `ESP_GAP_BLE_ADV_START_COMPLETE_EVT`).
La callback segnala soltanto la richiesta. Il ciclo la esegue e resta in
`starting` fino alla conferma GAP. Un secondo rifiuto porta a `failed`.

Al primo avvio, se ESP-IDF 5.4.1 restituisce `ESP_FAIL` senza accodare
la richiesta di advertising, il ciclo applicativo può ora ripeterla una
volta entro i 5 s dalla registrazione GATT. Prima lo stack si spegneva.
Il termine originale resta invariato. Nessuna riprova all’avvio per
callback mancante, errore asincrono o altri codici di ritorno.

Nel caso host `BOOT_REFUSED` di `app_main`, il secondo invio precede
la conferma GAP e la sottoscrizione simulata. Si verificano 19 notifiche
accettate dall’API finta e un viaggio V1 identico al controllo.
Con rifiuto persistente si verificano due richieste a 4999 ms e una
sola alla scadenza di 5000 ms. Visibilità radio e ricezione su iPhone
restano da provare al banco.

Su PC, `bash tests/run_bench_host.sh` da `firmware/os` verifica il limite e
la scadenza. Nel caso integrato `app_main` riprende le notifiche solo dopo
la nuova sottoscrizione e produce un viaggio V1 identico byte per byte al
controllo. Al banco verificare la ricomparsa radio e i nuovi campioni su iPhone.


Verificare la [mappa del profilo](OMNIRIQ_GPIO.md) prima di cambiare build.
`n16r8-ble` include anche GNSS e SD. Le estensioni GPX e LCD sono opt-in.

L'opzione `n16r8-nav --gpx` compila una rotta nella build. Per l'import
a runtime usare invece uno dei due profili sperimentali. I vecchi esempi
`firmware/src/main.cpp` e `motolink/firmware/src/motocan.cpp` rimangono
storici e fuori dalla matrice. Le note su master più sotto sono archiviate.

Eseguire `bash firmware/os/tests/bench_images.sh --isolation` sul commit
HEAD. La prova torna alla directory iniziale dopo la build LCD separata,
confronta configurazione, binario e rapporto e rifiuta scambi tra profili.
Il confronto byte per byte riguarda la stessa esecuzione incrementale.
Build indipendenti possono incorporare metadati diversi. Senza argomenti
il test conserva il confronto nav/BLE. Nessun comando accede alla scheda.
Sul commit `fc14e5e` la sequenza è passata con immagini da 942816 byte
(nav) e 959328 byte (LCD). Il prossimo controllo al banco è confrontare
il digest ELF di BENCH_INFO con il manifesto della build scelta.

## Cattura singola GNSS su SD

Solo nel profilo seriale `gnss-sd`, inviare `GNSS_SD_CAPTURE` con un fix
RMC/GGA completo. La freschezza viene controllata all’esecuzione del
comando. Se il fix scade prima della richiesta, la risposta è
`gnss_fix_incomplete` e non viene creato alcun file. Attendere un nuovo
fix e richiedere la cattura esplicitamente.

In `firmware/os`, `bash tests/console_app_host/run.sh` verifica la cattura
a 3000 ms e il caso `CAPTURE_EXPIRED` a 3001 ms dall’inizio della frase RMC.
Prima, anche nel secondo caso veniva salvato un punto e il modello del
quadrante riportava 37,04 km/h. Ora la velocità è assente, il LED torna
al pattern di attesa e il successivo punto fresco supera la verifica V1.
Prova PC con clock simulato. La verifica riguarda l’istante della richiesta,
senza garanzie sui tempi fisici di scrittura. Build ESP-IDF 5.4.1
`gnss-sd` da 718240 byte, margine app 330336 byte.

## Avvio della registrazione asincrona

Se la console segnala `console_rx_lost`, attendere lo svuotamento,
inviare un terminatore di riga e verificare lo stato con
`GNSS_TRIP_DISPLAY` prima di ripetere un comando. Una lettura a zero
byte non conclude la riga troncata. Se i byte scartati finiscono senza
CR o LF, il primo terminatore successivo produce `invalid_line`.

Su PC `CUT_STOP` in `tests/run_bench_host.sh` simula un overflow UART
durante un viaggio. Prima, dopo un giro senza byte, il suffisso della
riga errata veniva eseguito come STOP. Ora `app_main` scarta il suffisso,
risponde al PING nella stessa lettura e registra fino allo STOP esplicito.
Il file V1 coincide byte per byte con il controllo. Resta da verificare
sulla scheda la sequenza degli eventi del driver UART0.

Nei profili con indicatore di viaggio, uno START accettato mostra `AVVIO...`
nella fascia di REC. Prima la fascia era vuota come a registratore inattivo.
La scritta copre sia l’attesa del primo punto sia la prima scrittura pendente.
STOP la sostituisce con `SALVO...` anche se REC non è ancora comparso.
La prova host `mark.py` verifica entrambe le viste e il nuovo avvio ai giri
24 e 25, senza variazioni fuori dalla fascia di 90 × 14 pixel.

Dopo `GNSS_TRIP_START`, interrogare `GNSS_TRIP_DISPLAY`. Lo stato resta
`waiting` anche se il worker ha già creato il file temporaneo ma sta ancora
scrivendo il primo punto. Solo dopo il primo `write_gnss` riuscito, a viaggio
ancora attivo, può comparire `recording` o `gps_gap`. Per confermare il
salvataggio attendere sempre l’esito finale dopo `GNSS_TRIP_STOP`.

La prova N16R8 in `bash firmware/os/tests/console_app_host/run.sh` sospende
il primo inserimento. Al giro 4 prima appariva `recording`, ora `waiting`.
Dopo lo sblocco al giro 6, al giro 7 appare `recording`. La prova su PC
conserva nove record V1 e lo scarto previsto. Verificare su microSD reale
il tempo tra il primo fix accettato e la comparsa di REC.

Nel registratore asincrono gli otto posti in coda sono riservati alle
posizioni. Un’interruzione può accompagnare il primo punto successivo
e viene scritta prima di quel punto, sempre un record V1 per volta.
Se il viaggio termina senza ripresa, il marcatore rimane autonomo.
Una coda piena di posizioni continua a segnalare gli scarti.

Prova PC `QUEUE_BREAK` nello stesso script, con microSD simulata lenta.
Prima il file terminava al marcatore di 9 s con uno scarto. Ora contiene
anche il fix di 10 s, per nove posizioni e un marcatore, senza scarti.
Non viene ricostruito il percorso durante il vuoto. Verificare al banco
il tempo di svuotamento della coda su microSD.

Controllo puntuale su PC con il writer a due posti e STOP prima del
primo svuotamento. Il CSV letto dal V1 finalizzato conserva, a 25501–25504
ms, punto, interruzione, punto e interruzione finale, con zero scarti.

Il ricevitore può ora fornire frasi NMEA RMC e GGA con prefisso GA
(Galileo) o GL (GLONASS). Usare un flusso da un solo ricevitore.
Come prima, un RMC valido alimenta la guida. Per registrare il punto,
oltre ai controlli esistenti di tempo e posizione, GA richiede GGA di GA
e GL richiede GGA di GL. GP e GN restano abbinabili fra loro.
Il prefisso non identifica il dispositivo. Non c’è selezione fra più
ricevitori né fusione di flussi alternati.

Da `firmware/os`, `bash tests/console_app_host/run.sh` confronta in
`app_main` i viaggi sintetici GA e GL con il V1 di riferimento su
`n16r8-nav`. Prima la guida restava in attesa. Ora la prima indicazione
è destra a 56 m e i file sono identici. Con il solo GGA a 5 s di un
altro sistema, il CSV conserva i fix a 1 e 7 s e il marcatore a 3 s.
Sul banco verificare prefissi e disponibilità della coppia RMC/GGA
del ricevitore effettivo, senza dedurre la precisione dal prefisso.

Recupero della registrazione dopo una posizione stimata. Un RMC
con modalità M, E, S o N interrompe ancora il tratto valido. Se un GGA
è già in memoria con ora del giorno strettamente maggiore, resta disponibile
per un RMC valido corrispondente. Restano i controlli di freschezza, ora,
sorgente e coordinate. Non si deduce la data dal GGA e non si conserva
la coppia attraverso un reset UART. A cavallo di mezzanotte un GGA con
ora minore richiede una nuova ricezione.

Prova PC `EARLY_GGA` nello stesso script su `n16r8-nav`. Prima mancava
il punto a 5 s anche con zero scarti della coda. Ora il V1 è identico
al riferimento con punti a 1, 5 e 7 s e interruzione a 3 s. Guida e invii
GATT simulati coincidono. Con `SAME_GGA_TIME` il GGA dello stesso istante
della posizione stimata viene scartato e la registrazione riprende a 7 s.
La sequenza è sintetica. L’ordine delle frasi reali resta da misurare.

Nel profilo `gnss-imu-nav` ogni nuovo fix poteva far ripartire il disegno
prima della seconda metà del fotogramma. Ora, come su N16R8, si completa
la stessa manovra con la geometria iniziale del frame. Cambio vista,
cambio manovra e perdita del fix hanno ancora precedenza.
Da `firmware/os`, `bash tests/console_app_host/nav_link.sh` alimenta
`app_main` anche con nove RMC consecutivi a posizione costante e orari
distinti. Prima nessun frame di guida completato, ora tre in Freccia e
uno in Minimappa per la destra a 56 m, poi guida oscurata. Restano sette
invii accettati dal GATT simulato. Al banco misurare i tempi di completamento
sotto flusso GNSS continuo e verificare separatamente la ricezione radio.

Lo stesso script verifica anche la scadenza senza RMC di perdita fix
(`NAV_SILENCE`). Dopo l’ultimo RMC a 210 ms la minimappa è ferma alla
riga 64. Al giro simulato a 3211 ms il renderer riparte dalla riga zero
e completa solo il frame GPS assente (RGB565, digest `790042e9`).
Questo controlla le bande prodotte da `app_main`. I pixel già inviati
a un pannello possono restare visibili fino alla riscrittura delle righe.

### Demo di un viaggio in un solo avvio simulato

Dalla radice, con Bash, C++17, Python 3 e Pillow, scegliere due nomi nuovi
fuori dal checkout. L'opzione finale è facoltativa.

```bash
bash firmware/os/tests/console_app_host/run.sh --trip-preview ../viaggio.png --trip-gpx ../viaggio.gpx
```

Il banco carica `demo_left.gpx` con `GPX_LOAD 3 LEFT` e avvia a 10 s.
Il PNG mostra REC a 52 m e 45 m dalla svolta, prima e dopo la pressione
breve a 14 s. La demo precedente terminava prima della svolta. Ora passa
per il vertice, prosegue verso ovest e torna alla vista Freccia a 20 s.
I fotogrammi RGB565 completati a 22 e 24 s mostrano TRATTO FINALE a 20 m
e FINE ROTTA con REC. Solo lo STOP esplicito a 26 s chiude il viaggio.

Sul V1 finalizzato senza scarti, `report_gnss_coverage_v1.py --gap-ms 3000
--distance` misura 130,52 m campionati e 12 s tra i sette punti (11–23 s)
in una finestra di 16 s. Il GPX esportato contiene un segmento e le stesse
sette posizioni fino al termine. Restano da provare pulsante, ricevitore,
pannello e microSD reali.

Nel caso `reverse` di `bash tests/console_app_host/run.sh` da `firmware/os`,
la demo GPX supera la svolta a sinistra con due fix a ovest (17 e 19 s)
e ripercorre il ramo iniziale verso sud (21 e 23 s). Prima tornavano
la freccia sinistra e le distanze 19 e 38 m. Ora il raster RGB565 mostra
VERIFICA POSIZIONE con REC e lo STOP conferma il salvataggio senza scarti.
La sessione GPX considera superata una svolta solo dopo due proiezioni
consecutive univoche strettamente oltre il vertice. Una nuova rotta
pubblicata azzera questa memoria. La demo incorporata resta ripetibile.
La prova sintetica non determina il senso di marcia reale, non verifica
la precisione su strada e non introduce ricalcolo.

La suite host esegue anche la variante con RMC V a 19 s durante la svolta.
Prima il cambio vista a 20 s riavviava il disegno dalla prima riga,
lasciando 45 m e parte della mappa sotto ATTESA. Le due viste in attesa
hanno gli stessi pixel, quindi ora il renderer finisce la banda inferiore
e completa ATTESA GPS con REC. Al nuovo fix segue il tratto finale a 20 m,
poi FINE ROTTA con REC fino allo STOP. Il V1 contiene sei punti e un
marcatore senza fix, zero scarti. Con `--gap-ms 5000` i 4 s fra i punti
non bastano da soli a separare il GPX. Il marcatore produce due segmenti
(4 + 2 punti), 49,312 m e 8 s osservati entro i segmenti. Questi valori
riguardano la simulazione, senza stimare il tratto mancante o i tempi LCD.

Dopo STOP la fascia REC mostra `SALVO...` finché il worker finalizza.
Prima la fascia tornava subito vuota. Ora si libera al successo senza
scarti. Se STOP precede il primo punto e il worker conferma `empty`,
compare `0 PUNTI` senza creare un file. `NO FILE` resta per il fallimento
e `PARZIALE` per un viaggio salvato con scarti. Per la
conferma usare la risposta USB finale. Se il display è lento la fase
transitoria può terminare prima che la banda sia visibile.

Da `firmware/os`, `bash tests/console_app_host/run.sh` prova START,
STOP prima del primo punto e un nuovo viaggio salvato senza scarti.
Prima la fascia RGB565 del viaggio vuoto era identica a quella del
rename fallito (CRC32 `45edfde1`). Ora vale `3a49c608` nelle due viste.
Resta da verificare la leggibilità sul display fisico.

Su PC `tests/console_app_host/mark.py` confronta i pixel di entrambe le
viste nei giri 12–21 prima dell’errore o dell’esito parziale e al giro 28
prima del successo. Sul pannello simulato con minimappa fissa il passaggio
richiede una banda in più (40 anziché 39 nella sequenza completa).
Verificare su scheda la visibilità durante una chiusura lenta.

## Finalizzazione V1 e lunghezza del file

Prima della chiusura e della rinomina, il writer confronta la dimensione
del file aperto (`fstat`) con quella prevista da intestazione, conteggio
e dimensione dei record. Se la dimensione manca o differisce, il viaggio
resta `.part` e la console segnala `gnss_trip_write_failed`.
Il controllo non rilegge i dati e non scopre alterazioni a parità di
lunghezza. Verificare sempre il CRC sulla copia prima di usarla.

In `tests/run_bench_host.sh` il caso `SD_SPACE=short` di `app_main` simula
un byte mancante al momento della riscrittura dell’intestazione. Prima
risultavano salvati 243 byte su 244. Ora il file precedente resta intatto
e il viaggio successivo coincide con il controllo. Su PC la CLI di recupero
ha rifiutato la copia troncata senza creare GPX. Il viaggio successivo
ha prodotto 31 punti GPX da 32 record V1. Restano da verificare su scheda
la dimensione riportata da FatFS e la persistenza dopo chiusura.

## Consultare i viaggi da USB

Il worker aggiorna lo spazio libero FAT solo se al controllo il registratore
asincrono è libero. Dopo START rinvia la richiesta anche in attesa del
primo punto, durante le pause GPS e fino al consumo dell’esito. Una lettura
FAT già iniziata prima della richiesta può ancora ritardare il worker.
Il sync periodico resta attivo. Per controllare lo spazio usare
`STORAGE_CAPACITY` prima del viaggio o dopo la chiusura e il successivo
aggiornamento della cache. Da 3000 ms di età il campione risulta `stale`.
`STORAGE_INFO` continua a restituire la cache senza indicarne l’età.

Prova PC in `firmware/os` con `bash tests/run_bench_host.sh`, caso
`TRIP_QUIET` di app_main. Prima il worker chiamava `esp_vfs_fat_info`
anche a 11 s, subito dopo START. Ora aggiorna la cache a 10 e 16 s
senza interrogarla fra START e STOP (15 s). Nel confronto PC le risposte
USB e il file V1 sono identici, con due record, CRC valido e zero scarti.
Sul banco resta da misurare
il costo effettivo di FAT e sync sulla microSD scelta.

ESP-IDF 5.4.1, margini della partizione app in byte dopo la modifica

- `gnss-sd-async` 299472
- `gnss-sd-nav` 294768
- `n16r8-async` 254080
- `n16r8-ble` 110016
- `n16r8-nav` 102288
- `n16r8-gpx` 89904
- `n16r8-lcd` 77744

Con microSD montata, dopo la chiusura della registrazione inviare
`GNSS_TRIP_LIST` sulla console USB. Il comando usa il worker SD anche in
`n16r8-async`, `n16r8-ble` e `n16r8-nav`, senza richiedere l’import GPX.
Resta disponibile in `n16r8-gpx` e `n16r8-lcd`.

In `firmware/os`, `bash tests/console_app_host/run.sh` (caso `NAV_TRIPS`)
prova `GNSS_TRIP_LIST DETAIL` su `n16r8-nav`. Durante la registrazione
risponde `gnss_trip_busy`. Dopo `saved` la stessa richiesta restituisce
il file V1 appena chiuso (tre fix e un marcatore senza fix). La prova
confronta i byte con quelli del viaggio di riferimento senza consultazione.
Restano da misurare sul banco tempi FAT e margine di stack del worker.

Sui profili di banco N16R8, se il terminale invia i caratteri uno alla
volta, Backspace (BS o DEL) elimina l’ultimo carattere prima di Invio.
Non viene aggiunto eco USB. Restano 95 byte per riga, correzioni incluse.
Backspace a riga vuota invalida la riga. Dopo timeout, errore o superamento
del limite, terminare la riga e riscriverla interamente.
Il caso `EDIT_TRIPS` corregge due refusi di `GNSS_TRIP_LIST DETAIL` fra
letture UART successive. Confronta risposte e file V1 con la digitazione
senza errori. Verificare al banco quale byte trasmette il terminale.

Dopo `{"trip_list":"queued"}` attendere le righe come
`{"trip_v1":"gnss_0.bin","records":5}` e infine
`{"trip_list":"done","rejected":0}`. L’ordine è quello della directory.
Per distinguere punti e interruzioni, usare invece `GNSS_TRIP_LIST DETAIL`.
La stessa scansione aggiunge a ciascuna riga verificata `fixes` (qualità
diversa da zero) e `no_fix_markers` (qualità zero). La somma dà `records`.
Il caso sintetico da 18 record in app_main contiene 16 posizioni e due
marcatori in blocchi di lettura diversi. Il conteggio non espone coordinate
e non rileva eventuali pause prive di marcatore. Senza DETAIL la risposta
resta invariata.

Per la durata osservata inviare ad esempio `GNSS_TRIP_LIST DETAIL 1000`.
Lo stesso parametro in millisecondi va passato a
`python3 tools/report_gnss_coverage_v1.py FILE --gap-ms 1000` da `firmware/os`.
La soglia è esplicita (1–2147483647), senza valore predefinito.
`observed_ms` somma solo gli intervalli tra punti consecutivi nello stesso
segmento, come `same_segment_point_intervals_ms` sul PC. Un marcatore
interrompe la sequenza. `long_intervals` conta tutte le coppie di record
adiacenti oltre soglia, anche con marcatori, quindi i due conteggi possono
sovrapporsi. `segments` conta le sequenze di posizioni. La durata non
indica tempo in movimento o durata totale del viaggio.

Senza coppie utilizzabili la console restituisce `observed_ms: null` con
`coverage: insufficient` invece della somma vuota del PC. Con cronologia
ambigua o punti non supportati restituisce `null` con `coverage: invalid`.
La scansione riusa i blocchi del worker, senza riaprire i file.
Il test host confronta le righe USB con il riepilogo PC anche al passaggio
dell’uptime per zero. Su scheda restano da verificare tempi e stack.

Per aggiungere la distanza orizzontale campionata inviare
`GNSS_TRIP_LIST DETAIL 1000 DISTANCE` (su PC aggiungere `--distance`).
Solo questa variante calcola gli archi sferici in doppia precisione,
sulle stesse coppie della durata. `observed_distance_m` è espresso in
metri con tre decimali, senza garanzia di precisione fisica o di percorso
totale. `partial` segnala marcatori o intervalli oltre soglia,
`observed_only` indica i soli tratti osservati. Zero è possibile con punti
coincidenti. Con dati insufficienti o invalidi la distanza è nulla (`null`).
In app_main su PC i tratti sintetici di 0,001° e 0,002° all’equatore
danno 333,585 m, escludendo la perdita di fix e la pausa di 1001 ms.
Restano da misurare i tempi di scansione su microSD.

Per confrontare in una sola scansione i viaggi dopo il riavvio, da
`firmware/os` usare su una copia locale della directory dei log:

```sh
python3 -B tools/audit_log_directory_v1.py ./logs --trips --gap-ms 1000 --distance
```

Usare la stessa soglia del comando USB. Solo per i GNSS finalizzati e
verificati l'opzione aggiunge `coverage` e `observed_distance_m`, calcolati
dal riepilogo V1 esistente. Un singolo punto dà `null`, due punti coincidenti
nello stesso segmento possono dare zero. I file `.part` restano separati,
anche se consultabili. Con voci pendenti, invalide o illeggibili il comando
restituisce 1 e conserva le righe valide. Su PC la prova integrata confronta
per nome i segmenti, la copertura e la distanza con le risposte di `app_main`.

Il numero nel nome è un uptime che può ripetersi dopo il riavvio.
Usare il nome completo, compreso l’eventuale suffisso, per selezionare il
file nella copia della scheda sul PC.

Il worker legge solo i candidati GNSS in `logs`. Per la lista semplice e
`DETAIL` senza soglia legge fino a quattro blocchi dello stesso file per
passaggio, riusando il buffer da 16 record. Con soglia esplicita mantiene
un blocco per passaggio per limitare il lavoro sui tempi e sulle distanze.
Esclude i `.part` e conta in `rejected` i candidati vuoti o
non conformi per intestazione, lunghezza o CRC V1. La verifica non
certifica la continuità GPS. Con `trip_list_io` o senza `done` l’elenco
è incompleto. Il tempo di lettura cresce con i dati presenti. Registrazione,
finalizzazione e import GPX escludono la consultazione. Se occupato,
attendere il completamento e ripetere esplicitamente il comando.

Se un file occupa il percorso della directory `logs`, la registrazione
fallisce e `GNSS_TRIP_LIST` restituisce `trip_list_io`. In ESP-IDF 5.4.1
FatFS restituisce `FR_NO_PATH` anche in questo caso e il VFS lo traduce
in `ENOENT`. Prima il comando segnalava un elenco vuoto completo. Ora
il worker verifica con `stat` solo questo errore di apertura. Se anche
`stat` conferma l’assenza del percorso, resta valido l’elenco vuoto.
La prova PC `NAV_TRIPS` in `app_main` simula la traduzione FAT su
`n16r8-nav`, ripete la richiesta e confronta il contenuto del file.
Sul banco verificare la risposta del VFS con una scheda di prova.

Se l’apertura di un singolo viaggio restituisce `EACCES`, il worker
continua a verificare gli altri file. ESP-IDF 5.4.1 traduce così sia
`FR_DENIED` sia `FR_LOCKED` in `components/fatfs/vfs/vfs_fat.c`.
Il file inaccessibile non viene classificato come corrotto. Le righe
verificate restano consultabili ma la scansione termina con `trip_list_io`.
Gli altri errori di apertura, incluso `EIO`, interrompono subito la scansione.
Ripetere `GNSS_TRIP_LIST` dopo aver risolto la causa.
Su PC `tests/console_app_host/run.sh` prova entrambi gli errori in
`app_main` e una seconda richiesta riuscita nella stessa sessione,
confrontando i byte di due viaggi prima e dopo. Il blocco effettivo
di un file su scheda resta da verificare al banco.

Il worker confronta la dimensione del file aperto con quella dichiarata
dall’intestazione V1 prima di leggere i blocchi. Se la dimensione manca,
prosegue con la verifica sequenziale. La corrispondenza non sostituisce
i controlli di CRC e fine file. In ESP-IDF 5.4.1 FatFS usa `f_size` per
`fstat`. Un archivio valido lungo può comunque tenere occupato il worker.

Prova PC da `firmware/os` con `bash tests/console_app_host/run.sh`.
Nel caso VERIFY_LIST con 500 record dichiarati e un byte mancante,
prima anche il secondo START era respinto. Ora la lista termina prima
della seconda richiesta esplicita. Il viaggio successivo contiene i fix
a 16, 17 e 18 secondi simulati, senza scarti né modifiche ai file precedenti.
Questi istanti non misurano il tempo di accesso alla scheda.

Nella stessa prova, per 513 record validi la lista semplice richiede
9 passaggi sui dati anziché 33, esclusi i passaggi sulla directory.
Prima il secondo START trovava ancora il worker occupato. Ora il viaggio
successivo coincide byte per byte con quello di riferimento. Alterando
l’ultimo byte del file lungo, la lista lo scarta senza pubblicarne una riga.
Il limite riguarda il numero di letture, senza garanzie di latenza.
Misurare sul banco il tempo massimo per passaggio e il margine stack SD.

Da `firmware/os`, `bash tests/console_app_host/run.sh` usa il writer reale
su filesystem temporaneo e verifica anche due viaggi, scarti, conflitti
e conservazione dei byte. Restano da misurare durata e margine di stack
del worker su scheda con una microSD popolata.

## Controllo GPX e LCD su PC

Se nello stesso ciclo arrivano una pressione breve e una scelta USB,
`app_main` applica prima il gesto già rilevato e poi la vista esplicita.
Prima la conferma `minimap` poteva essere seguita da un fotogramma Freccia.
Il caso `SAME_VIEW` in `bash tests/run_bench_host.sh` (da `firmware/os`)
combina i due ingressi al ciclo 9 e confronta con il solo pulsante
le indicazioni, i digest RGB565 e il file V1. Il doppio clic conserva
la sequenza di selezione itinerario. Resta da provare sulla scheda
la corrispondenza fra comando, tasto e pannello.

Per cambiare vista senza pulsante durante la guida locale usare
[`NAV_VIEW MINIMAP` o `NAV_VIEW ARROW`](OMNIRIQ_NAV.md#comando-locale-della-vista).
Anche con itinerario compilato (`n16r8-nav`) la scelta USB agisce sulla
sessione di guida in RAM. Per provarla senza pulsante, inviare
`NAV_VIEW MINIMAP` prima del primo fix. La prova host `USB_DEMO_VIEW`
confronta la manovra a 56 e 38 m, gli eventi GATT simulati e i byte V1
con la vista Freccia e controlla il fotogramma RGB565 a 38 m.
Resta da verificare la console sulla scheda.

Da `firmware/os`, `bash tests/console_app_host/run.sh` confronta i digest
RGB565 di USB e pulsante sulla stessa svolta a sinistra a 67 m, con
selezione ripetuta, argomento errato e cambio dopo scadenza del fix.
Su PC il confronto integrato ha dato la stessa progressione da 54 a 38 m
e da 0 a 29% di arco. Restano da verificare tempi e resa sul pannello.

La [vista iniziale del banco](OMNIRIQ_NAV.md#comando-locale-della-vista)
è configurabile con `CONFIG_MOTOLINK_BOOT_MINIMAP` (default disattivato).
Da `firmware/os`, `bash tests/console_app_host/run.sh` confronta le sequenze
RGB565 di `app_main` con e senza pressione breve rispetto alle viste di
riferimento. Nel confronto PC integrato con i medesimi ingressi le chiamate
GATT simulate e i byte V1 restano identici. Sul banco verificare la prima
vista con posizione associata e il ritorno alla scelta compilata al riavvio.

Dalla radice su Linux con Python 3 e C++11, senza ESP-IDF o scheda,
eseguire in Bash con la traccia sintetica inclusa.

```bash
(
  set -eu
  cd firmware/os
  out=$(mktemp -d)
  python3 -B tools/preflight_gpx.py tests/demo_track.gpx --turn 2:straight --turn 3:right
  python3 -B tools/prepare_bench_gpx.py tests/demo_left.gpx "$out/DEMO.GPX" --turn 3:left
  python3 -B tools/lcd_pattern.py "$out/frame.rgb565"
  python3 -B tools/lcd_pattern.py --check "$out/frame.rgb565"
  echo "$out"
)
```

Il [controllo multi-manovra](OMNIRIQ_NAV.md#controllo-offline-di-più-manovre)
restituisce `usb_command: null`. La [copia DEMO.GPX](OMNIRIQ_NAV.md#preparare-demogpx-su-pc)
è un esempio distinto per l’unica manovra USB supportata, `GPX_LOAD 3 LEFT`.
Per la prova sinistra usare `demo_left.gpx`, che procede verso nord e
poi verso ovest al terzo punto. La traccia condivisa `demo_track.gpx`
prosegue verso est. Il test host `bench_route_session_test.cpp` controlla
la geometria, il fix nuovo, la freccia sinistra a 84 m e la minimappa
di avvicinamento fino alla svolta.

Su PC con Pillow, da `firmware/os`, salvare il confronto sintetico
delle due viste in un nuovo PNG esterno al checkout.

```bash
out=$(mktemp -d)
python3 -B tools/preflight_gpx.py tests/demo_left.gpx --turn 3:left --both-views \
  --preview "$out/left.png" \
  --rmc '$GNRMC,120001,A,4500.015,N,01000.000,E,1,0,230324*00' \
  --rmc '$GNRMC,120002,A,4500.036,N,01000.000,E,1,0,230324*02' \
  --rmc '$GNRMC,120003,A,4500.051,N,01000.000,E,1,0,230324*02'
echo "$out/left.png"
```

I pixel 240×240 del renderer mostrano 84, 45 e 17 m. La minimappa
termina al punto della manovra. Con `--turn 2:straight --turn 3:left`
e un altro file di uscita si vede prima dritto a 28 m e poi sinistra
a 45 m. Anche la build ESP-IDF 5.4.1 accetta entrambe le istruzioni
con `bash tools/build_bench_matrix.sh n16r8-nav --gpx tests/demo_left.gpx --turn 2:straight --turn 3:left`.
Questa strada incorpora la traccia in compilazione. Il GPX su microSD
contiene solo geometria. Per più manovre senza ricompilare serve decidere
come fornirle esplicitamente e associarle alla copia corretta. Nessuna
direzione viene dedotta dalla geometria. `GPX_LOAD` resta a manovra singola.

**Proposta da decidere per la microSD.** Preferire un file manovre separato
per ogni GPX preparato, così il lettore della geometria può restare invariato.
Verificare SHA-256 dei byte esatti del GPX, numero di punti, indici crescenti
in intervallo e direzioni esplicite ammesse. Una riscrittura del GPX richiede
un nuovo abbinamento. Il digest rileva scambi accidentali, senza autenticare
la fonte. In alternativa GPX 1.1 consente `extensions` con namespace esterno
nei punti. Un solo file riduce gli scambi, ma il lettore di banco richiede
punti autocontenuti e altri editor possono perdere le estensioni.
Restano da approvare versione, associazione allo slot, convenzione degli
indici e gestione di dati assenti o discordanti. In caso di dubbio si propone
di conservare la rotta attiva. Nessuna delle due opzioni è abilitata.

A registratore fermo inviare `GPX_LIST`. Attendere `gpx_list=queued`,
le dieci righe JSON con `gpx_slot` e `status`, poi `gpx_list=done`.
Lo slot 0 indica DEMO.GPX. Il worker apre solo i dieci nomi previsti
in lettura. `compatible` conferma il parsing e la manovra di banco al
punto 3, senza attestare percorribilità o correttezza della direzione.
`invalid` indica contenuto letto ma incompatibile, `missing` un file assente
e `unverified` un controllo ostacolato da errori di risorse o I/O.
Senza `done` l’elenco è incompleto. La prova host `GPX_LIST_TEST`
in `tests/console_app_host/run.sh` verifica anche che la lista non attivi
una rotta, che l’import esplicito rilegga il file e che un errore conservi
l’indicazione precedente. Durante la registrazione la lista restituisce
`gpx_busy`. Restano da misurare i tempi su microSD fisica.

Per scegliere fra più copie senza ricompilare, preparare un secondo file
con lo stesso strumento indicando come destinazione `DEMO1.GPX` e usare
`GPX_LOAD 3 LEFT 1`. Sono disponibili le [posizioni da 1 a 9](OMNIRIQ_NAV.md#import-usb-sperimentale-su-gnss-sd-nav)
nei profili sperimentali `n16r8-gpx`, `n16r8-lcd` e nel banco locale GPX.
Senza numero si torna esplicitamente a `DEMO.GPX`. La prova host
`GPX_SLOTS` in `tests/console_app_host/run.sh` passa da 67 a 90 m,
mantiene la seconda rotta con file invalido o assente e torna a 67 m.
Resta da provare su microSD fisica il passaggio tra file.

Sui profili N16R8 con montaggio asincrono, se il primo montaggio
fallisce, il worker `gnss_sd` pubblica `mount_failed` e termina con
`vTaskDelete(nullptr)`. Prima restava in attesa con uno stack configurato
di 4096 byte e si risvegliava ogni secondo. Nessun viaggio o lavoro SD
è ammesso prima del montaggio. Nessun nuovo tentativo automatico.
Dove disponibile, `BENCH_STACK_SD` restituisce `null` finché il montaggio
non è confermato. La prova host `COLD_SD=missing` controlla la richiesta
di terminazione e le interrogazioni USB. Il montaggio lento riuscito
mantiene il worker. Sul banco verificare il recupero effettivo della
memoria dopo l’esecuzione del task idle di FreeRTOS.

In `n16r8-lcd`, `app_main` richiede il worker microSD prima di preparare
il pannello opzionale, senza attendere il montaggio. In
`firmware/os/tests/console_app_host/run.sh` la prova `ONE_WORKER` consente
una sola creazione fra i due task. Prima partiva solo il display. Ora
il display segnala `task_create_failed`, il viaggio si salva senza scarti
e il file V1, le indicazioni e gli eventi GATT simulati coincidono con
il riferimento. Sul banco misurare la memoria disponibile all’avvio
con entrambi i task e il pannello reale. La prova PC simula il limite.

La stessa prova controlla che, se il task LCD non parte dopo l’aggancio,
l’IO SPI esclusivo non trattenga callback e contesto del bridge. Prima
restavano registrati. In questo solo punto non è stata inviata alcuna
banda. Il firmware azzera la registrazione tramite ESP-IDF 5.4.1 e
segnala un eventuale errore di rilascio. Pannello, IO e bus restano
al proprietario. Non usare questa procedura per timeout o DMA pendente.

La verifica del [pattern LCD](../firmware/os/ESP_LCD_BRIDGE.md#first-panel-check-before-enabling-the-bridge)
controlla i byte generati sul PC. Restano da verificare sul pannello colori e orientamento.

Dopo l’ultima svolta il quadrante distingue il [tratto finale](OMNIRIQ_NAV.md#fine-della-rotta-locale)
dall’attesa di una posizione affidabile. Da `firmware/os`, `bash tests/run_bench_host.sh`
riproduce in `app_main` la sequenza sintetica `FINAL_LEG` con `demo_track.gpx`.
Nel caso sintetico il fotogramma RGB565 passa da `b5eb5eb9` (solo testo)
a `aee097f9` (tratto finale con distanza residua), prima di `b0c9d659` (fine rotta).
Sul percorso ad anello i fix sintetici danno 23, 8 e 4 m, senza freccia o arco.
La distanza sparisce se la posizione non è più associata.
Il replay controlla anche entrambe le viste su un anello. Al banco resta da
verificare se il ricevitore fornisce un fix interno su segmenti finali corti
e se il testo è leggibile sul pannello.

## Primo banco n16r8-nav con una cattura USB

**Riavvio advertising dopo disconnessione.** Il termine di 5 s decorre
dalla richiesta GAP nel task di bordo. L’eventuale unico secondo tentativo
condivide la stessa scadenza. In `bash tests/run_bench_host.sh` da `firmware/os`,
il caso `ADV_DELAY` attraversa `app_main` con ingresso nel ciclo a 3000 ms,
richiesta a 3250 ms e conferma a 8000 ms. Prima lo stack era già stato
spento dopo soli 4750 ms. Ora la nuova sottoscrizione permette di accodare
il campione a 9000 ms nell’API simulata. Restano da verificare al banco
la visibilità radio dopo il distacco e la ricezione su iPhone con la
procedura seguente.

Da `firmware/os` usare il manifest privato della build attesa e il suo
commit completo. Salvare in un solo JSONL le sole risposte dei comandi
seguenti, una per riga, senza eco o log. Usare lo stesso avvio della scheda.

1. Acquisire quattro gruppi in ordine. Partire con la sottoscrizione attiva,
   ripetere prima di disconnettere il telefono, poi durante la disconnessione,
   infine dopo riconnessione e nuova sottoscrizione. Lasciare passare nuovi
   campioni tra gruppi. Non riavviare la scheda.
2. Per ogni gruppo inviare in ordine `BENCH_BOOT`, `BENCH_INFO`,
   `BENCH_IMU_GROUP`, `BENCH_STACK`, `BENCH_BOOT`. Omettere solo
   `BENCH_STACK` nel secondo gruppo. Il comando di banco raggruppa quattro
   risposte nella stessa iterazione di app_main, senza avviare letture
   del sensore. Conservare tutte le righe. Con le immagini precedenti usare
   al suo posto `IMU_POLL_STATS`, `IMU_STATS`, `IMU_NOTIFY_STATS`,
   `IMU_POLL_STATS` insieme. Se i contatori cambiano fra le due letture,
   ripetere la cattura.
3. Verificare le 31 risposte senza dividerle in file o aggiungere marcatori.

```sh
python3 -B tools/bench_manifest.py n16r8-nav "$COMMIT" manifest.json --usb-cycle cattura.jsonl
```

`verified` indica evidenza coerente per la singola voce, `failed` un controllo
fallito e `unknown` prove insufficienti. Il codice 0 riguarda solo le verifiche
USB senza file aggiuntivi, 1 indica risultati mancanti o negativi, 2 un errore di input o manifest.
Nei cicli USB con marcatori, un numero di tentativi IMU incompatibile con
il periodo minimo di 100 ms lascia la riconnessione non verificata. Il
controllo usa gli estremi esterni delle finestre e non misura la cadenza fisica.
Il gruppo conserva i contatori al momento della richiesta. Se la lettura
IMU è già dovuta, app_main la esegue prima di stampare il gruppo, una sola
volta nel giro. Il GNSS è già stato servito da board_update. In
`bash tests/console_app_host/run.sh` un ritardo sintetico di 250 ms alla
prima stampa aggiungeva 250 ms alla lettura IMU del giro, ora aggiunge
0 ms. Il test confronta le quattro righe di ogni gruppo con i comandi
singoli. Una riga mancante rende la cattura inconcludente, da ripetere
senza ricostruire i contatori.

L’uscita resta sincrona. Una FIFO piena può ancora ritardare il giro
successivo e le stampe precedenti al gruppo possono ritardare quello
corrente. UART0 a 115200 senza controllo di flusso non dimostra che un
lettore PC lento blocchi la scheda. Al banco confrontare intervalli fra
poll IMU e scarti GNSS con e senza cattura, controllando le righe perse
anche lato PC.
La memoria riguarda la coerenza dei minimi di stack principale e heap interno.
Controllare separatamente `zero_minimum` e i cali in byte. Nessuna soglia
di sicurezza è certificata. La ricezione iPhone richiede una prova indipendente.
**Limite della trasmissione del gruppo.** In ESP-IDF 5.4.1 UART0 ha
buffer TX software disabilitato. Il VFS predefinito attende spazio nella
FIFO (`esp_driver_uart/src/uart_vfs.c`). `uart_tx_chars` prende il mutex
con `portMAX_DELAY` e il livello HAL copia al massimo lo spazio disponibile.
Il primo gruppo della prova PC occupa 356 byte con LF. La FIFO S3 è di
128 byte. Senza svuotamento, una sola scrittura lascerebbe almeno 228
byte in sospeso, oppure tutti i 356 a FIFO piena. Il test in
`tests/console_app_host/summary.py` passa al validatore anche le catture
con 0 o 128 byte del gruppo seguiti dalle risposte successive. Entrambe
sono respinte. Non è una misura della velocità USB.

Una coda dedicata al solo gruppo permetterebbe a `BENCH_STACK`, agli esiti
del worker o ai log di inserirsi fra i frammenti. Prima di abilitare TX
asincrono decidere come serializzare tutte le uscite UART0 e cosa fare
a coda piena. Nessuna coda o task aggiunto. Nel frattempo, dopo una stampa
lenta, `IMU`, `IMU_HEALTH` e `BENCH_MODULES` valutano la freschezza IMU
all’esecuzione di ciascun comando. Nel test app_main, a 250 ms simulati
il campione è scaduto e una lettura successiva lo rende di nuovo disponibile.

In `app_main` il controllo dei 100 ms usa lo stesso istante della lettura
IMU. Con `IMU_DUE` nel test integrato, il ciclo inizia a 6090 ms dopo una
lettura a 6000 ms. Al termine del lavoro di bordo sono trascorsi altri
10 ms. Prima il successivo invio simulato avveniva a 8000 ms. Ora GATT
accetta anche il campione a 6100 ms. La prova confronta il V1 con
`FAST_FIX`. Verificare la cadenza effettiva sulla scheda sotto carico.

Il timestamp IMU è l’uptime all’inizio della lettura del driver.
In `firmware/os`, `bash tests/console_app_host/run.sh` confronta due pause
di 250 ms nel ciclo di app_main. Con `BEFORE_IMU` la pausa precede la
lettura. Prima l’API GATT simulata passava da 6000 a 8000 ms. Ora riceve
anche il campione a 7250 ms. Con `IMU_PAUSE` la pausa è interna alla
lettura e il dato scaduto resta escluso. Il file V1 coincide con il
controllo in entrambi i casi. Resta al massimo un poll per ciclo.
Questo non misura l’istante fisico di conversione del BMI270, il tempo
di trasmissione radio o la ricezione sul telefono.

Per confrontare anche i valori esportati prima e dopo la riconnessione,
aggiungere `--phone-values prima.hex dopo.hex` allo stesso comando.
Usare un valore di notifica esadecimale per riga, con variazioni degli assi
in ciascuna fase. Confrontare `phone_values.packets` (prima, dopo) con
`gatt_accepts.before` e `gatt_accepts.after`. Il codice 1 segnala anche
file mancanti o incoerenti con i conteggi o gli intervalli di uptime.
`consistent` verifica la compatibilità dei dati. La provenienza resta
da verificare sul telefono e `iphone_receipt` rimane `unknown`.
Non pubblicare catture o manifest.

## Aggiornamento del 19 dicembre 2026 · ramo di banco

La baseline corrente è in [roadmap](roadmap.md). Le note del 9 dicembre sotto descrivono master. Il banco usa `firmware/os`. App e API sono verificate separatamente sui branch indicati nella roadmap. Nessuna integrazione end-to-end dimostrata.

Per ripetere le prove seguire il README. La suite PC include 120 cicli simulati, 512 punti di rotta, quattro pause del worker SD e quattro riconnessioni BLE. Sono attese 111 notifiche accettate dall’API simulata e due segmenti da 25 punti. L’assenza di ricezione fisica verificata rimane un limite. Con IDF attivo, `bash firmware/os/tests/bench_images.sh` confronta i due profili sul commit HEAD e rifiuta manifest e immagini scambiati. BENCH_INFO riporta il digest ELF, distinto dall’hash del .bin.

Per [confrontare i tempi USB con il file V1](OMNIRIQ_TIME.md), conservare
le risposte nell’ordine ricevuto. Se il salvataggio termina fra `draining`
e il successivo `BENCH_BOOT`, acquisire anche il marcatore finale.
Il controllo offline accetta entrambi gli ordini verificati su PC e richiede
sempre la continuità dell’avvio USB. Se le finestre dei poll IMU non
ammettono un ordine non decrescente, il confronto resta inconcludente.
Usare una cattura senza rollover. I marcatori non identificano l’avvio del
file V1 né certificano la provenienza delle singole righe intermedie.

Banco PC, registrazione ed [export GPX](OMNIRIQ_DATA.md). In una copia della prova integrata con soli GGA senza posizione ai giri 51–58, dopo il fix a 49 s la guida si nasconde alla scadenza. V1 contiene un marcatore a 53 s e riprende a 59 s, senza scarti. Con `--gap-ms 30000` risultano 50 punti in due segmenti. Con `--output viaggio.gpx` il nome finale compare solo dopo la chiusura del temporaneo. Test CLI su Linux con copia interrotta, destinazione esistente o creata durante la copia. Stessa pubblicazione per il recupero incompleto. Windows e interruzione di corrente non collaudati. Nessuna modifica alla politica di registrazione o ai formati.

Un RMC tardivo può tenere attivo il ricevitore senza aggiornare la posizione associata alla rotta. Ora anche FINE ROTTA e FUORI ROTTA rispettano la scadenza della guida. In `python3 -B tests/gpx_demo_test.py` da `firmware/os`, dopo l’arrivo e un RMC arretrato, a 3001 ms dall’ultima associazione le due viste mostrano VERIFICA POSIZIONE. Un nuovo avvicinamento confermato ripristina FINE ROTTA. Prova su PC con renderer RGB565, senza misure sul pannello.

Se RMC V e un nuovo RMC A arrivano tra due aggiornamenti del quadrante, la perdita esplicita conclude la sequenza temporale precedente anche quando il ricevitore corregge indietro il proprio orologio. In `python3 -B tests/gpx_demo_test.py` da `firmware/os`, il primo fix distante dopo la correzione mostra verifica posizione anziché la freccia precedente. Il successivo fix associato riprende la guida al vertice 3. Il filtro dei messaggi tardivi a segnale continuo resta attivo. Prova sintetica con parser e renderer firmware su PC.

Nel test PC `GPX_DISTANT` di `tests/console_app_host/run.sh`, il worker prepara la rotta e solo il ciclo principale la attiva. Il fix già letto al giro 6 non può contribuire alla deviazione sul nuovo itinerario. Il primo fix successivo (giro 7) mantiene la verifica posizione e il secondo (giro 8) mostra fuori rotta. Prima l’avviso compariva al giro 7. Il test confronta i digest RGB565, senza simulare accessi paralleli alla sessione o misurare ritardi fisici.

Nel replay PC con `tests/demo_track.gpx --turn 2:left --turn 3:left` il primo arco arriva al 64% a 12 m. La seconda manovra parte da 45 m e 0%. Dopo un RMC invalido il quadrante nasconde la guida e riprende sulla seconda a 34 m e 24%. Nessuna modifica al calcolo della progressione.

Al primo avvio, confrontare il quadrante con il campo GNSS di `BENCH_MODULES`
nel profilo integrato. Prima sia il fallimento di UART1 sia l'attesa del fix
mostravano ATTESA GPS. Ora `init_failed` mostra GUIDA NON DISP. e START
risponde `gnss_unavailable` senza creare file. Con `uart_no_current_fix`
resta ATTESA GPS. Il silenzio della UART avviata non identifica la causa
fisica e non prova che manchi il ricevitore.

Da `firmware/os`, `bash tests/console_app_host/run.sh` confronta i fotogrammi
RGB565 dei due avvii simulati in `app_main`. Con UART funzionante verifica
la svolta a destra a 38 m e il V1 salvato senza scarti. In entrambi i casi
verifica le prime 11 accettazioni GATT simulate. Restano da verificare
ricevitore, pannello, microSD e ricezione sul telefono al banco.

La regressione `FIX_EXPIRES_DURING_READ` in `bash tests/console_app_host/run.sh` (da `firmware/os`) simula un ultimo fix a 7 s e una lettura IMU che termina a 10.001 ms dall’avvio. Prima la guida e il LED usavano ancora l’ora di inizio ciclo. Ora valutano insieme la freschezza dopo l’acquisizione. Il test controlla il LED, il fotogramma RGB565 senza fix e il file V1 identico al controllo. Sul banco resta da misurare il tempo fino alla visualizzazione sul pannello.
Nel profilo di guida, ogni comando USB valuta il fix al momento della richiesta. Nello stesso test, prima di `BENCH_IMU_GROUP` la console riporta 1,85 km/h, ora e qualità GGA. Dopo la lettura simulata nello stesso lotto, prima della correzione questi dati risultavano ancora correnti. Ora `DISPLAY_STATUS` restituisce velocità nulla (`null`), `GNSS_TIME` restituisce `unavailable` e `GNSS_QUALITY` restituisce `no_current_fix`. I tempi di START e STOP restano invariati. Da verificare sul banco con console e sensore reali.


Per verificare la direzione nel log di banco, da `firmware/os` eseguire `bash tests/console_app_host/run.sh`. Con la rotta compilata da `tests/demo_track.gpx --turn 3:straight`, `app_main` ora indica `DEMO route straight 84 m` e poi `straight 67 m` sui fix validi. Prima scriveva `none` anche con la freccia diritta. Il test confronta il digest RGB565 a 84 m con il replay della stessa manovra e verifica `none 0 m` alla perdita del fix. Prova PC, senza modifiche al quadrante o al comando USB di importazione.

Nel banco integrato, un RMC con stato A e modalità manuale (M) faceva avanzare
la svolta da 56 a 38 m anche senza una misura GNSS. Ora M ed E (stima)
vengono respinti come S e N. Queste modalità interrompono la continuità V1
senza incrementare il contatore dei messaggi V. Gli RMC senza modalità
restano supportati. In `firmware/os`, `bash tests/run_bench_host.sh` confronta
i quattro casi sintetici `RMC_MODE` con un RMC V tramite `app_main` anche
con GGA concorde. Il file V1, le indicazioni e gli invii GATT simulati coincidono
con il controllo. Verificare al banco le modalità emesse dal ricevitore reale.

Se un RMC V non contiene un orario UTC utilizzabile, il firmware scarta
il GGA in memoria perché non può distinguerlo da quello del fix perso.
La prova `NO_VOID_TIME` di `app_main` su PC riproduceva il riuso di
qualità 1 e 4 satelliti alla ripresa. Ora il registratore attende il nuovo
GGA e salva qualità 2 e 12 satelliti. Lo script
`firmware/os/tests/console_app_host/run.sh` confronta byte per byte il V1
e le risposte USB con il caso seguente. Sul ricevitore reale verificare
se l’orario viene omesso durante la perdita del fix.

Nel replay PC `VOID_PAIR` di `app_main`, un RMC V invalida il GGA già ricevuto per lo stesso orario UTC. Al ritorno di RMC A il LED simulato segnala il fix, ma `GNSS_QUALITY` indica `no_matching_gga` e `GNSS_TIME` resta indisponibile fino al nuovo GGA. Dopo il record di interruzione V1 il punto ripreso usa qualità 2 e 12 satelliti, anziché 1 e 4. Resta valido un GGA anticipato per un orario diverso nel flusso ordinario. Da verificare al banco l’ordine effettivo dei messaggi del ricevitore.

La prova PC integrata satura la coda (8 record, 2 scarti), inietta un errore al secondo append e verifica che il viaggio successivo, avviato esplicitamente, coincida byte per byte con il controllo senza guasto. Il primo file fallito resta .part. BLE simulato e navigazione mantengono la sequenza di riferimento. Prima del banco confermare revisione e moduli, poi seguire [la procedura USB](OMNIRIQ_USB.md). Tenere tracce, log e immagini contenenti coordinate fuori da Git.

## Archivio di master · istruzioni storiche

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

Poi ispeziona il branch master e verifica che i file non siano cambiati. Non iniziare dichiarando che MotoLink è già funzionante: la base di codice presente è ancora scheletrica.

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
- Ipotesi storica superata (Advanced €199). Vedere lo scenario di lavoro in apertura.
- Waveify è previsto nell'ecosistema; non promettere streaming finché API, sorgente e diritti non sono chiariti.

## 3. Stato effettivo del repository al 9/12/2026

### App
- app/package.json dichiara React 18.2.0, React Native 0.74.0 e react-native-ble-plx.
- app/src/App.tsx importa React Navigation e Dashboard.
- Dashboard.tsx, FeatureManagerScreen.tsx, SetupWizard.tsx restituiscono placeholder.
- FeatureToggle.tsx e TelemetryCard.tsx sono placeholder; TelemetryCard restituisce un div HTML, non un componente React Native.
- I servizi BLE, FeatureManager, Group, Navigation, Safety, Telemetry e Waveify hanno metodi vuoti o valori fissi.
- @react-navigation/native è importato ma non dichiarato nel manifest app.
- Non è stato individuato un progetto Android/iOS completo nel tree ispezionato.

### API
- api/server.js crea un server Fastify con GET /health.
- api/routes/features.js restituisce catalogo vuoto e risposte statiche per attivazione/disattivazione.
- Non c'è un manifest npm root/API rilevato nel tree.

### Firmware
- firmware/src/main.cpp: setup/loop vuoti.
- motolink/firmware/src/motocan.cpp: frammento di client BLE MotoCAN.
- Il secondo include motolink/motocan.hpp, che non risulta presente nel tree ispezionato.
- Non è stata individuata configurazione di build firmware o una toolchain verificata.
- Esistono quindi due percorsi firmware; non scegliere arbitrariamente quello canonico.

### Test e build
- Non è stata individuata una suite test automatizzata nel tree.
- Non è stata eseguita una build in questa revisione, né generato un APK.
- Qualunque vecchia indicazione di test passati o prototipo funzionante va ricontrollata sul codice corrente prima di essere riutilizzata.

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

**Priorità 1: rendere la app mobile una base realmente avviabile e verificabile.**

Procedi in questo ordine:
1. Ispeziona tutto il tree e identifica eventuali file mancanti o non tracciati rispetto alla configurazione React Native.
2. Decidi con motivazione se React Native 0.74 resta lo stack canonico; non migrare framework senza necessità.
3. Completa manifest e dipendenze: React Navigation, entry point, configurazione Android e iOS, script utili. Non inventare versioni: verifica compatibilità con React Native 0.74.
4. Correggi componenti non React Native (in particolare div in TelemetryCard).
5. Implementa una shell minima navigabile Home / Naviga / Viaggi / Altro.
6. Implementa selettore Core/Advanced persistente e gating corretto.
7. Implementa Demo esplicite per i moduli V1, senza fingere connessioni reali.
8. Aggiungi test automatici per navigazione, gating e stati Demo.
9. Esegui installazione, lint/typecheck/test e build Android; riporta i comandi e gli esiti reali.
10. Aggiorna roadmap e questo HANDOFF con commit, test, blocchi e prossima attività.

Non iniziare con integrazioni cloud, billing o funzioni di sicurezza reali: prima serve una base app funzionante.

## 6. Criteri di completamento del prossimo step

- La app si installa e si avvia in un ambiente documentato.
- Le quattro aree principali sono navigabili.
- Core/Advanced persiste e il gating è testato.
- Ogni modulo previsto ha almeno una Demo esplicitamente marcata.
- Nessun dato Demo viene presentato come dato live.
- Test e build sono riproducibili.
- README, roadmap e HANDOFF descrivono lo stato effettivo.

## 7. Come continuare in una nuova chat

Apri il repository Pietrorocchi21/motolink sul branch master. Leggi AGENTS.md e docs/HANDOFF.md, poi docs/development_os.md. Verifica lo stato reale del codice. Non riscrivere la visione prodotto e non considerare implementate le funzioni che sono solo placeholder. Riparti dalla sezione “Prossima attività concreta”: rendi prima l'app React Native avviabile, con Home / Naviga / Viaggi / Altro, Core/Advanced persistente e Demo esplicite. Prima di modificare, prepara un piano breve basato sui file effettivi; poi procedi con modifiche piccole, test e build verificabili. Aggiorna docs/HANDOFF.md alla fine.

---
Regola di continuità: quando si chiude una sessione di sviluppo, aggiornare questo file con cosa è stato cambiato, commit, test effettivamente eseguiti, problemi rimasti e un singolo prossimo task preciso.


## 8. Verifica CI del Development OS

- Workflow: MotoLink governance checks.
- Run GitHub Actions: #5, ID 48312886162.
- Esito: success; job "Validate project structure and agent skills" completato.
- Step di validazione repository: completato con successo.
- Questo risultato certifica solo presenza file, metadati skill e parsing JSON; non certifica build React Native, test funzionali, firmware o APK.
- Ultima verifica dei file OS: 15 file recuperati correttamente dal branch.

**Prossimo task unico:** audit della configurazione app e completamento della base React Native avviabile su Android, mantenendo l'architettura attuale finché non emergano motivi verificabili per cambiarla.

- Verifica successiva dopo l'aggiornamento dell'handoff/roadmap: run #7, ID 48313035619, conclusione success.
