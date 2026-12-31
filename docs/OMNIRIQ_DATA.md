# Dati da preservare al ritorno alla build precedente

Inventario statico dei profili ESP-IDF in firmware/os al commit 51f007d.
Il [modello a due slot](OMNIRIQ_OTA.md) resta una simulazione.

| Profili | Inizializzazione NVS tramite BLE | Scritture applicative su microSD |
| --- | --- | --- |
| default, banco base, imu, gnss-imu, gnss-imu-nav | sì | nessuna |
| gnss, gnss-demo | no | nessuna |
| sd | sì | evento diagnostico SD_TEST |
| gnss-sd | no | campione GNSS e viaggio sincrono |
| gnss-sd-async, gnss-sd-nav, n16r8-async | no | viaggio GNSS asincrono |
| n16r8-ble, n16r8-nav | sì | viaggio GNSS asincrono |

Le colonne indicano percorsi abilitati. Una scrittura richiede il comando
pertinente e una scheda montata. Vedi espidf/sdkconfig*.defaults,
src/board.cpp e i comandi in espidf/main.

## Flash interna

- Nessuna chiave NVS applicativa letta o scritta nei percorsi esaminati.
  La rotta compilata appartiene all'immagine. Identificativo di avvio e
  contatori diagnostici vivono in RAM.
- In src/ble.cpp Ble::begin chiama nvs_flash_init e fallisce in caso
  di errore senza cancellare NVS. Il contenuto interno e le eventuali
  scritture dello stack dipendono dall'SDK. La colonna BLE non esclude
  altri accessi interni dell'SDK. Preservare l'intera partizione.
  Prima di accettare il ritorno, verificare su banco con dati sintetici
  che la versione precedente inizializzi NVS e Bluetooth dopo quella nuova,
  senza cancellazioni o reinizializzazioni distruttive. Prova ancora aperta.

## microSD rimovibile

src/storage.cpp monta FAT senza formattare in caso di errore, crea le
directory logs, config e firmware e controlla i nomi occupati. Nessun
lettore applicativo di configurazioni o aggiornamenti su SD risulta attivo.
Il writer crea un .part esclusivo e finalizza il V1 in .bin. Preservare
entrambi. Il firmware precedente deve montare la scheda, rispettare i nomi
occupati e poter avviare un nuovo viaggio senza promuovere file incompleti.
Non rilegge i punti storici per navigare.

Sul PC mantenere compatibili tools/validate_log_v1.py per eventi e GNSS,
tools/export_gnss_log_v1.py per GNSS e il percorso separato di ispezione
dei parziali. GPX è un export PC. Il supporto del tipo IMU nel validatore
non implica registrazione IMU nei profili elencati.

## Dalla copia SD al GPX

Da firmware/os, su una copia stabile, usare ad esempio

```sh
python3 -B tools/audit_log_directory_v1.py copia/logs --gap-ms 5000
```

Il rapporto JSON usa i nomi del firmware e conta gli altri in skipped.
Il codice 1 segnala voci pending, invalid o unreadable anche se ci sono
viaggi validi. Il codice 2 indica un errore di uso o directory.
Selezionare solo voci con gpx_ready esplicitamente true. valid da solo
indica integrità V1 e tipo coerente. Un .part rimane pending anche se integro.
Per il nome selezionato usare lo stesso intervallo con
`python3 -B tools/export_gnss_gpx_v1.py copia/logs/gnss_0.bin --gap-ms 5000`.
L'export su stdout ricontrolla il contenuto. I 5000 ms sono un esempio.
Per salvare direttamente aggiungere `--output viaggio.gpx` al comando.
Il programma valida prima la traccia e crea il file solo se il nome è libero.
Evitare `>` verso un file da conservare perché la shell può svuotarlo prima
della validazione. Export e recupero con `--output` scrivono un temporaneo
`.part` nella directory scelta. Solo dopo la chiusura pubblicano il nome
finale senza sovrascrittura, anche in caso di conflitto durante la copia.
Su POSIX serve un filesystem con hard link (usare una cartella locale
compatibile se la scheda non li supporta). Su Windows si usa la rinomina
senza sostituzione. Un arresto brusco può lasciare il temporaneo.
Nessuna garanzia di persistenza dopo un’interruzione di alimentazione.

