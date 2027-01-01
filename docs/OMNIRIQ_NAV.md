
# Stati del navigatore sul banco PC

Senza una rotta attiva il renderer mostra NESSUNA ROTTA. Con rotta
attiva mostra ATTESA GPS sia prima del fix sia quando lo perde.
VERIFICA POSIZIONE resta visibile durante il nuovo abbinamento.
La freccia ritorna dopo una conferma recente del tratto.

Da firmware/os, `bash tests/run_bench_host.sh` esegue anche
tests/navigation_band_raster_test.cpp nelle due viste a 128, 240 e 256 px.
Nel confronto sintetico RGB565 a 240 px con 0aef35e è cambiato solo
il quadro senza rotta. Resta da verificare sul pannello il contrasto
del testo di stato in luce esterna.

## Cambio vista durante la guida

Il banco GNSS applica la dissolvenza già disponibile di 260 ms alla
sola minimappa. Il primo quadro mantiene l'opacità corrente, anche
invertendo la transizione. Distanza e arco seguono il dato corrente.
Il trasferimento a bande termina il quadro prima di aggiornare la sola
opacità. La perdita del fix ha precedenza e invalida la guida.

Nel replay UART sintetico a 240 px contro 4543783, 56 osservazioni
ogni 20 ms con quattro cambi vista, svolta, perdita e recupero GPS
hanno dato 27 quadri diversi solo nell'inserto. A 130 ms la mappa
raggiunge il 75% invece di apparire subito. L'arco è ripartito da zero
al cambio manovra. La suite host verifica anche inversione a metà
transizione, trasferimenti parziali e pixel finali di entrambe le viste.
Sul pannello restano da misurare frequenza dei quadri e ritardo visibile.

## Comando locale della vista

La console USB controlla la vista dell’itinerario compilato in
`gnss-demo`, `gnss-imu-nav`, `gnss-sd-nav` e `n16r8-nav`. In
`n16r8-gpx`, `n16r8-lcd` e nella variante `CONFIG_MOTOLINK_LOCAL_GPX_BENCH=y`
controlla quella dell’itinerario locale. Inviare una riga esatta anche
a itinerario già attivo.

- `NAV_VIEW MINIMAP` seleziona Con minimappa e risponde `{"nav_view":"minimap"}`.
- `NAV_VIEW ARROW` seleziona Solo freccia e risponde `{"nav_view":"arrow"}`.

Ripetere la stessa scelta la mantiene. Argomenti extra producono
`unknown_command` e lasciano invariata la vista. La risposta conferma la
selezione in RAM. Il disegno segue il normale aggiornamento e senza
posizione valida le indicazioni restano nascoste. `NAV_REPLAY` continua
a operare sulla simulazione separata.

Con CONFIG_MOTOLINK_GNSS_DEMO_ROUTE attivo (ad esempio n16r8-nav),
app_main legge una volta per ciclo il pulsante di servizio. Una pressione
breve alterna Solo freccia e Con minimappa. L'evento arriva dopo la
finestra di doppio clic di 400 ms dal rilascio stabilizzato. Due rilasci
brevi stabilizzati entro la finestra selezionano l'altro itinerario demo.
Restano il feedback LED e la gestione separata delle pressioni lunghe,
incluso il blocco del riavvio durante una registrazione asincrona attiva.

La scelta vive in RAM. Senza fix rimane ATTESA GPS e la vista scelta
si applica alla successiva posizione confermata. Al riavvio si riparte
da Solo freccia per impostazione predefinita. Il profilo ordinario ha
questa demo disattivata.

