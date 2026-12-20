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
