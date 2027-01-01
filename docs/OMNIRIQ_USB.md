# Primo collaudo USB · n16r8-nav

Procedura da eseguire su banco fermo dopo verifica elettrica e autorizzazione della scheda già predisposta. Nessuna prova fisica eseguita. Usare DevKitC-1 N16R8 v1.1 con la [mappa candidata](OMNIRIQ_GPIO.md), una microSD di prova e un telefono con lettore GATT. Tenere privati dati di posizione e identificativi.

Aprire la console USB-UART0 a 115200 baud, 8N1. Inviare un comando per riga con LF. Tenere aperta la sessione e l’alimentazione USB. Riconnettere soltanto BLE. Per ogni fase annotare **passato**, **fallito** o **non verificato** con evidenza. In caso di reset ripartire da A.

1. **Build e memoria A** — Inviare `BENCH_INFO` e confrontare tutti i 64 caratteri di `elf_sha256` con il report dell’esatta build installata. Se differiscono fermarsi. Salvare `BENCH_STACK` con `task=main`, `min_free_stack_bytes` e `min_free_internal_heap_bytes`. Annotare `GNSS_TRIP_READY` e l’eventuale motivo di indisponibilità.
2. **IMU** — Ripetere `IMU` e `IMU_STATS` a riposo e dopo una lieve inclinazione del banco. Attesi `valid=true`, accelerazioni distinte e incremento di `valid_samples`. Registrare separatamente eventuali aumenti di `gyro_range_drops`.
3. **BLE prima e dopo** — Sul telefono attivare Notify sulla caratteristica IMU del servizio MotoLink definita in `firmware/os/include/motolink/ble.hpp`. Acquisire almeno due frame da 18 byte con timestamp crescente (primi quattro byte little-endian) e accelerazioni distinte dopo inclinazione. Confrontare `IMU_STATS` prima e dopo. `notify_queued` indica solo accettazione locale. Disconnettere BLE, verificare che `valid_samples` continui a crescere, riconnettere e sottoscrivere di nuovo. Ripetere la verifica sul telefono con timestamp successivi. Senza acquisizione sul telefono segnare la ricezione come non verificata.
4. **GNSS** — Ripetere `GNSS_RX`, `GNSS_STATS` e [`GNSS_QUALITY`](#qualità-gga) senza acquisire coordinate. Attesi `rmc_accepted` crescente e `fix_state=current`. Annotare `frames_rejected`. In assenza di copertura segnare il fix non verificato. Il percorso sintetico è vicino all’equatore, quindi un fix locale può non produrre svolte.
5. **SD con BLE sottoscritto** — Solo con `GNSS_TRIP_READY` che restituisce `recorder_ready=true`, inviare `GNSS_TRIP_START`. Dopo `waiting_for_new_fix` attendere nuove posizioni e controllare `GNSS_TRIP_DISPLAY` per `recording`. Verificare che proseguano le notifiche. Inviare una volta `GNSS_TRIP_STOP`. Attendere `saved`, nome file e `dropped=0`. `draining` è transitorio. Scarti, file vuoto o errore non superano la prova. Non togliere alimentazione durante la scrittura.
6. **Memoria B e integrità** — Ripetere `BENCH_INFO`, `BENCH_STACK` e `GNSS_TRIP_READY`. Verificare identità invariata e registratore libero. Per ogni minimo calcolare A meno B in byte. Zero residuo è un allarme. Sono minimi storici del task principale e somma prudenziale dei minimi delle regioni interne, senza misura dello stack del worker. Dopo arresto sicuro verificare una copia del file con `python3 tools/validate_log_v1.py nomefile.bin` da `firmware/os`. Richiedere CRC valido, tipo gnss e record presenti.

Prova PC ripetibile con `bash tests/console_app_host/run.sh` da `firmware/os`. Le due letture simulate comprendono uno zero deliberato per controllare il formato. Il test copre il ciclo e le risposte console, senza misurare risorse fisiche.

## Confronto offline con il file V1

Nei profili asincroni, `gnss_trip_restart_blocked` segnala il rifiuto del riavvio richiesto con pressione lunga. Il viaggio può essere attivo, in chiusura o con esito ancora da comunicare. Il riavvio non viene accodato. Se il viaggio è attivo, richiedere STOP e attendere l’esito finale prima di una nuova pressione lunga. In caso di errore, un vecchio file con lo stesso nome base non prova il salvataggio del nuovo viaggio. Il controllo offline rifiuta chiavi JSON duplicate.

Il banco sincrono storico `gnss-sd` non usa questo blocco. Una pressione lunga durante una registrazione può interromperla prima della chiusura. Attendere la conferma di STOP prima di riavviare.

Conservare una sola riga JSON finale della console asincrona in `esito.json`, fuori dal repository. Attendere dopo `draining`. Su una copia del file indicato, senza rinominarlo, eseguire dalla radice (percorsi di esempio).

```bash
python3 -B firmware/os/tools/check_trip_usb.py /tmp/banco/gnss_38000.bin < /tmp/banco/esito.json
```

Con `gnss_trip_write_failed` omettere il percorso del file. Il controllo esce con errore SD e non tenta il recupero. Anche uno stato provvisorio, un nome errato, un CRC non valido o un conteggio incoerente danno esito negativo. Un esito positivo con `saved_with_drops` indica un file verificato con posizioni scartate.

La console riporta gli scarti. Il file fornisce il totale dei record, suddivisi fra posizioni e marcatori di interruzione del fix. Un marcatore non è un errore di scrittura. Solo con un conteggio indipendente delle posizioni eleggibili aggiungere `--expected-fixes N` per verificare posizioni salvate + scarti = N. Non usare il totale RMC cumulativo. Senza questo dato `expected_checked` è falso. Nome e tempo di avvio possono ripetersi dopo il riavvio, quindi tenere separati i file di ogni sessione.

Nella prova PC da 120 cicli il primo viaggio di controllo ha 8 posizioni e 2 scarti su 10. Il viaggio riavviato ha 31 posizioni, 1 interruzione e 0 scarti. Le risposte provengono dalla console simulata.

## Spazio esaurito e collisioni

Il nome prodotto dal registratore asincrono è `gnss_<start_ms>.bin` con eventuale suffisso da `_1` a `_15` prima dell’estensione. Un nome compatibile da solo non prova l’identità del viaggio.

In `bash firmware/os/tests/console_app_host/run.sh` il banco PC inietta ENOSPC durante append, aggiornamento finale dell’intestazione o rinomina. In una quarta prova occupa la destinazione dopo l’apertura del file temporaneo e prima dello STOP. Il viaggio precedente deve restare invariato. L’esito USB comune è `gnss_trip_write_failed`. La fase esatta è nota grazie all’iniezione sul PC e non è deducibile dal solo errore USB. Se la scrittura è già fallita, un successivo STOP può essere rifiutato. Un .part con CRC valido non conferma il salvataggio. Conservare gli originali e verificare separatamente il successivo viaggio avviato esplicitamente.

Da una copia pulita della revisione da verificare con ESP-IDF 5.4.1, eseguire `bash firmware/os/tests/bench_images.sh`. Il controllo confronta i GPIO compilati con i campi della mappa candidata, verifica il profilo e scambia immagini e manifest come controprova. Le immagini temporanee vengono eliminate. La verifica elettrica resta separata.

### Evidenze offline da una singola accensione

Da `firmware/os`, conservare in privato i due JSON BENCH_INFO in A.json e B.json e le quattro risposte IMU_STATS in stats.jsonl, una per riga. Leggerle prima della prima iscrizione, appena confermata la disconnessione, ancora disconnessi dopo qualche secondo e dopo la nuova iscrizione con inclinazione. In caso di riavvio ripetere la sequenza. Usare il manifest conservato della build installata e impostare SHA al commit completo.

```bash
for f in A.json B.json; do
  python3 tools/bench_manifest.py n16r8-nav "$SHA" manifest.json --bench-info "$f" || exit 1
done
python3 tools/check_bench_usb.py stats.jsonl
python3 tools/check_imu_notification_values.py --before prima.hex --after dopo.hex --require-axis-change
```

Il secondo comando richiede campioni validi in crescita in tutti gli intervalli e accettazioni GATT prima e dopo, zero durante la disconnessione. Verificare a parte le letture IMU e i conteggi degli scarti. Il terzo richiede acquisizioni indipendenti sul telefono, una notifica esadecimale per riga. Controllare anche la variazione delle accelerazioni sul telefono. I file da soli non certificano la provenienza né la ricezione radio. Senza acquisizioni segnare iPhone non verificato.

In `before` e `after`, `max_sample_interval_ms` misura il massimo intervallo fra timestamp firmware consecutivi nella cattura. Esclude la disconnessione. Un intervallo lungo da solo non identifica la causa né misura la latenza radio.

### Ripetere la verifica delle immagini e conservare i manifest

Su Linux con Git, C++17, CMake e Ninja, usare la distribuzione ufficiale [ESP-IDF v5.4.1](https://github.com/espressif/esp-idf/releases/tag/v5.4.1). Eseguire `./install.sh esp32s3` dalla directory IDF fuori da altri ambienti virtuali Python. Caricare `. ./export.sh` nella stessa shell. Dalla radice di un checkout pulito del ramo dedicato eseguire in Bash

```bash
(
  set -euo pipefail
  test -z "$(git status --porcelain)"
  test "$(idf.py --version)" = 'ESP-IDF v5.4.1'
  rev=$(git rev-parse HEAD)
  evidence=$(mktemp -d)
  echo "$evidence"
  bash firmware/os/tests/n16r8_pins.sh
  bash firmware/os/tests/bench_images.sh | tee "$evidence/check.log"
  for p in n16r8-nav n16r8-ble; do
    grep '^{' "$evidence/check.log" | grep -F "\"$p\"" > "$evidence/$p.json"
    python firmware/os/tools/bench_manifest.py "$p" "$rev" "$evidence/$p.json"
    grep -Fx "PASS: $p rejects swapped binary and manifest" "$evidence/check.log"
  done
)
```

Conservare i due JSON e check.log fuori dal repository solo se l’intera sequenza termina con codice zero. Il controllo GPIO della guida riguarda n16r8-nav. Entrambi i profili passano il controllo della configurazione e del binario prima dello scambio. Ogni manifest identifica la propria compilazione. Una ricompilazione può produrre digest diversi. Per BENCH_INFO serve il digest ELF della build effettivamente caricata.

Il messaggio `GPIO mismatch` nel test negativo iniziale è atteso se lo script prosegue. Se IDF segnala `-dirty` dopo l’estrazione, controllare con Git anche i collegamenti simbolici dei sottomoduli e ripartire da una distribuzione integra prima di compilare.

### Limiti del ripristino N16R8

Da un checkout pulito ripetere la verifica delle immagini descritta sopra. Richiedere per entrambi i profili la classificazione `factory bench only`. Lo script usa il manifest della stessa compilazione, il controllo del profilo e la tabella binaria confrontata con quella rigenerata da gen_esp32part.py di ESP-IDF 5.4.1. Esamina esclusivamente app-flash_args. Il piano completo del progetto, un'immagine combinata e un aggiornamento OTA sono fuori ambito. Il manifest locale identifica l'artefatto, senza autenticarne la provenienza.

| Regione | Intervallo in byte, fine esclusa |
| --- | --- |
| Bootloader e spazio riservato | 0x0–0x8000 |
| Tabella | 0x8000–0x9000 |
| NVS | 0x9000–0xf000 |
| PHY init | 0xf000–0x10000 |
| App factory | 0x10000–0x110000 |

Nelle build di riferimento 6e0ad39 con ESP-IDF 5.4.1 il bootloader occupa 21 024 byte in entrambi i profili. La configurazione single app non include otadata né slot alternativi. Il CSV locale in espidf elenca altre partizioni e supera i 16 MiB già con ota_1. Non utilizzarlo per il recupero. Trattare anche lo spazio oltre factory come da preservare.

1. Conservare separatamente una build affidabile già provata sulla scheda con il suo manifest, la configurazione e la tabella effettive. La verifica temporanea sopra elimina le immagini. Se manca una copia provata, il ripristino resta da qualificare.
2. Prima di qualsiasi intervento autorizzato, identificare revisione, modalità di sicurezza, compatibilità dei dati e bootloader funzionante. Confrontare con gli strumenti Espressif la tabella effettiva della scheda con quella archiviata. Salvaguardare privatamente dati persistenti e microSD. Fermarsi se lo stato è ignoto o diverso.
3. Solo su banco autorizzato e compatibile, il percorso previsto è la reinstallazione seriale della sola app factory con esptool di ESP-IDF. Escludere cancellazione completa, modifica di bootloader o tabella e scritture di dati. Con un solo slot, un'interruzione può richiedere un nuovo intervento seriale. Se il bootloader è danneggiato occorre un piano separato.
4. Verificare contenuto scritto, riavvio, BENCH_INFO e prove USB sopra. Confrontare i dati prima e dopo. L'esclusione di NVS e PHY dal piano non garantisce la compatibilità dei dati al riavvio. Restano da provare il recupero dopo interruzione e la conservazione dei dati. Nessun rollback automatico dimostrato.

Riferimenti Espressif per ESP32-S3 [partizioni](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-guides/partition-tables.html) e [OTA e rollback](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/system/ota.html).

### Diagnosi IMU all’avvio di n16r8-nav

Conservare il log dal reset e leggere nell’ordine `BENCH_INFO`, `STATUS`, `IMU` e `IMU_STATS`. Tenere privato il MAC in STATUS.

- Senza risposta o con reset continui, verificare alimentazione, porta e log di avvio. Se manca BENCH_INFO o il digest ELF differisce dal manifest atteso, fermarsi alla verifica della build. Nessuna diagnosi di sensore assente.
- Con identità confermata, `fault=101` e `imu="off"` indicano inizializzazione IMU fallita. Cercare nel log `IMU init failed at` e annotare fase e codice. Distinguere configurazione, bus, aggiunta dispositivo e inizializzazione sensore. Anche in quest’ultima fase restano possibili problemi del collegamento o del driver.
  Da `firmware/os`, eseguire `python3 -B tools/check_bench_usb.py --imu-init boot.log` sul log locale di un singolo avvio. Il comando elenca gli errori del driver in ordine di riga. Il codice Bosch −3 indica un ID letto diverso da quello atteso (possibile anche con linea SPI scollegata), −2 un errore di comunicazione nella fase indicata e −9 un errore di caricamento della configurazione. Nessuna riga riconosciuta dà esito inconcludente (uscita 1). L’uscita 0 conferma solo che sono stati trovati eventi. Verificare separatamente lo stato successivo e la connessione del telefono.
- `fault=100` riguarda il GNSS. Il primo guasto resta memorizzato e può mascherare un secondo errore. `fault=102` riguarda il BLE richiesto. Controllare anche il campo imu.
- Con `imu="active"` e `valid=false` ripetere la lettura e confrontare valid_samples. Il singolo campione non valido non dimostra un guasto di avvio. Il digest identifica il software in esecuzione senza garantirne il corretto funzionamento.

Se la fase è `sensor_initialize`, leggere anche la riga precedente
`BMI270 initialization failed`. Nel driver Bosch incluso, `-2` indica
un errore di comunicazione e `-3` un ID diverso da quello atteso. Un ID
inatteso può anche dipendere dal collegamento. Il codice da solo non
stabilisce se il problema sia temporaneo. Annotare separatamente
`IMU SPI cleanup also failed` se presente.

Il test PC `bash tests/gap_host/run.sh` da `firmware/os` verifica il
rilascio dopo entrambi gli errori e una sola riapertura esplicita da
parte del proprietario SPI dopo il guasto transitorio. La console non
espone un comando di ripresa. Il firmware mantiene la maschera dei
moduli stabilita all'avvio. Il test separato di app_main simula questa
maschera con IMU esclusa e verifica navigazione e file V1 fino a STOP.
Il riavvio a caldo durante la registrazione resta da valutare, inclusi
i tempi di inizializzazione Bosch e la gestione dello stato di guasto.

### Interruzione IMU durante la marcia simulata

Nel profilo n16r8-nav confrontare letture ripetute di STATUS, IMU e IMU_STATS. Il campo imu attivo descrive l’avvio. IMU restituisce valid=false anche quando il campione precedente ha almeno 200 ms. Se valid_samples resta fermo con BLE connesso, mancano nuove misure valide. Se cresce, verificare anche gyro_range_drops e notify_queued. Il solo silenzio delle notifiche non prova una disconnessione.

Il validatore check_bench_usb.py usa le quattro letture della procedura di riconnessione. Segnala su stderr la fase senza nuovi campioni validi o con tutti i campioni fuori scala. In questi casi la verifica GATT è inconcludente.

Nel profilo n16r8-nav con diagnostica attiva richiedere via USB `IMU_HEALTH`, `IMU_POLL_STATS` e `IMU_NOTIFY_STATS`. Nessuna stampa periodica. Confrontare due letture della stessa accensione. In IMU_POLL_STATS:

- `read_failed` conta letture dati o temperatura fallite e controlli di identità falliti. Non identifica da solo la causa elettrica sul bus SPI.
- `not_ready` indica dati ancora non pronti.
- `temperature_invalid` conta scarti per temperatura non valida. Gli scarti di conversione del giroscopio restano in `IMU_STATS.gyro_range_drops`.

`IMU_HEALTH` descrive l’ultimo tentativo. Con età di almeno 200 ms può indicare `stale` anche dopo un errore. Usare i contatori per ricostruire l’intervallo. `IMU_NOTIFY_STATS` distingue rifiuto locale, congestione e mancata connessione o iscrizione. Nessuna di queste letture certifica la ricezione sul telefono.

### Confronto offline con identità della build

Dal checkout pulito della revisione installata, conservare fuori dalla repo il manifest n16r8-nav della build esatta e due file privati prima.jsonl e dopo.jsonl. Durante la stessa accensione salvare in ciascuno, senza prompt, una risposta JSON per riga nell’ordine `BENCH_INFO`, `IMU_POLL_STATS`, `IMU_STATS`, `IMU_POLL_STATS`. Inviare il gruppo insieme. Se cambia il conteggio tra le due letture delle interrogazioni, ripetere il gruppo. Lasciare trascorrere almeno un ciclo tra i gruppi.

Dalla radice del checkout con la variabile DIR impostata sulla cartella privata eseguire

```bash
python3 -B firmware/os/tools/bench_manifest.py n16r8-nav "$(git rev-parse HEAD)" \
  "$DIR/manifest.json" --imu-snapshots "$DIR/prima.jsonl" "$DIR/dopo.jsonl"
```

Il comando associa il confronto al commit fornito e verifica il digest ELF di entrambe le risposte. Se la revisione del verificatore è successiva usare al posto di HEAD lo SHA completo della build attesa. Il codice zero indica un confronto valido anche se ci sono errori del sensore. Leggere `imu.poll_delta` e `imu.telemetry_delta`. Non usare il risultato per certificare origine fisica, continuità dell’accensione o ricezione radio.

Conservare il risultato insieme agli originali in una cartella privata. Ogni confronto valido riporta in `evidence` gli SHA-256 dei byte esatti del manifest e delle due acquisizioni, indicati come `manifest_sha256`, `before_sha256` e `after_sha256`. Confrontarli per nome con il risultato salvato quando si ripete l’analisi. Anche cambiare gli a capo può modificare il digest a parità di contatori. Queste impronte non certificano l’origine della misura. Il digest del file manifest è distinto da quelli dell’immagine .bin e dell’ELF.

Per attribuire i mancati invii aggiungere `--require-notify` al comando precedente e acquisire cinque risposte per file. Inserire `IMU_NOTIFY_STATS` tra `IMU_STATS` e l’ultimo `IMU_POLL_STATS`. Il confronto rifiuta conteggi mancanti o incoerenti. Distinguere `imu.poll_delta.read_failed` da `imu.notify_delta.stack_rejected`. Le quattro righe standard consentono il confronto aggregato, senza identificare la causa di una mancata consegna. I delta non ricostruiscono l’ordine dei singoli eventi.

### Identità degli artefatti di avvio

La verifica da checkout pulito con `tests/bench_images.sh` in firmware/os include ora nel manifest di ciascun profilo dimensione e SHA-256 di `bootloader/bootloader.bin` e `partition_table/partition-table.bin`. Per controllare una directory di build già disponibile usare da firmware/os, con ESP-IDF 5.4.1 caricato, `python3 -B tools/check_factory.py n16r8-nav "$SHA" "$MANIFEST" "$BUILD"` con commit completo, manifest originale affidabile e directory di quella stessa compilazione. Per il profilo di confronto usare n16r8-ble e i relativi file.

Il controllo rifiuta file mancanti, contenuti sostituiti e vecchi manifest senza queste voci. File identici tra profili sono indistinguibili. La tabella viene anche confrontata con quella ufficiale rigenerata. Sono controlli sui file locali e non indicano cosa sia presente sulla scheda. Il piano ammesso resta limitato all’applicazione.

### Anteprima GNSS simulata su PC

Dalla radice di un checkout pulito con Python 3, Pillow e un compilatore C++11, eseguire `python3 -B firmware/os/tools/preview_gnss.py ../omniriq.png`. Per il replay animato scegliere invece un nuovo file con estensione .gif fuori dal repository. L’eseguibile viene compilato in una directory temporanea.
Per vedere insieme le due viste e il risultato della registrazione della stessa prova sintetica di `app_main`, dalla radice eseguire `bash firmware/os/tests/console_app_host/run.sh --trip-preview ../banco.png` (Bash, C++17, Python 3 e Pillow). Scegliere un PNG nuovo fuori dal repository. Il test confronta le impronte dei frame RGB565 con REC nelle due viste, verifica il V1 e controlla il GPX esportato. Per conservare la traccia aggiungere `--trip-gpx ../viaggio.gpx` con un nome nuovo fuori dal repository. Non misura il pannello, la microSD fisica o la ricezione sul telefono.


Il test UART alimenta il firmware con messaggi NMEA sintetici. Non richiede tracce personali, mappe o accesso alla scheda. Leggere il PNG da sinistra a destra per riga. Nella seconda riga confrontare a 56 m la freccia e l’arco prima e dopo il cambio vista. La minimappa mostra il segmento corrente. Nell’ultima riga si passa da ATTESA GPS alla nuova svolta a sinistra. Il programma verifica i pixel di ciascun riquadro 240×240 dopo la codifica. Le didascalie sono esterne e i tempi della GIF sono scelti per la lettura.

### Minimi di memoria in tre fasi sui profili N16R8

Tenere aperta una sola console e conservare i dati fuori dalla repo.
Generare una volta un ID di acquisizione con
`python3 -c 'import uuid; print(uuid.uuid4().hex)'`. In un nuovo file
privato ciclo.jsonl salvare tre gruppi di cinque righe ciascuno per `n16r8-nav`.

1. Prima di avviare il viaggio inserire una riga di metadati
   `{"session":"ID","phase":"before"}` sostituendo ID con le 32 cifre
   esadecimali. Inviare alla console nell’ordine `BENCH_BOOT`,
   `BENCH_INFO`, `BENCH_STACK`, `BENCH_BOOT` e copiare le quattro risposte
   JSON senza prompt. Non occorre STATUS.
2. Durante la registrazione con navigazione e telemetria attive, ripetere
   il gruppo con lo stesso ID e fase `during`. Annotare separatamente
   l’attività dei moduli e la riconnessione BLE.
3. Dopo la conferma di salvataggio ripetere con fase `after`. Attendere
   un avanzamento di uptime fra i gruppi. A ogni riavvio, interruzione
   USB o rollover ricominciare con un nuovo ID e file.

Dalla radice usare SHA della build e DIR della cartella privata.

```bash
python3 -B firmware/os/tools/bench_manifest.py n16r8-nav "$SHA" \
  "$DIR/manifest.json" --memory-cycle "$DIR/ciclo.jsonl"
```

Per il banco integrato sostituire `n16r8-nav` con il profilo del manifest.
In ogni gruppo, fra `BENCH_STACK` e il secondo `BENCH_BOOT`, inserire
la risposta di `BENCH_STACK_SD` per `n16r8-gpx` (18 righe in totale).
Per `n16r8-lcd` inserire prima quella di `BENCH_STACK_SD` e poi quella
di `BENCH_STACK_LCD` (21 righe). Un task assente restituisce `null`
e il confronto resta inconcludente. Non sostituire il valore con zero.

Controllare `memory.samples` e `memory.drop_bytes` (prima meno dopo).
`zero_minimum` segnala un allarme anche se il formato è valido. Sono
minimi storici in byte del task main e delle regioni interne. Il calo
non dimostra una perdita.

### Come interpretare la continuità di avvio

Nel profilo sperimentale n16r8-nav il firmware genera una sola volta
16 byte in RAM con [esp_fill_random di ESP-IDF 5.4.1](https://github.com/espressif/esp-idf/blob/v5.4.1/components/esp_hw_support/include/esp_random.h)
dopo che board_init conferma il controller Bluetooth attivo. La chiamata
usa l’entropia disponibile con la radio abilitata. BENCH_BOOT restituisce
l’identificativo effimero e uptime_ms. Se manca la conferma del modulo o
il valore generato è interamente nullo, boot_id è null. Non viene scritto
in NVS. Il nuovo gruppo non richiede MAC o seriali.

Il validatore verifica il digest ELF atteso, le fasi e la sessione dichiarata,
l’ordine degli uptime e i minimi. Leggere anche `memory.boot_evidence`.

- `matched` indica sei marcatori validi concordi e `boot_verified=true`.
  È un riscontro probabilistico per acquisizioni fidate. Non autentica
  il dispositivo né protegge da modifiche intenzionali dei log.
- `unavailable` indica sei valori null. La continuità resta inconcludente.
- `legacy` indica tre gruppi storici di quattro righe (metadati, BENCH_INFO,
  STATUS, BENCH_STACK). Contengono il MAC e vanno tenuti privati.
  Anche qui `boot_verified=false`.

Il codice zero da solo non conferma la continuità. Marcatori discordi,
valori presenti solo in parte e gruppi misti sono errori. Ripetere l’intero
ciclo se manca la prova di continuità.

### Un solo controllo per il ciclo IMU e BLE

Sul banco n16r8-nav tenere aperta la stessa console. Salvare quattro file
privati, senza prompt, con una risposta JSON per riga. Ogni volta inviare
in gruppo `BENCH_BOOT`, `BENCH_INFO`, `IMU_POLL_STATS`, `IMU_STATS`,
`IMU_NOTIFY_STATS`, `IMU_POLL_STATS`, `BENCH_BOOT`. Ripetere il gruppo
se il polling avanza fra le due letture. Attendere nuovi campioni fra le fasi.

1. Salvare base.jsonl con il telefono iscritto alle notifiche.
2. Dopo aver raccolto più notifiche con una lieve variazione degli assi,
   salvare prima.jsonl. Disconnettere solo BLE.
3. Dopo altri campioni senza collegamento salvare offline.jsonl.
4. Riconnettere e iscriversi di nuovo, raccogliere altre notifiche con
   variazione e salvare dopo.jsonl.

Dalla radice, con il commit della build e la cartella privata, eseguire

```bash
python3 -B firmware/os/tools/bench_manifest.py n16r8-nav "$SHA" "$DIR/manifest.json" \
  --imu-cycle "$DIR/base.jsonl" "$DIR/prima.jsonl" "$DIR/offline.jsonl" "$DIR/dopo.jsonl" \
  --phone-values "$DIR/prima.hex" "$DIR/dopo.hex"
```

Omettere l’ultima opzione se mancano le due catture indipendenti. Ogni
file hex contiene solo valori di 18 byte, uno per riga, almeno due per
intervallo. Conservare sul telefono gli originali con la caratteristica
selezionata e l’ordine delle fasi. Il programma controlla sequenza,
variazioni, numero e, se disponibili, finestre temporali USB. I valori
non portano l’identificativo di avvio. Un file sintetico può essere
compatibile. Verificare la provenienza a parte.

Nel risultato imu leggere separatamente

- `valid_samples_progress` per l’avanzamento dei campioni validi in ogni intervallo.
- `gatt_accepts` per le accettazioni dell’API. `reconnect_pattern` richiede
  continuità di avvio, accettazioni prima e dopo, zero nel mezzo e incremento
  di not_connected. Indica un andamento compatibile con la riconnessione.
- `phone_values` per le catture opzionali. `iphone_receipt` resta unverified.
  Un codice zero indica analisi completata e non certifica il collaudo.

Anche il comando a due file `--imu-snapshots` accetta i marcatori ai due
estremi di ogni gruppo, mantenendo `--require-notify` se si include
IMU_NOTIFY_STATS. Per entrambi i comandi i gruppi storici senza marcatori
o con identificativi tutti null danno `boot_verified=false`. In questi
casi il ciclo restituisce `reconnect_pattern=null`. Gruppi misti,
identificativi discordi e tempi regressivi interrompono il confronto.

## Vettore IMU sintetico di riferimento

Da firmware/os, con Node e tsc disponibili, eseguire
`bash tests/imu_consumer_contract/run.sh`. Il quarto campione generato
da make_imu_payload è `0e00000018fce80360f0d1032ffccb7f9808`.
I 18 byte sono little-endian. I primi quattro rappresentano 14 ms di
uptime (uint32 dopo il rollover simulato). Seguono sette int16 con segno
in ordine XYZ accelerazione (−1000, 1000, −4000 mg), XYZ velocità angolare
(977, −977, 32715 millesimi di grado/s) e temperatura (2200 centesimi
di grado Celsius). X alterna 0 e −1000 mg in entrambe le coppie.
Il valore grezzo della caratteristica non contiene un campo tipo.
La provenienza dalla caratteristica IMU va verificata separatamente.

Lo stesso test confronta i lettori Python e TypeScript sui byte passati
a esp_ble_gatts_send_indicate con SPI e GATT simulati. Usa due notifiche
per connessione (300 e 520 ms, poi 700 e 800 ms dopo nuova iscrizione).
Il controllo offline dei file hex usa --require-axis-change e mantiene
false sia radio_receipt_verified sia capture_source_verified.
Il lettore TypeScript è un riferimento host. Prima di certificare il banco
verificare separatamente il decoder mobile e confrontare due acquisizioni
sul telefono con IMU_STATS dello stesso avvio. Non dedurre la ricezione
dalle sole chiamate accettate dallo stack.

### Consulta l'esito dopo STOP

Nei banchi di navigazione con registratore asincrono (`gnss-sd-nav`
e `n16r8-nav`), interrogare `GNSS_TRIP_DISPLAY` dalla console locale.
La risposta `trip_badge` conserva l'esito fino al prossimo START accettato
o al riavvio. Gli altri profili mantengono la visualizzazione temporanea.

| Stato | Interpretazione |
|---|---|
| idle | Nessun viaggio in questa sessione |
| waiting | START accettato, in attesa del primo punto |
| recording / gps_gap | Acquisizione attiva / posizione mancante |
| saving | STOP accettato, attendere la chiusura |
| saved | File pubblicato senza scarti segnalati |
| incomplete | File pubblicato con scarti |
| failed | Errore SD, nessun salvataggio confermato |
| empty | Nessun punto da salvare |

La consultazione legge lo stato in RAM. Per il controllo V1 conservare
la singola risposta finale `gnss_trip` con nome e scarti oppure l'errore.
Non usare una riga `trip_badge` come ricevuta. Un file pubblicato può
contenere interruzioni GPS anche con zero scarti.

Prova da firmware/os con `bash tests/run_bench_host.sh`. Nel replay integrato
il controllo interroga lo stato allo STOP, prima e dopo il nuovo START e
dopo la finalizzazione successiva. Confronta le tracce di navigazione e
GATT simulate con il riferimento e verifica nel V1 31 fix e una pausa GPS.
Per ripetere la verifica target con ESP-IDF 5.4.1 usare
`bash tools/build_bench_matrix.sh gnss-sd-nav n16r8-nav gnss-sd-async`.
La prova fisica deve verificare anche che il collegamento USB rimanga
nello stesso avvio e che il file sia leggibile dalla microSD reale.

## Diagnosi UART1 prima del fix

Nel profilo sperimentale n16r8-nav confrontare due coppie di letture nello
stesso avvio. I contatori sono cumulativi e i comandi sono sequenziali.

- `uart_started=false` indica inizializzazione non riuscita. Un nuovo fix
  richiede prima un avvio riuscito della UART.
- Con UART avviata, `rx_bytes` fermo indica che il driver non ha consegnato
  altri byte. Verificare anche `read_errors`. Un errore di lettura rende
  inconcludente la diagnosi di silenzio.
- `rx_bytes` include i byte drenati dopo una discontinuità. Sottrarre
  l'incremento di `discarded_bytes` per contare quelli inoltrati al parser.
  Se arrivano byte senza incremento di `rmc_accepted`, possono essere frammenti,
  messaggi diversi da RMC o dati illeggibili. Controllare `frames_rejected`.
- `rmc_void` crescente conferma RMC con stato V accettate dal parser.
  Il ricevitore comunica assenza di fix. Il solo `no_fix` può seguire anche
  una RMC malformata. `stale` indica una posizione non utilizzabile come attuale.

Queste osservazioni non identificano da sole un guasto elettrico o il baud.

### Avvio a freddo del banco N16R8 con registratore asincrono

Il worker SD tenta il montaggio una sola volta. Consultare `GNSS_TRIP_READY`
anche se il GPS ha già un fix e la telemetria è attiva.

- `sd_mounting` indica un tentativo ancora in corso. Ripetere la sola verifica di disponibilità.
- `sd_not_mounted` indica che il tentativo è fallito. La causa fisica resta da verificare a banco spento.
- `worker_unavailable` indica che il task non è disponibile.

Il firmware scarta le richieste di avvio e di import GPX ricevute durante
il montaggio. Dopo `recorder_ready=true` serve un nuovo comando esplicito.
La disponibilità iniziale non garantisce il salvataggio. Per la prova SD
seguire i punti 5 e 6. Misurare anche il margine di stack del worker dopo
il montaggio nei profili che lo espongono.

Nel profilo `n16r8-nav` leggere anche `GNSS_TRIP_DISPLAY`. Dopo un primo
START rifiutato il valore resta `idle`. Dopo una finalizzazione fallita
può risultare `failed` anche con `recorder_ready=true`. La disponibilità
riguarda il prossimo comando. La lettura dello stato non cancella l’esito
del viaggio precedente.

Da `firmware/os`, passare una sola risposta USB su standard input a
`python3 -B tools/check_trip_usb.py`. Per un errore di montaggio il controllo
spiega il rifiuto e termina con codice 1. Anche un errore di scrittura termina
con codice 1, con un messaggio distinto. Per confermare un salvataggio servono
la risposta finale e la copia V1 indicata come argomento.

### MotoCAN · replay sintetico solo su PC

Il comando USB `DTC_REPLAY` verifica stati sintetici senza catalogo.
Per vedere il confronto con un catalogo fittizio, da `firmware/os` su PC
eseguire in Bash con un compilatore C++11

```bash
tmp=$(mktemp -d) &&
c++ -std=c++11 -Iinclude tools/dtc_replay.cpp -o "$tmp/dtc_replay" &&
"$tmp/dtc_replay"
```

Tutti gli esempi sono sintetici. Il codice usato dal replay non identifica
una moto. Solo la corrispondenza esatta di marca, modello, anno e versione
della simulazione mostra un circuito da controllare. Una risposta vuota
vale solo per quella lettura. Se manca la risposta, l’esito è sconosciuto.
Nessun adattatore, collegamento esterno o dato del veicolo è richiesto.

### Orientamento statico sperimentale su PC

Con banco fermo e assi allineati, salvare solo le risposte USB a `IMU`, un JSON per riga. Da `firmware/os`, esempio per un montaggio con X del sensore in avanti e Z verso l’alto, tolleranza di esempio 10 mg attorno a 1 g:

```sh
python3 tools/bench_static_tilt.py --forward=+x --up=+z --tolerance-mg=10 < imu.jsonl
```

Indicare i due assi fisici con segno (+x, -x, +y, -y, +z, -z). Il terzo, sinistra, è alto × avanti. Il driver usa ±4 g (8192 conteggi/g). La console espone conteggi nativi e restituisce valid=false per dati invalidi o vecchi di almeno 200 ms al momento della richiesta. Non usare frame BLE in mg. Nessun orientamento di montaggio viene dedotto o salvato.

Rollio positivo per accelerazione verso sinistra, beccheggio positivo per accelerazione verso il retro, rispetto alla posa orizzontale con +1 g verso l’alto. Angoli in gradi, nulli su riga non valida, modulo fuori tolleranza o rollio indefinito. Uscita 1 se almeno una riga è rifiutata. La finestra sul modulo non dimostra immobilità. Il file non prova freschezza attuale o continuità tra righe. Nessuna stima dell’inclinazione reale in curva o delle cadute.

Prova PC con `bash tests/console_app_host/run.sh` tramite app_main e sensore simulato, incluse pose ±30°, perdita e ritorno del campione e assi ruotati.

### Velocità GNSS sul banco PC

Da `firmware/os`, anteprima sintetica facoltativa senza dispositivo:

```sh
c++ -std=c++11 -Iinclude tests/display_state_test.cpp src/nmea.cpp -o /tmp/omniriq-speed
/tmp/omniriq-speed --speed
```

Ogni riga riporta millisecondi simulati, evento ed eventuale nuova misura. RMC fornisce nodi, convertiti in km/h moltiplicando per 1,852. A coordinate costanti, 10 nodi danno 18,52 km/h e zero esplicito dà 0,00. Lo zero indica quanto riporta il ricevitore, senza certificare l’immobilità.

Il modello dashboard può conservare il valore corrente fino a 3000 ms inclusi dall’inizio della frase. L’anteprima non ripete il numero su `unchanged` (nessuna nuova misura). Dopo 3000 ms indica `expired`. Le prove con velocità vuota e negativa danno `rejected` (frase scartata, causa generica), RMC V dà `fix_lost`. Entrambi possono apparire come assenza di fix sulla console ordinaria. La distinzione usa gli eventi del parser sul PC, senza nuovi comandi USB.

### Avvio parziale sui profili sperimentali N16R8

Inviare `BENCH_MODULES` su USB dopo l’avvio e ripeterlo dopo le prime
letture. Il comando restituisce un oggetto `bench_modules` senza identificativi.
`STATUS` resta invariato e può indicare `off` anche durante il montaggio SD
o dopo un errore di inizializzazione.

- `disabled` indica esclusione dal profilo. `init_failed` indica un modulo
  richiesto che non ha completato l’inizializzazione. Consultare il log di
  avvio per la causa, senza dedurre che il dispositivo sia assente.
- IMU restituisce `fresh` oppure `no_fresh_sample`. Nel secondo caso, dove
  disponibile, usare `IMU_HEALTH` per distinguere primo poll e lettura fallita.
- GNSS distingue `current` da `uart_no_current_fix`. Con UART avviata,
  consultare `GNSS_STATS` e, dove disponibile, `GNSS_RX` per la ricezione.
- BLE dopo l’inizializzazione usa gli stessi stati di `STATUS`. La connessione
  da sola non dimostra sottoscrizione o ricezione sul telefono.
- SD distingue `worker_unavailable`, `mounting`, `mount_failed` e `mounted`.
  Sono stati di avvio, senza interrogare la scheda. Per sapere se si può
  iniziare un viaggio usare `GNSS_TRIP_READY`.

### Qualità GGA

Su `n16r8-nav`, `n16r8-gpx` e `n16r8-lcd`, leggere `GNSS_QUALITY`
insieme a `GNSS_RX` e `GNSS_STATS`. Ogni comando è una lettura separata.

- `uart_unavailable` indica che UART1 non è partita. Se invece è avviata,
  confrontare `rx_bytes` in due letture. Un contatore invariato indica
  assenza di nuovi byte osservati in quell’intervallo.
- `no_current_fix` indica che manca una posizione corrente. Consultare
  `fix_state` per distinguere attesa, perdita e scadenza.
- `no_matching_gga` indica posizione corrente senza dettagli GGA utilizzabili.
  Una frase mancante, incompleta, scaduta o incoerente con RMC può dare
  questo esito. La sola risposta non identifica il campo mancante.
- `current` richiede la verifica esistente di freschezza, orario e posizione.
  Un esempio sintetico è `{"gga":"current","quality":2,"satellites":12,"hdop":0.85}`.
  Sono il codice qualità GGA, il numero di satelliti usati dichiarato dal
  ricevitore e l’HDOP adimensionale. Negli altri stati i tre valori sono nulli.

L’HDOP non misura l’errore in metri. Una posizione RMC può alimentare la
navigazione anche senza GGA. Controllare separatamente l’aggancio alla rotta.
Per registrare un punto V1 servono anche dettagli GGA coerenti.