Per partire in Minimappa anche senza pulsante, in una build di banco
con `CONFIG_MOTOLINK_GNSS_DEMO_ROUTE=y` selezionare in `idf.py menuconfig`
la voce MotoLink → Start navigation bench in minimap view
(`CONFIG_MOTOLINK_BOOT_MINIMAP=y`). Usare lo stesso percorso di build e
lo stesso sdkconfig del profilo scelto. La matrice ricrea i profili dai
defaults e ignora le modifiche di menuconfig. Per provare l’opzione con
la matrice, in una copia temporanea del progetto aggiungere la riga
`CONFIG_MOTOLINK_BOOT_MINIMAP=y` a
`firmware/os/espidf/sdkconfig.bench.n16r8-nav.defaults` e dalla radice
eseguire `bash firmware/os/tools/build_bench_matrix.sh n16r8-lcd`.
È una variante locale. Il nome del profilo da solo non identifica la vista.
La prima pressione breve passa a Solo freccia, senza modificare la
preferenza di avvio compilata.
Il replay esercita le viste via software e non configura il dispositivo.
Nessun salvataggio della preferenza in NVS o comando BLE.

La prova tests/status_host/test.cpp usa GPIO simulato, ServiceButton,
il gestore della demo usato in app_main, NMEA sintetico e bande RGB565.
Prima della correzione si perdeva il secondo clic se il fronte di pressione
superava i 20 ms di antirimbalzo alla scadenza del primo clic e il
pulsante risultava già rilasciato al campionamento successivo.
Ora vengono emessi due eventi brevi distinti. Sul banco verificare i
tempi del pulsante reale sotto carico e il feedback LED con e senza fix.

## Anteprima GPX locale su PC

Da firmware/os su Linux con Python 3 e c++ eseguire

```sh
python3 -B tools/gpx_preview.py tests/demo_left.gpx --turn 3:left \
  --rmc '$GNRMC,120001,A,4500.015,N,01000.000,E,1,0,230324*00'
```

Risultato sintetico atteso `left 84 m`. Per salvare i pixel 240×240
aggiungere --ppm con un percorso nuovo fuori dalla copia del progetto.
Usare solo frasi sintetiche sulla riga di comando. Il tempo simulato
avanza di 100 ms per frase e non rappresenta tempo di viaggio.

La sessione Preview compila una volta un adattatore host temporaneo,
senza incorporare il GPX. Ogni load esplicito rilegge un file locale
con lo stesso parser di gpx_demo.py (3–512 punti e svolte esplicite).
Dopo la validazione completa sostituisce gli array in memoria e azzera
il ricevitore. Una sessione ha un solo chiamante e richiede un nuovo
fix. Nessuna attivazione automatica. tests/gpx_preview_test.py confronta
il digest RGB565 con app_main nel test di registrazione e verifica
che un errore all'ultimo punto conservi la rotta già attiva.

Su ESP32-S3 il percorso esistente resta la compilazione esplicita con
`bash tools/build_bench_matrix.sh n16r8-nav --gpx tests/demo_left.gpx --turn 3:left`.
La build temporanea incorpora la rotta primaria e non installa nulla.
Il doppio clic alterna solo itinerari compilati.

### Limite del banco SD

In app_main, sd_task è il solo proprietario dello storage dopo il mount.
GnssTripWriter ha otto posti. Il test trip-overflow di gnss-sd-n16
verifica saved_with_drops e un record perso con il worker rallentato.
Una lettura bloccante nello stesso task può ritardare anche sync e STOP.
La prova confronta due percorsi separati, senza lettura GPX concorrente
su SD. Inoltre le bande prendono in prestito array statici. Prima di un
import su scheda servono lettura a passi limitati sul worker, sospensione
durante la registrazione e gestione della vita degli array fino al termine
delle bande. Misurare il margine RAM prima di riservare una seconda rotta.

### Prenotazione esclusiva del worker (solo prova host)

GnssTripWriter usa lo stesso mutex per start e request_read. Accetta una
lettura solo a riposo, anche un risultato di viaggio da ritirare la blocca.
Dalla prenotazione fino a take_read_result, start e ulteriori richieste
sono rifiutati. Il solo proprietario dello storage può eseguire
service_read_step, con il mutex rilasciato durante la chiamata. Il lettore
deve limitare il lavoro per passo, gestire gli errori e chiudere la sorgente
prima di segnalare l'esito. Il gestore non impone tempi massimi di I/O.
Una lettura conclusa non autorizza da sola l'attivazione della rotta.

