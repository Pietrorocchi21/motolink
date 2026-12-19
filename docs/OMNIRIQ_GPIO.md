# Omniriq OS · risorse dei due banchi ESP32-S3

Direzioni viste dall’ESP32-S3. Mappa software per la revisione del banco. Il cablaggio fisico resta da verificare.

| GPIO | gnss-imu-nav | gnss-sd-nav | Verso e funzione |
|---|---|---|---|
| 0 | Pulsante | Pulsante | Ingresso attivo basso, verificare BOOT e strapping |
| 2 | LED | LED | Uscita attiva bassa |
| 4 | UART1 RX | UART1 RX | Ingresso GNSS a 9600 baud, TX non assegnato dal driver |
| 5 | SPI CS | — | Uscita selezione BMI270 |
| 6 | BMI270 INT | — | Ingresso con pull-down, fronte di salita configurato |
| 11 | SPI MOSI | — | Uscita verso BMI270 |
| **12** | **SPI SCLK** | **SDMMC D0** | Uscita clock IMU oppure dati SD bidirezionali |
| **13** | **SPI MISO** | **SDMMC CMD** | Ingresso da IMU oppure comandi e risposte SD bidirezionali |
| 14 | — | SDMMC CLK | Uscita clock SD |
| 43 / 44 | UART0 | UART0 | TX uscita / RX ingresso standard ESP32-S3 a 115200 baud, verificare ponte USB-UART |

Il trattino indica che il relativo driver è spento. SPI host numerico 2 (SPI3_HOST), modo 0, 1 MHz. SDMMC nativo slot 0 a un bit, D1–D3, CD e WP scollegati nel driver. BLE periferica solo nel profilo IMU, senza GPIO dedicati. Client BLE, CAN e monitor alimentazione disabilitati in entrambi. Il renderer usa memoria, senza bus display configurato.

## Derivazione e limiti

In `firmware/os`, `tools/build_bench_matrix.sh` sovrappone ai default ESP-IDF del progetto quelli di banco, poi `gnss-imu-nav` oppure `gnss-sd-async` seguito da `gnss-demo`. Vedere `espidf/sdkconfig*.defaults`, `espidf/main/app_main.cpp`, `include/motolink/board_bus_pins.hpp` e i driver in `src/{board,gnss_uart,imu_spi,storage}.cpp`. UART0 usa i pin predefiniti del target.

Kconfig può escludere funzioni dipendenti come il registratore asincrono quando si abilita l’IMU. Se IMU e storage restano entrambi attivi, lo static_assert di `src/board.cpp` invoca `profile_supported` durante la compilazione e impedisce la creazione del firmware. Il conflitto riguarda due protocolli e due GPIO. Cambiare soltanto CS non lo risolve.

Prova PC sui due profili separati con gli assert di board.cpp e valori degli overlay nell’ordine indicato. Entrambi i profili singoli passano. Applicando i default SD asincroni e demo sopra quelli IMU si ottiene “BMI270 SPI and microSD SDMMC share GPIOs on this board profile; disable one before building.” Verifica di regressione dei vincoli in `tests/board_bus_pins_test.cpp`.

Prima di collegare i moduli verificare revisione e schema della scheda, pin effettivamente esposti, BOOT, LED, ponte seriale, livelli elettrici, pull-up SD, supporto SDMMC del lettore e uscita INT del breakout BMI270. Disattivare un driver non isola elettricamente un modulo collegato. Nessuna assegnazione alternativa approvata.

## Candidata di compilazione ESP32-S3 · ESP32-S3-DevKitC-1-N16R8 v1.1

Ambito limitato alla scheda Espressif v1.1 con WROOM-1, flash 16 MB e PSRAM octal 8 MB. Ipotesi per il progetto, senza autorizzazione al cablaggio.

| Segnale BMI270 SPI3 modo 0, 1 MHz | Attuale | Candidato | Verso ESP32-S3 |
|---|---|---|---|
| SCLK | GPIO12 | GPIO9, J1 posizione 15 | uscita |
| MISO | GPIO13 | GPIO10, J1 posizione 16 | ingresso |

Entrambi sono I/O esposti. La matrice GPIO permette di instradare segnali periferici oltre alle funzioni native FSPIHD e FSPICS0 indicate nella tabella J1. La modifica minima conserva MOSI 11, CS 5, INT 6 e SDMMC a un bit su CLK 14, CMD 13 e D0 12. Evita anche le funzioni UART1 native di 17/18.

Sono esclusi SPI0/1 e memoria su 26–32 e 33–37 (in particolare 35–37 pur presenti sui connettori), USB D−/D+ 19/20, strapping 0/3/45/46, UART0 43/44, JTAG 39–42, RGB 38 (48 nella revisione iniziale), RX GNSS 4, LED software 2 e CAN inattivo 7/8. GPIO0 è già BOOT/pulsante. Il LED software su 2 non pilota il LED RGB di bordo. Nessun display assegnato.

### Fonti primarie Espressif

