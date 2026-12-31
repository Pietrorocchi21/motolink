# Tempi del banco integrato

Da firmware/os eseguire `bash tests/console_app_host/run.sh`.
Il replay usa app_main, NMEA sintetico, API GATT simulata e un file V1
locale. Il tempo simulato avanza di un secondo per ciclo.

- In app_main lo stesso now in millisecondi dall’avvio serve per leggere
  NMEA, rispondere alla console, offrire la posizione al registratore
  e poi interrogare l’IMU. Il payload BLE conserva il timestamp della
  lettura. Non misura l’istante fisico del campione né la consegna radio.
- V1 registra fix.updated_ms, cioè l’accettazione locale di RMC. Una
  posizione richiede anche dettagli GGA e rotta validi. Il record di
  interruzione delimita i segmenti. La scrittura può avvenire dopo.
  start_ms viene dal comando di avvio, end_ms dalla finalizzazione del
  writer. Nessuno dei due misura l’istante di persistenza sulla scheda.
- GNSS_TIME riporta giorno, mese, anno a due cifre e millisecondi nel
  giorno UTC dichiarato dal ricevitore. L’ultimo fix può essere riletto.
  Senza una corrispondenza temporale misurata non convertire uptime in UTC.
- BENCH_BOOT e IMU_HEALTH consentono di delimitare l’ultima interrogazione.
  Il replay vede il poll precedente già scaduto, perché la console precede
  la nuova lettura. A parità di millisecondo non dedurre un ordine fisico.

| Uptime simulato | Riscontro |
|---|---|
| 31 s | Posizione V1 mentre GATT è disconnesso |
| 49 e 50 s | Stessa ora GNSS, un solo nuovo fix a 49 s |
| 51–58 s | Interruzione V1 a 51 s, otto campioni accettati dall’API senza posizione associabile |
| 59–60 s | Nuovo fix a 59 s, nessuna accettazione GATT |
| 61 s | Ripresa delle accettazioni dopo la nuova iscrizione |

La relazione fra gli eventi è nota nel test perché provengono dallo
stesso processo. V1 e i valori BLE non contengono BENCH_BOOT. Due avvii
possono produrre gli stessi tempi e nomi di file.

## Confronto privato di un viaggio breve

Sul banco n16r8-nav salvare solo le risposte JSON, una per riga,
senza modificare l’ordine. Non includere STATUS, coordinate o prompt.
Usare una sola accensione senza rollover e attendere che l’uptime
avanzi tra gruppi. Inviare insieme le righe di ciascun gruppo.

1. `BENCH_BOOT`, `GNSS_TRIP_START`, `BENCH_BOOT`.
2. Durante la registrazione ripetere almeno una volta `BENCH_BOOT`,
   `IMU_HEALTH`, `GNSS_TIME`, `BENCH_BOOT`.
3. `BENCH_BOOT`, `GNSS_TRIP_STOP`, `BENCH_BOOT`. Conservare anche
   l’esito asincrono saved o saved_with_drops dopo draining.
4. Solo dopo l’esito finale richiedere ancora `BENCH_BOOT`.

Se l’esito arriva dopo `draining` ma prima del secondo marcatore di STOP,
conservare l’ordine ricevuto e acquisire comunque entrambi i marcatori
rimanenti, con uptime crescente. In questo caso il viaggio deve risultare
chiuso entro il primo dei due. Da firmware/os con una copia locale del file finalizzato,
conservando il nome assegnato dalla scheda, eseguire

```bash
python3 -B tools/check_trip_timing.py "$DIR/tempo.jsonl" "$DIR/$FILE"
```

Il limite del file USB è 64 KiB. Il codice 1 con `inconclusive`
indica evidenze mancanti, discordanti o non utilizzabili. Il codice 0
con `compatible_windows` indica continuità dei marcatori USB e coerenza
dei limiti V1, del nome e del controllo d’integrità. Non identifica
univocamente il file fra avvii diversi. Conservare insieme gli originali.

Per ogni gruppo i limiti poll_min_ms e poll_max_ms sottraggono l’età
dell’interrogazione IMU dai due uptime USB. Se differiscono, v1_at_poll
resta indeterminate. Altrimenti fix, break e no_record descrivono solo
la presenza di un record allo stesso millisecondo nel file candidato.
Leggere anche imu. Un poll stale o fallito non è una misura valida.
gnss_at_query riguarda la lettura della console e non il momento del
poll. Nessuna interpolazione, stima di latenza o conversione UTC.

### Lettura dei segmenti

`gps_segments` elenca il primo e l’ultimo fix osservato e il numero di
posizioni per tratto. Gli estremi sono uptime in millisecondi. Nessuna
continuità fisica è garantita tra i fix. Per separare anche i silenzi
oltre una durata scelta aggiungere `--gap-ms N` con lo stesso valore
usato per il GPX. Senza opzione solo i marcatori V1 dividono i tratti.

`gaps` riporta limiti osservati, senza stimare l’istante di perdita.
Con explicit_break, from_ms e to_ms delimitano il vuoto fra fix e
break_ms individua il primo marcatore. In mancanza di un fix estremo
si usa il confine della registrazione. above_threshold segnala solo un
silenzio. before_first_fix e after_last_fix indicano i margini senza
osservazioni. Gli estremi che sono fix restano validi.

`unplaced_polls` rimanda a polls con indice da zero. Distingue una finestra
temporale incerta, un istante esterno al viaggio, un campione non fresco
e l’assenza di un fix allo stesso millisecondo. Anche le coincidenze
sono solo temporali e condizionate alla provenienza del file.