Eseguire `bash tests/storage_host/run.sh` da firmware/os. La prova ferma
un passo in un thread mentre il chiamante elabora un fix e una svolta.
Verifica il rifiuto anche in senso opposto durante una scrittura bloccata,
la chiusura e l'attesa dell'esito. Il test di trasferimento usa un file
locale aperto in rb, passi da 64 byte e un buffer di 1024 byte più una
sentinella di overflow. Questi valori appartengono alla fixture.
Solo i byte completi passano al parser Python e al renderer host.
File mancante, troppo lungo, troncato o con ultimo punto errato lasciano
invariata la svolta a sinistra a 84 m. Una nuova rotta con svolta esplicita
a destra richiede un nuovo fix.

Nessun comando o lettore è attivato sul dispositivo. Il parser Python e
l'attivazione sincrona del banco PC non sono disponibili su ESP32-S3.
Prima del collegamento servono validazione a memoria limitata sul target,
gestione degli array ancora in uso dal renderer e prove di latenza e RAM.

### Parser C++ e proprietà delle rotte sperimentali

La sessione interna `BenchRouteSession` passa ogni chiamata a `turn` al
parser `BenchGpx` dopo la chiusura della geometria. Si possono indicare
più manovre esplicite prima di `finish`, una per vertice interno.
La guida segue l'ordine dei vertici anche se le manovre sono fornite
in ordine inverso. Una ripetizione o un indice fuori intervallo invalida
l'intero candidato. La rotta pubblicata resta attiva.

La prova PC `tests/bench_route_session_test.cpp` verifica le due frecce
RGB565 e il rifiuto della sostituzione. Nel banco microSD il preparatore,
`BenchRouteImport` e la console restano limitati a una manovra per import.
L'unico comando accettato per il caricamento è `GPX_LOAD 3 LEFT`.
Nessun profilo importa automaticamente.
Per compilare separatamente la prova Xtensa con ESP-IDF 5.4.1 attivo,
eseguire `bash tests/bench_gpx_size.sh` da firmware/os.

Il sottoinsieme accettato segue tests/demo_track.gpx. Radice semplice
`<gpx>` o apertura GPX 1.1 come nella fixture (stesso ordine degli
attributi, creator ASCII semplice). Solo trk, un trkseg, 3–512 elementi
`<trkpt lat="45.0000" lon="10.0000"/>`. Decimali con parte intera
da 1 a 3 cifre e frazione facoltativa da 1 a 7 cifre. Spazio bianco
tra tag. Nessuna dichiarazione XML, estensione, entità o metadato.
Massimo 65536 byte complessivi e 159 per tag. Le svolte vanno indicate
separatamente su vertici interni, numerati da uno. I limiti geometrici
restano 100 km per asse e 1 km per segmento. File GPX più generali
possono essere accettati dal PC e rifiutati da questa prova.

| Oggetto | Byte PC | Byte ESP32-S3 |
| --- | ---: | ---: |
| BenchGpx con array e tag | 6872 | 6864 |
| Sessione con due aree, adattatore e lease | 14024 | 13976 |
| Banda esterna RGB565 240 × 16 | 7680 | 7680 |

Misure sizeof e simboli oggetto Xtensa -Os. Il totale target previsto
è 21656 byte incluse le due aree e una banda. Esclude ricevitore, I/O
e stack. La prova -fstack-usage indica 80 byte per append e 112 per
probe_session, singole funzioni senza chiamate annidate. Sul PC,
tracemalloc attorno a geometry con BytesIO già creato (CPython 3.12.16)
ha rilevato picchi di 14357 byte per la fixture e 261811 per 512 punti
sintetici. Sono allocazioni Python, non misure dell'heap della scheda.