Per scegliere fra più registrazioni su una **copia stabile** aggiungere
`--trips` al comando di inventario. Questa opzione richiede `--gap-ms`,
limita la scansione ai nomi GNSS e apre anche le copie .part in sola
lettura. Non usarla sulla scheda in registrazione. L'ordine è per nome,
non cronologico. Il tempo di avvio può ripetersi fra accensioni.

- `valid` con `gpx_ready: true` identifica un file finalizzato esportabile.
  Confrontare nome completo (incluso il suffisso), `points`, `segments` e
  `observed_ms` (intervalli osservati entro segmenti, soste incluse).
  Un file valido senza punti non è esportabile.
- `pending` con `consultable: true` identifica una copia incompleta con punti
  verificati. Con `false` non ci sono punti dimostrabili. Leggere `stop`
  ed `excluded_bytes`. Il suffisso non prova che una scrittura sia in corso.
- `invalid` e `unreadable` escludono l'export. Il riepilogo omette le coordinate.
  La validazione del file non rileva campioni persi prima della scrittura.

La suite tests/run_bench_host.sh usa tests/sd_gpx_flow.py sul viaggio
simulato N16R8 e verifica due segmenti separati, esclusione di parziali,
CRC errato e log vuoto, e conservazione degli originali. Resta da confrontare
una copia di banco con i contatori USB della stessa sessione.

### Consultare una copia GNSS incompleta

Da firmware/os, soltanto su una copia locale stabile, eseguire

```sh
python3 -B tools/inspect_pending_log_v1.py --copied-part copia/logs/gnss_4100.part --gnss-points --gap-ms 5000
```

La prima riga JSON riporta i record verificati (anche senza fix), i punti,
il motivo di arresto e i byte esclusi dal prefisso. Senza record verificati
si esclude tutto il file. Una dimensione non verificabile vale null.
Seguono i punti incompleti con segmento e tempo relativo all'avvio della
registrazione. Tenere privato l'output con le coordinate. Il codice 0 indica
punti disponibili, 1 nessun punto e 2 uso errato o copia illeggibile.

V1 ha un solo CRC per il blocco di record dichiarato. Senza conteggio
finalizzato, con blocco troncato o CRC errato non si recuperano punti.
Dopo la verifica CRC la lettura si ferma al primo record incoerente.
Una perdita di fix separa i segmenti. Il file resta pending ed escluso
dal normale export GPX. Queste osservazioni non costituiscono un itinerario.

## Avvio con NVS non disponibile

In src/board.cpp l'inizializzazione BLE è condizionata dal profilo.
Ble::begin registra il motivo restituito dall'SDK, passa a failed e
ritorna prima del controller. Il chiamante prosegue verso lo storage.
L'app non richiede erase, migrazione o un secondo tentativo automatico.
ESP_OK può indicare sia la prima accensione sia dati esistenti compatibili.
Dal solo esito non si distingue quale dei due casi sia avvenuto.

Da firmware/os eseguire `bash tests/run_bench_host.sh`.
Il fake GAP interrompe la prova se viene invocato nvs_flash_erase.
Simula versione più recente, pagine libere esaurite e un errore generico
seguito da disponibilità a una successiva inizializzazione esplicita.
Nel simulatore N16R8 con app_main e Ble reali, board_init simulata e
pagine esaurite, confrontare sequenza di navigazione e byte del viaggio
con il riferimento BLE attivo. Il LED segnala comunque un guasto.

Il fake controlla le chiamate applicative. Non emula la gestione interna
delle pagine ESP-IDF. Prossima verifica su banco dedicato con soli dati
sintetici, confrontare avvio iniziale e riavvio con stato persistente,
messaggi USB e disponibilità dei moduli. Tenere separata ogni decisione
di migrazione o ripristino.

### Distanza campionata V1

Da `firmware/os`, eseguire `python3 -B tools/report_gnss_coverage_v1.py viaggio.bin --gap-ms 100 --distance`.
Usare la stessa soglia dell’export GPX (100 ms è solo un esempio).
Solo con `--distance`, `observed_distance_m` somma gli archi orizzontali
su sfera di raggio 6 371 000 m fra punti consecutivi nello stesso segmento.
Tre decimali indicano l’arrotondamento. Il risultato risente del rumore GPS.
Con coppie ferme vale zero. Senza coppie vale `null` (`insufficient`).
`partial` segnala interruzioni con almeno una coppia utile.
`observed_only` descrive i soli record osservati e non garantisce che tutti
i campioni siano stati salvati. Il tempo entro segmenti include le soste.
Nessuna interpolazione, nessun recupero di file .part.