- [Guida v1.1, codici d’ordine, J1/J3 e revisioni](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html)
- [Schema v1.1 del 30 novembre 2022, foglio 2, reti GPIO9 e GPIO10 su J1](https://dl.espressif.com/dl/schematics/SCH_ESP32-S3-DevKitC-1_V1.1_20221130.pdf)
- [ESP-IDF 5.4.1, GPIO Matrix e restrizioni ESP32-S3](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/peripherals/gpio.html)

### Verifica e dati mancanti

Da `firmware/os` con ESP-IDF 5.4.1 eseguire `bash tools/build_bench_matrix.sh n16r8-async`. Questa è la build di riferimento senza BLE. Richiede GNSS, BMI270, SDMMC e registratore asincrono. BLE periferica e client, CAN e rotta demo sono spenti. Il codice SDK Bluetooth resta disponibile senza avvio del servizio. Il vincolo originale continua a rifiutare i bus sovrapposti. Senza worker asincrono la candidata fallisce in compilazione.

Il boot inizializza UART1, SPI3 con DMA automatico e infine SDMMC nativo slot 0, senza condividere un host SPI. Il mount è sincrono prima del ciclo. Solo dopo il mount si crea il task gnss_sd (4096 byte, priorità 4). Se manca il worker la registrazione resta indisponibile. Il ciclo riceve un puntatore nullo per la sincronizzazione SD e campiona la IMU se inizializzata. BLE senza inizializzazione restituisce unavailable. Il worker rilascia il mutex prima delle operazioni su file. Il log resta GNSS V1. Nessuna registrazione dei campioni IMU.

Prove PC con `bash tests/devkitc_v11_candidate.sh` e `bash tests/run_bench_host.sh`. Mappa originale e candidata provate con driver SPI e SDK simulato. Nel ciclo app_main con init simulata, la prima fwrite di un record GNSS resta sospesa in un thread separato per cinque letture IMU simulate. La prova di saturazione produce nove record validi su dieci e saved_with_drops. Il tempo del test è sintetico. Verificare su scheda disponibilità DMA e heap dopo mount, stack dei due task, frequenza effettiva di polling e saturazione sotto carico.

Prima di valutare l’integrazione servono revisione PCB e sigla del modulo effettivo, modello e schema del breakout BMI270 (SPI, livelli logici, CS e INT), del lettore microSD (SDMMC nativo, pull-up, eventuali traslatori) e del GNSS (livello TX e alimentazione). Display e relativo bus da definire. Restano da verificare alimentazione, temporizzazioni e integrità dei segnali sotto carico.

### Variante sperimentale n16r8-ble

In `firmware/os` eseguire `bash tools/build_bench_matrix.sh n16r8-ble n16r8-async` con ESP-IDF 5.4.1. La variante richiede sia BLE periferica sia il consenso di compilazione `MOTOLINK_N16R8_BLE_BENCH`, spento di default. Mantiene GPIO9/10, CAN e client BLE disabilitati, worker SD obbligatorio e log GNSS V1. BLE si inizializza dopo SPI e prima del mount. Il ciclo usa la telemetria IMU esistente senza accedere al file.

| Build ESP32-S3 | Immagine bin in byte | .dram0.data | .dram0.bss | Somma DRAM in byte |
|---|---:|---:|---:|---:|
| n16r8-async | 792160 | 13344 | 26664 | 40008 |
| n16r8-ble | 935920 | 17800 | 27576 | 45376 |

Differenza di 143760 byte di immagine e 5368 byte di DRAM statica nelle due sezioni ELF. Restano da misurare heap dinamico Bluetooth, memoria DMA dopo il mount, stack e latenza su scheda. Nessuna convalida elettrica.

`bash tests/console_app_host/run.sh` esegue app_main e BLE di produzione con periferiche simulate. Con sottoscrizione attiva confronta 19 frame distinti per esecuzione, inclusi cinque durante la prima scrittura sospesa. Il contatore alla lettura prima del campione 18 indica 17 notifiche accettate oppure zero se l’API le rifiuta tutte. Entrambe le esecuzioni finalizzano otto record GNSS con CRC valido e file identici. Questa prova resta entro la capacità della coda. La prova separata di saturazione continua a verificare la segnalazione degli scarti.

### Variante n16r8-nav

Da `firmware/os` eseguire `bash tools/build_bench_matrix.sh n16r8-nav`. Variante esplicita di n16r8-ble con percorso sintetico, renderer RGB565 e minimo heap interno su richiesta. CAN e client BLE rimangono spenti. Nessun display collegato. Il task principale usa lo stesso buffer di 16 righe, fino a otto bande per ciclo. Il worker SD non usa il buffer.

Il test PC blocca la prima scrittura, perde il fix durante la disconnessione, completa il quadro senza indicazioni e riprende la guida con la nuova sottoscrizione. Verifica gli hash dei pixel e due segmenti GPX. La prova di saturazione aggiunge una posizione per ciclo e rifiuta bande ai cicli 2, 4 e 6. In precedenza ogni posizione azzerava il progresso e nessuna freccia terminava. Ora il renderer conserva solo fotogramma logico e geometria della manovra in corso fino al completamento, poi usa la posizione più recente. Perdita del fix, stato, layout, percorso e manovra hanno precedenza. Il destinatario deve tornare disponibile per completare la cancellazione. Tempi di rendering, margine di memoria e frequenza reale di aggiornamento restano da misurare.

### Geometria GPX locale nel profilo integrato

Da `firmware/os`, con ESP-IDF 5.4.1, eseguire `bash tools/build_bench_matrix.sh n16r8-nav --gpx tests/demo_track.gpx --turn 3:left`. Il terzo punto (indici da 1) e il verso sono espliciti. Il GPX fornisce la geometria. Il convertitore scrive solo nella copia temporanea. Il comando senza profilo `--gpx` conserva il banco gnss-demo. Le coordinate sono incorporate nell’immagine, da tenere privata.

Nel test PC con app_main due posizioni interne ai segmenti danno sinistra a 84 e 67 m, separate da perdita del fix. Il log GNSS V1 salva tre punti validi in due segmenti GPX. La prova VERTEX_FIX mantiene la guida sul vertice rettilineo e a circa 1,86 m sui due lati. Due tratti consecutivi con prodotto scalare positivo possono condividere il minimo se almeno una proiezione si arresta sul vertice comune. Due proiezioni interne concorrenti restano ambigue anche su una curva lieve. Un terzo candidato nella soglia, un incrocio o una inversione mantengono la protezione per ambiguità.