Un solo proprietario serializza parsing, pubblicazione e rendering.
Chiamare begin, feed a blocchi, turn e finish sullo slot libero.
publish è esplicita e fallisce durante un prestito. Dopo complete con
ticket corretto serve un nuovo tentativo. La pubblicazione invalida
quadro e geometria e richiede un fix successivo. snapshot avvia un nuovo
quadro. acquire e complete avanzano per bande senza esportare puntatori
agli array della rotta. La prova host confronta il quadro completo con
una seconda sessione dopo aver riutilizzato lo slot precedente.

Prossimo passo prima dell'attivazione sul dispositivo: definire il
passaggio esclusivo dello slot dal worker SD al task di rendering,
verificare le manovre associate e misurare heap e stack sul banco.
Mai invocare la sessione simultaneamente dai due task.

### Passaggio dal worker alla sessione

BenchRouteImport collega GnssTripWriter e BenchRouteSession nel banco
sperimentale C++. In app_main richiede `MOTOLINK_LOCAL_GPX_BENCH` oppure
`MOTOLINK_N16R8_GPX_BENCH`. Il proprietario del
renderer chiama request con un vertice interno e una svolta esplicita.
Zero indica rifiuto. Una sola richiesta può essere pendente e un solo
importatore usa le API di lettura del writer. Nessun annullamento implicito.

Il worker SD è l'unico chiamante di service. Apre in rb il file locale
scelto dal banco e alimenta il parser nello slot inattivo a passi di 64 byte.
La chiusura e la validazione devono entrambe riuscire. Il mutex del writer
sincronizza richiesta ed esito senza racchiudere l'I/O. Il renderer legge
solo lo slot attivo. poll ritira l'esito e libera la prenotazione SD.
Una rotta pronta resta privata fino a publish con lo stesso identificativo.
Una banda pendente impone di riprovare esplicitamente dopo complete.
Il prossimo quadro richiede un fix successivo. I ticket scaduti sono
rifiutati. Mantenere gli oggetti in vita fino a fine lettura e trasferimento.

Da firmware/os eseguire `bash tests/storage_host/run.sh`. La fixture usa
due thread, una pausa dopo il primo blocco e il file sintetico demo_track.
Verifica la guida precedente durante il parsing, il ticket display errato,
la conferma tardiva, la svolta a sinistra a 84 m e il confronto dei pixel
dopo file mancante o malformato. La prova V1 rifiuta l'import durante
registrazione e STOP e controlla il viaggio finalizzato senza scarti.

La compilazione separata con tests/bench_gpx_size.sh e toolchain ESP32-S3
di ESP-IDF 5.4.1 misura 14032 byte incluso il gestore di navigazione,
21712 con la banda esterna. Restano esclusi writer, stack, stdio e FAT.
La build n16r8-nav ordinaria non include l'importatore. La misura del solo
oggetto non equivale al costo netto nella build.

Nella mappa n16r8-lcd, rispetto a 8cc92d8, local_route passa da 17152
a 14080 byte. TurnCue occupa un byte per vertice in ciascuna delle due
rotte da 512 punti. Ricompilare insieme tutti i sorgenti C++ del modello.
La BSS scende di 3072 byte, il binario cresce di 80 byte. Le due bande
da 7680 byte restano separate per poter usare la banda di lavoro anche
quando la banda DMA è ancora in prestito.

### Import USB sperimentale su gnss-sd-nav

Solo nel profilo GNSS con registrazione asincrona, IMU e BLE spenti.
Aggiungere localmente ai defaults di gnss-sd-nav un ultimo file contenente
`CONFIG_MOTOLINK_LOCAL_GPX_BENCH=y`. L'opzione è spenta di default.
Usare una copia sintetica di `firmware/os/tests/demo_left.gpx` già presente
come `/sdcard/DEMO.GPX`. Nessuna scansione. Il parser accetta il sottoinsieme
canonico di una traccia continua entro 65536 byte e 512 punti.

