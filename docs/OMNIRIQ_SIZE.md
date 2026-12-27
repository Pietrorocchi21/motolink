# Confronto flash ESP32-S3

Dalla radice di un checkout pulito, con ESP-IDF 5.4.1 attivo, eseguire

```bash
dir=$(mktemp -d)
git rev-parse HEAD > "$dir/revision"
python -m pip show esp-idf-size | grep '^Version:' > "$dir/size-version"
bash firmware/os/tools/build_bench_matrix.sh --size-report n16r8-nav n16r8-ble \
  > "$dir/images.jsonl" 2> "$dir/sizes.log"
```

Usare i risultati solo se il comando termina con successo. Ogni profilo usa
una directory di build e un sdkconfig nuovi. Il file JSONL contiene una riga
per immagine. Leggere bytes, app_partition_bytes e app_free_bytes per la
capienza effettiva. Nel log privato cercare i due marcatori
`ESP-IDF size report`. Per ciascuno la prima tabella CSV di esp_idf_size
raggruppa per archivio, la seconda per oggetto. Sono due viste degli stessi
byte. Non sommarle. Il comando elimina mappe, ELF e binari temporanei.

Il componente libmain.a comprende anche i sorgenti Bosch. Usare le righe
bmi2.c.obj e bmi270.c.obj per distinguerli. Separare codice in flash,
costanti in flash e sezioni caricate in RAM. La BSS non occupa altrettanti
byte nell’immagine. Header, allineamento e altri costi del formato rendono
la dimensione del binario il riferimento per il margine. Non dedurre da
questi valori l’heap libero, lo stack o i tempi sul dispositivo.

## Riferimento misurato

Sorgenti firmware 2913e58, ESP-IDF 5.4.1, esp-idf-size 1.8.0, rotte
predefinite. Valori in byte. Ogni colonna somma le righe fino al totale
delle sezioni mappate. La descrizione applicativa è conteggiata a parte.

| Sezioni in flash | n16r8-nav | n16r8-ble |
|---|---:|---:|
| Progetto .text | 34 345 | 30 255 |
| Progetto .rodata | 798 | 590 |
| Bosch .text | 5 657 | 5 657 |
| Bosch .rodata | 8 270 | 8 270 |
| Altri archivi SDK e runtime .text | 602 757 | 601 892 |
| Altri archivi SDK e runtime .rodata | 165 792 | 165 156 |
| .appdesc | 256 | 256 |
| Differenza fra totali di sezione e attribuzioni per archivio | 7 779 | 7 746 |
| **Totale mappato** | **825 654** | **819 822** |
| Sezioni inizializzate in RAM incluse nell’immagine | 115 982 | 115 982 |
| Differenza fra file e stima ESP-IDF | 140 | 148 |
| **File .bin** | **941 776** | **935 952** |
| **Liberi nella partizione da 1 048 576** | **106 800** | **112 624** |

Per ripetere il calcolo, sommare Flash .text e .rodata separatamente
nelle righe degli archivi escluso libmain.a. Da libmain.a sottrarre i due
oggetti Bosch. Le attribuzioni del linker non identificano necessariamente
il proprietario originario di ogni costante. In particolare i 112 646 byte
di .rodata attribuiti a libesp_app_format.a nel profilo nav non dimostrano
un descrittore duplicato. La sezione .appdesc misura 256 byte.

libbt.a e libbtdm_app.a da soli pesano 318 405 byte di codice flash nel
profilo nav e 318 393 nel profilo ble. Il componente bt richiede esp_wifi
in components/bt/CMakeLists.txt di ESP-IDF 5.4.1. Togliere la dichiarazione
diretta dal progetto lascerebbe la dipendenza transitiva. Il delta di 5 824
byte fra i file include 4 298 byte aggiuntivi attribuiti a libmain.a.
Nessuna funzione è stata rimossa per ottenere questi valori.

## Capacità per un futuro aggiornamento a due slot

### Fatti disponibili

Il riferimento aggiornato include BENCH_BOOT. Le ultime build ESP32-S3
con ESP-IDF 5.4.1 del blocco 5bdeeae hanno prodotto i seguenti file.
I sorgenti e le configurazioni di build sono invariati fino a 17781e8.
I valori precedenti in questa pagina restano il confronto storico.

| Profilo | File in byte | Margine nella factory attuale |
|---|---:|---:|
| n16r8-nav | 942 192 | 106 384 |
| n16r8-ble | 935 952 | 112 624 |

La configurazione in `firmware/os/espidf/sdkconfig.defaults` seleziona
16 MB, ossia 16 777 216 byte. Il [modello candidato N16R8](OMNIRIQ_GPIO.md)
dichiara la stessa capacità nominale. La PSRAM non entra nel calcolo.
La capacità della singola scheda resta da leggere e confermare.

La [tabella effettiva del banco](OMNIRIQ_USB.md) usa 65 536 byte iniziali
per regioni riservate, bootloader, tabella, NVS e PHY, poi una factory da
1 048 576 byte. Il controllo check_factory.py richiede single app e rollback
disabilitato. Il file espidf/partitions.csv rimane escluso. La sua ultima
regione termina a 0x1512000 + 0xAEE000 = 0x2000000, cioè 32 MiB.
Non è una base valida per la candidata.

### Ipotesi di ingombro, senza piano di installazione

