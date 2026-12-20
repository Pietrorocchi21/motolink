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