A registratore fermo inviare sulla console USB UART0 a 115200
`GPX_LOAD 3 LEFT` per DEMO.GPX oppure `GPX_LOAD 3 LEFT 1` per DEMO1.GPX.
L’ultimo argomento facoltativo è una sola cifra da 1 a 9. Seleziona la
copia corrispondente nella stessa radice. Nessun percorso libero,
ricerca automatica, persistenza della scelta o ripiego sul file predefinito.
Ogni copia viene convalidata di nuovo prima di sostituire la rotta. La manovra dimostrativa è imposta al terzo punto, interno
alla traccia (indice 3 contando da 1), mai dedotta dalla geometria.
`queued` accetta la richiesta. Il task gnss_sd legge un blocco per ciclo.
`loaded` conferma la pubblicazione, poi serve un fix nuovo per la guida.
`gpx_busy` rifiuta richieste sovrapposte o durante la registrazione.
`gpx_worker_unavailable` indica worker assente.
Il vecchio errore generico di banco è sostituito da tre esiti USB.
- `gpx_missing` se l'apertura restituisce ENOENT.
- `gpx_io` per altri errori di apertura, lettura o chiusura.
- `gpx_invalid` per dati o manovra non validi.

Tutti conservano la rotta precedente. La richiesta rimane occupata fino
al ritiro dell'esito dal task principale, anche dopo la chiusura del file.
Un nuovo tentativo richiede lo stesso comando esplicito. Il doppio clic torna agli itinerari integrati.
Non rimuovere il supporto durante la lettura. Il worker vive fino al riavvio.

Da firmware/os eseguire `bash tests/console_app_host/run.sh`. La prova
attraversa app_main con UART e scheduling simulati, confronta la banda
RGB565 tramite il digest dell'intero quadro e controlla la prima svolta
a 67 m dopo il fix nuovo. Copre anche file troncato e registrazione attiva.
Restano da misurare stack di entrambi i task, heap minimo e tempi FAT
su scheda. Nessun pannello fisico coinvolto.

Confronto ESP32-S3 con ESP-IDF v5.4.1, due directory di build e due
sdkconfig nuovi, stessi defaults in ordine di tools/build_bench_matrix.sh
per gnss-sd-nav. Unica differenza nella configurazione effettiva,
MOTOLINK_LOCAL_GPX_BENCH. Valori in byte da idf.py build size.

| Opzione | motolink.bin | Liberi su 1048576 | DIRAM usata | DIRAM residua |
|---|---:|---:|---:|---:|
| Spenta | 751824 | 296752 | 93071 | 248689 |
| Attiva | 757296 | 291280 | 110023 | 231737 |

Il delta netto comprende il riuso della banda. La DIRAM residua del
linker non misura la memoria libera a runtime.

### Errore di lettura e nuovo tentativo nello stesso avvio

La prova Linux in `tests/console_app_host/run.sh` usa il comando reale di
app_main e lo stream di test gpx_fault.cpp. Prima verifica il file assente.
In un unico avvio carica la fixture, poi interrompe la seconda lettura con
EIO dopo 192 byte. Due richieste vengono rifiutate, durante la lettura e
dopo fclose prima del ritiro. Il digest resta invariato a posizione uguale.
La rotta precedente segue il fix successivo da 67 a 62 m. L'export V1
verifica tre punti a 14, 15 e 16 secondi di uptime senza scarti. Dopo STOP
un nuovo comando ricarica la fixture e la freccia attende il fix seguente.

Build sperimentale ESP-IDF 5.4.1 con diagnostica distinta, 757440 byte
di immagine e 110031 di DIRAM statica. Il test simula un errore restituito
dal filesystem. Non misura la durata di una lettura bloccata, la risposta
di una scheda rimossa o la memoria minima dei task sul dispositivo.

### Preparare DEMO.GPX su PC

Da `firmware/os`, scegliere un GPX completo e una destinazione nuova.
Esempio locale con una traccia sintetica, in una directory temporanea:

```sh
out=$(mktemp -d)
python3 -B tools/prepare_bench_gpx.py tests/demo_left.gpx "$out/DEMO.GPX" --turn 3:left
```

Sostituire il percorso di ingresso con l'export GPX completo scelto.
La traccia da sola non fornisce indicazioni. Usare il comando solo per
una prova che richieda esplicitamente la sinistra al punto 3 (da 1).
Il programma non verifica se la svolta corrisponde alla strada. Il profilo
USB non accetta altre manovre. La copia conserva ordine e coordinate
senza arrotondare, omette quote, tempi e metadati e non contiene la svolta.
Sono necessari 4–512 punti in un unico segmento continuo, al massimo
7 decimali significativi dopo la virgola, entro i limiti geometrici del
banco. Nessuna sovrascrittura. Conservare l'originale separatamente.

A scheda spenta usare le copie preparate come DEMO.GPX o DEMO1.GPX fino a DEMO9.GPX nella radice della
microSD senza sostituire file esistenti. A registratore fermo inviare
il comando indicato dal preparatore, con la cifra se il file è numerato.
Attendere `loaded` e un nuovo fix. Il preparatore non accede alla scheda.

Verifica senza dispositivo da `firmware/os` con `bash tests/run_bench_host.sh`.
In una singola sessione simulata di app_main la fixture di tests/bench_copy_flow.py
produce un export V1 con quota e dichiarazione XML. Il rifiuto dell'originale
lascia invariati i pixel della svolta a 67 m. La copia sostituisce la rotta,
oscura la freccia e mostra 90 m solo al fix seguente. La prova usa posizioni
sintetiche e non certifica la guida su strada.

### Deviazione nel banco GNSS locale

La schermata FUORI ROTTA richiede due fix validi distinti e consecutivi
classificati too_far dal matcher, distanti al massimo 3000 ms tra loro.
Il primo mantiene VERIFICA POSIZIONE. Un aggiornamento del layout non
vale come nuovo fix. La perdita GPS, una proiezione ambigua o non valida
e un cambio di itinerario azzerano la conferma. La distanza è relativa
alla sola polilinea locale, senza stima della strada percorsa o ricalcolo.

Da firmware/os, python3 -B tests/gpx_demo_test.py confronta le due viste
RGB565 sullo stesso replay. Dopo il vertice ambiguo, il primo fix confermato
mostra la successiva sinistra a 34 m, senza riproporre la destra passata.
Da verificare al banco rumore GNSS, cadenza dei fix e leggibilità fisica.

Verifica target della deviazione, commit `de96da5` con ESP-IDF 5.4.1
su ESP32-S3. Da firmware/os eseguire
`bash tools/build_bench_matrix.sh gnss-sd-nav`. La verifica del profilo
e della partizione ha misurato 751952 byte di immagine e 296624 byte
liberi su 1048576. Nessuna misura di esecuzione sul dispositivo.

### Fine della rotta locale

TRATTO FINALE compare in entrambe le viste quando la posizione è fresca,
la proiezione è univoca e non ci sono più manovre da mostrare. Dopo
l’ultima svolta esplicita può comparire anche prima dell’ultimo segmento.
Questa indicazione anticipata non abilita la conferma di arrivo. La
distanza residua segue tutti i segmenti fino al termine, arrotondata per eccesso al metro
prima della normale formattazione in m o km. Non misura la precisione GPS.
La distanza scompare con VERIFICA POSIZIONE o ATTESA GPS. Il valore
arrotondato non determina l’arrivo.

FINE ROTTA richiede una proiezione univoca all'interno dell'ultimo
segmento seguita da una proiezione univoca alla sua progressiva finale.
Il matcher limita la proiezione agli estremi del segmento. Un fix isolato
vicino o oltre il termine non basta. La schermata resta visibile finché
la proiezione conferma il termine. Ambiguità, deviazione, perdita GPS,
intervallo superiore a 3000 ms o nuova rotta interrompono la sequenza.
Se il tratto finale è troppo breve per campionarlo, l'arrivo può restare
non confermato. La fine della traccia non attesta il raggiungimento
di una destinazione stradale e non arresta il registratore.