Secondo [Espressif, partizioni](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-guides/partition-tables.html)
e [OTA](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/system/ota.html),
considerare due slot applicativi, inizi allineati a 64 KiB e 8 KiB per
otadata. Qui si arrotonda anche la dimensione di ogni slot a 64 KiB
per tenere contigui i due slot, con otadata conteggiata dopo entrambi.
Si dimensiona ogni slot per la maggiore delle due immagini, in modo
da poter contenere due versioni dello stesso profilo.

| Ipotesi | Slot singolo | Totale in byte | Differenza rispetto a 16 MiB |
|---|---:|---:|---:|
| Due slot, senza factory | 983 040 | 2 039 808 | 14 737 408 |
| Due slot più factory attuale | 983 040 | 3 088 384 | 13 688 832 |
| Due slot da 1 MiB più factory attuale | 1 048 576 | 3 219 456 | 13 557 760 |

### Confronto con il caso sintetico di [factory_test.py](../firmware/os/tests/factory_test.py)

Due slot da 1 MiB senza factory, con 8 KiB di metadati dopo il secondo,
occupano 2 170 880 byte inclusi i primi 64 KiB. Restano 14 606 336 byte
fuori da queste regioni. Ciascuna immagine entra in uno dei due slot.

| Build ESP32-S3 di riferimento | Immagine in byte | Margine per slot |
|---|---:|---:|
| n16r8-gpx · 66d0c70 | 951 248 | 97 328 |
| n16r8-lcd · d9d598f | 961 712 | 86 864 |

Sono build distinte già misurate. Prima di decidere va dimensionata anche
l’immagine finale. Il primo slot occuperebbe la sede della factory attuale.
Il controllo offline `check_factory.py --compare-layout` verifica capienza
e conservazione di NVS e PHY. Restano da provare la transizione dal layout
attuale, il primo avvio, la compatibilità dei dati e il ritorno dopo interruzione.
Il [recupero seriale attuale](OMNIRIQ_USB.md) presuppone la tabella originale.
Per la proposta serve un recupero validato separatamente, come indicato nella
[specifica](OMNIRIQ_OTA.md).

### Ricalcolo delle ipotesi storiche

Ricalcolo offline con le dimensioni misurate. Per nuove build sostituire
i due valori con i campi bytes del rapporto JSONL descritto sopra.

```python
images = [942192, 935952]
aligned = ((max(images) + 65535) // 65536) * 65536
for factory, slot in [(0, aligned), (1048576, aligned), (1048576, 1048576)]:
    used = 65536 + factory + 2 * slot + 8192
    print(slot, used, 16777216 - used)
```

Lo slot arrotondato lascia solo 40 848 byte oltre l’immagine nav attuale.
Restano da misurare il codice di aggiornamento, eventuali firme e padding,
la crescita delle immagini e le esigenze dei dati persistenti. La differenza
indicata non è spazio autorizzato alla scrittura. Omettere factory escluderebbe
quel percorso di recupero. Mantenerla non prova che il ritorno funzioni.

Prima di decidere servono inventario della flash fisica e dei dati, strategia
di migrazione e compatibilità, verifica di autenticità, gestione del primo
avvio e prove di interruzione e ripristino. Il solo risultato qui è la
compatibilità aritmetica con la capacità nominale. Nessuna modifica al banco.

Per gli stati attesi e le evidenze mancanti consultare la [specifica di primo avvio e ritorno](OMNIRIQ_OTA.md).

## Costo del solo profilo LCD

Ripetere la procedura iniziale da checkout pulito con questa coppia nella
stessa invocazione. La base GPX include già navigazione e import locale.
Il solo interruttore aggiunto è MOTOLINK_N16R8_LCD_BENCH.

```bash
bash firmware/os/tools/build_bench_matrix.sh --size-report n16r8-gpx n16r8-lcd \
  > "$dir/images.jsonl" 2> "$dir/sizes.log"
```

Sorgenti d9d598f, ESP-IDF 5.4.1, esp-idf-size 1.8.0, ESP32-S3.
Valori in byte. Per ogni profilo leggere il primo riepilogo della mappa
e le sezioni ELF dopo il relativo marcatore Building.

| Misura | n16r8-gpx | n16r8-lcd | Differenza |
|---|---:|---:|---:|
| Immagine .bin | 950112 | 961712 | +11600 |
| Liberi nella partizione da 1048576 | 98464 | 86864 | −11600 |
| Used Flash size | 833978 | 837898 | +3920 |
| .dram0.data | 17800 | 25480 | +7680 |
| .dram0.bss | 44960 | 45160 | +200 |
| Somma data e bss | 62760 | 70640 | +7880 |
| Used stat D/IRAM (include data e bss) | 144559 | 152439 | +7880 |
| Used static IRAM | 16383 | 16383 | 0 |

Il delta del binario comprende 3920 byte di sezioni flash e 7680 di
dati inizializzati. La mappa attribuisce l’intero aumento di .data ad
app_main.cpp.obj, coerente con lcd_pixels (240 × 16 × 2). La BSS cresce
di 200 byte senza equivalente nel binario. Il buffer separato serve anche
in caso di errore del ponte, quando il DMA potrebbe trattenere la banda
mentre il percorso alternativo usa raster_scratch. Non accorpare i buffer
senza dimostrare il rilascio. I 4096 byte richiesti alla creazione del task
LCD sono una richiesta dinamica. Misurare sul banco heap e margine di stack.

Il verificatore controlla anche i marcatori BENCH_LCD e IMU_TIMING nel
binario LCD e la loro assenza nella base GPX. La presenza delle stringhe
non certifica l’avvio del task o il funzionamento di un pannello.