Su PC `python3 -B tests/gpx_demo_test.py` verifica le due viste a 240 px,
la perdita GPS prima e dopo il termine e il passaggio ambiguo sul vertice.
Con la stessa build gnss-sd-nav sopra indicata, immagine di 752208 byte
e 296368 liberi. Restano da misurare sul banco l'effetto della cadenza
e degli errori GNSS sull'ultima proiezione e la resa sul pannello.

### Indicatore di registrazione sul banco GNSS e SD

Su `gnss-sd-nav` l’opzione locale `CONFIG_MOTOLINK_TRIP_MARK_BENCH=y`
abilita l’indicatore sul renderer sincrono 240×240 senza IMU. Di norma
è disattivata. Anche `n16r8-gpx` e `n16r8-lcd` mostrano lo stesso
indicatore nella banda RGB565 esistente, senza timer,
lampeggio, gesto o LED. Rimane separato dalle indicazioni di navigazione.

- AVVIO... indica START accettato, in attesa della prima scrittura riuscita.
- REC compare dopo la prima scrittura riuscita e resta durante una pausa GPS.
  Indica acquisizione attiva, senza garanzia di scrittura o continuità.
- SALVO... indica STOP accettato e chiusura in corso. Attendere l’esito.
- NO FILE indica viaggio vuoto o salvataggio fallito. Può restare un .part.
- PARZIALE indica file pubblicato con scarti del registratore.

Nessun testo dopo un salvataggio senza scarti. L'assenza di testo non
conferma il salvataggio. L'avviso sparisce al successivo START accettato.
Consultare GNSS_TRIP_DISPLAY per il dettaglio.

Da firmware/os eseguire `bash tests/console_app_host/run.sh`. La prova
confronta le bande prima e dopo il testo in entrambe le viste, compresi
perdita GPS, coda piena, rinomina fallita e nuovo viaggio. Il rettangolo
di verifica è x=75..164 e y=30..43, con origine zero. I due cambi di stato
a errore e riavvio del viaggio avvengono senza un nuovo fix. Restano da
verificare leggibilità sul pannello e comportamento della microSD reale.

### N16R8 con import locale e indicatore di registrazione

Prova separata, disattivata di default. Dal checkout pulito con ESP-IDF
5.4.1 attivo, in `firmware/os/espidf`, usare due configurazioni nuove.
La seconda aggiunge solo `CONFIG_MOTOLINK_N16R8_GPX_BENCH=y`. La mappa
candidata SPI e SDMMC resta quella di n16r8-nav, con BLE attivo e CAN spento.

```bash
out=$(mktemp -d)
cfg='sdkconfig.defaults;sdkconfig.bench.defaults;sdkconfig.bench.gnss-sd-async.defaults;sdkconfig.bench.n16r8-async.defaults;sdkconfig.bench.n16r8-ble.defaults;sdkconfig.bench.n16r8-nav.defaults'
idf.py -B "$out/nav" -D SDKCONFIG="$out/nav.config" -D "SDKCONFIG_DEFAULTS=$cfg" build size
idf.py -B "$out/gpx" -D SDKCONFIG="$out/gpx.config" -D "SDKCONFIG_DEFAULTS=$cfg;sdkconfig.bench.n16r8-gpx.defaults" build size
grep -Fx CONFIG_MOTOLINK_N16R8_GPX_BENCH=y "$out/gpx.config"
```

Misure in byte della prova con partizione applicativa da 1 048 576 byte.
Il margine è calcolato sul file motolink.bin. DIRAM include anche codice.

| Build | Immagine | Margine | .data + .bss | DIRAM usata |
|---|---:|---:|---:|---:|
| n16r8-nav | 942816 | 105760 | 45760 | 127559 |
| con import e indicatore | 948704 | 99872 | 62720 | 144519 |

Il costo statico aggiuntivo è in .bss. Misurare al banco i minimi di
stack e heap durante l'import e poi durante la registrazione, insieme
ai tempi reali della SD e alla ricezione indipendente sul telefono.

Da `firmware/os`, eseguire `bash tests/run_bench_host.sh`. La prova
`PASS: integrated GPX` usa app_main, DEMO.GPX sintetico e il comando
USB esplicito `GPX_LOAD 3 LEFT`. Due fix avanzano durante la lettura
del worker. Il primo suggerimento sulla rotta caricata è sinistra a 54 m.
L'API GATT simulata accetta 25 campioni su 27, con una pausa durante la
riconnessione ai tick 3 e 4 e ripresa con il campione del tick 5. Durante il viaggio
la stessa richiesta restituisce `gpx_busy`. Il file finale supera la
verifica V1 con i tre punti attesi e zero scarti. La prova confronta
i digest RGB565 prima, durante e dopo l'indicatore sulla minimappa.
Dopo un secondo file invalido e il ritorno a Solo freccia, la svolta
rimane a sinistra e la distanza scende a 38 m. Il renderer usa al massimo
otto bande per ciclo e consumo sincrono. Nessun pannello fisico coinvolto.

Nel solo overlay GPX, per ciascuna fase del ciclo di memoria USB
(prima dell'import, durante la registrazione, dopo la chiusura), usare
il marcatore di fase esistente seguito dalle risposte a `BENCH_BOOT`,
`BENCH_INFO`, `BENCH_STACK`, `BENCH_STACK_SD`, `BENCH_BOOT` in quest'ordine.
Usare lo stesso avvio e il digest ELF della build effettiva.
Il confronto offline `tools/bench_memory.py` accetta questi gruppi
di sei righe e conserva il supporto per le acquisizioni precedenti.
`min_free_sd_stack_bytes` è il minimo storico di stack libero del task
gnss_sd che legge e registra. Un worker assente restituisce null e
impedisce il confronto. Senza conferma dell'avvio il risultato rimane
inconcludente. I minimi di main, worker e heap interno possono riferirsi
a istanti diversi. I task interni dello stack Bluetooth restano esclusi.

### Controllo offline di più manovre

Da `firmware/os` con Python 3 e un compilatore C++11 su PC:

```sh
python3 -B tools/preflight_gpx.py tests/demo_track.gpx --turn 2:straight --turn 3:right
```

Il controllo prepara in memoria la geometria normalizzata e compila in una
directory temporanea il parser e la sessione del firmware. Mostra le svolte
esplicite in ordine di percorso, con punto GPX da 1, vertice interno da 0 e
distanza cumulativa geometrica in millimetri (`chain_mm`). Non verifica la
direzione su strada. Non crea un file da trasferire né contatta la scheda.

`usb_command: null` indica che il comando attuale non rappresenta la sequenza.
Solo `--turn 3:left` da sola corrisponde a `GPX_LOAD 3 LEFT` dopo la
preparazione separata di DEMO.GPX. Le manovre restano esterne al file.

Per vedere i pixel della stessa sessione su PC con Pillow, aggiungere
`--preview ../../../simulazione.png` e da 1 a 12 opzioni `--rmc` al controllo.
Esempio con un fix sintetico per la traccia di prova:

```sh
python3 -B tools/preflight_gpx.py tests/demo_track.gpx --turn 2:straight --turn 3:right \
  --preview ../../../simulazione.png --rmc '$GNRMC,120001,A,4500.015,N,01000.000,E,1,0,230324*00'
```

Usare un file nuovo fuori dal repository. Ogni RMC valido produce un
fotogramma 240×240 dall’alto verso il basso, a passi simulati di 500 ms.
Il campo `simulated_frames` riporta le indicazioni effettive. Una posizione
ambigua può dare `none` anche se ci sono svolte programmate.
