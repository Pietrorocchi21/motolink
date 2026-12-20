# Due slot e primo avvio · specifica da verificare

Stato proposto per un banco futuro. Il [banco attuale](OMNIRIQ_USB.md)
usa una sola app factory e nessun rollback. La [stima di spazio](OMNIRIQ_SIZE.md)
non abilita questa funzione. Nessun comando qui accede a un dispositivo.

## Contratto eseguibile su PC

Dalla radice eseguire `python3 -B firmware/os/tests/ota_contract_test.py -v`.
La suite host esegue anche questi sette casi. A è una versione OTA valida,
confermata e ancora avviabile. B è lo slot inattivo. Queste sono ipotesi
del modello, inclusa la disponibilità del rollback di ESP-IDF. La migrazione
dalla factory esistente è fuori dal modello.

| Evento | Stato di B | Applicazione attesa |
|---|---|---|
| Interruzione durante la copia o dopo il completamento prima della selezione | Non selezionata | A al riavvio |
| Selezione riuscita di B completa | NEW | A fino al riavvio |
| Primo avvio di B | PENDING_VERIFY | B in prova |
| Evidenze incomplete | PENDING_VERIFY | B senza conferma |
| Nuovo avvio prima della conferma | ABORTED | A, anche al successivo riavvio |
| Tutti i controlli positivi e conferma riuscita | VALID | B anche al riavvio |
| Guasto esplicito e ritorno disponibile | INVALID | A dopo riavvio |
| Ritorno richiesto ma impossibile | Nessuna transizione assunta | Nessun ripristino dichiarato |

I nomi di stato omettono il prefisso ESP_OTA_IMG_. La selezione corrisponde
a esp_ota_set_boot_partition, separata dalla conclusione di esp_ota_end.
Il confronto con esp_ota_get_state_partition riguarda la versione in prova.
La conferma corrisponde a esp_ota_mark_app_valid_cancel_rollback e il rifiuto
a esp_ota_mark_app_invalid_rollback_and_reboot. Un errore di ritorno
ESP_ERR_OTA_ROLLBACK_FAILED non dimostra l’avvio di A.

Il modello propone tre criteri di conferma. La build in esecuzione deve
essere quella prevista, il ciclo principale deve avanzare e i dati devono
essere leggibili senza compromettere il ritorno ad A. Basta un esito
negativo per richiedere il ritorno. Un esito mancante impedisce la conferma.
Questi criteri sono ipotesi di progetto, non verifiche fornite da ESP-IDF.

Ogni scrittura simulata passa per un registro in memoria. Sono ammesse solo
B inattiva e la regione di controllo otadata, che è persistente e cambia
per definizione. Il test verifica elenco delle scritture e valori sentinella
di A, bootloader, tabella, NVS, PHY, dati utente e spazio restante. Il
segnaposto di immagine completa è sintetico. Il modello tratta le transizioni
come atomiche e non simula settori, guasti dentro otadata, firme, usura,
migrazioni o scritture autonome dei driver.

## Riferimenti Espressif 5.4.1

- [Stati e sequenza di rollback](https://docs.espressif.com/projects/esp-idf/en/v5.4.1/esp32s3/api-reference/system/ota.html#rollback-process)
- [Bootloader, passaggio da PENDING_VERIFY ad ABORTED](https://github.com/espressif/esp-idf/blob/v5.4.1/components/bootloader_support/src/bootloader_utility.c#L363-L365)
- [Esiti della conferma e del rifiuto esplicito](https://github.com/espressif/esp-idf/blob/v5.4.1/components/app_update/esp_ota_ops.c#L752-L768)

## Decisione di adozione e prove ancora necessarie

**Decisione attuale: sospesa.** Il ripristino seriale attuale è un percorso
di assistenza per la sola app factory, con immagine affidabile e tabella
compatibile. Il controllo offline del piano non dimostra che una scheda
danneggiata sia recuperabile. Non offre una seconda versione avviabile.
Il modello PC inizia invece con due slot già disponibili e una A valida.

Prima di autorizzare un prototipo dedicato, conservare privatamente

- [ ] Revisione esatta di scheda e modulo, capacità letta sul dispositivo,
  inventario delle regioni effettive e dati da preservare, compresi quelli
  non descritti nella tabella. Definire conservazione e ripristino dei dati.
- [ ] Manifest delle due app finali, versione IDF, configurazioni generate,
  identificativi del bootloader e della tabella, occupazione effettiva con
  firme e allineamenti. Verificare indipendentemente la compatibilità
  con le protezioni e la politica di autenticità già adottate.
- [ ] Decisione su factory e strategia di migrazione dalla singola app.
  Richiedere prova indipendente del recupero seriale autorizzato su banco
  dedicato prima di affidarsi al ritorno automatico.
- [ ] Definizione degli autotest locali obbligatori per profilo, dei guasti
  bloccanti e della gestione dei controlli incompleti. Verificare le scelte
  con misure di avvio reali. Un telefono assente o la mancanza di fix
  al chiuso non bastano a diagnosticare una build guasta.
- [ ] Prova che le versioni A e B leggano gli stessi dati e che non avvengano
  migrazioni irreversibili prima della conferma. Inventariare separatamente
  eventuali scritture dei servizi SDK durante il normale avvio.

### Scheda di collaudo futuro

Ogni riga parte **non verificata**. Per ciascuna conservare revisione,
manifest A/B, stato iniziale, evento osservato, causa del reset, traccia
di avvio, slot selezionato e in esecuzione, stato OTA, esito delle API e
identità ELF dopo il riavvio e dopo un secondo avvio di controllo.
BENCH_BOOT distingue sessioni ma non identifica lo slot. Non inferire
lo stato OTA dalla sola presenza della console.

| Caso su hardware autorizzato | Evidenza minima di accettazione |
|---|---|
| Interruzione prima della selezione, copia parziale e completa | A riparte in entrambi i casi, nessuna selezione della copia incompleta |
| Interruzione durante la modifica dei metadati | Stato leggibile e coerente, nessun avvio di immagine incompleta, versione valida recuperabile |
| Reset di B in prova, prima della conferma | Traccia di PENDING_VERIFY, poi ABORTED e ritorno stabile ad A |
| Autotest negativo con ritorno disponibile | Rifiuto esplicito, INVALID e A funzionante con i dati precedenti |
| Controlli positivi | Evidenza dei tre controlli prima della conferma, VALID e B stabile |
| Ritorno indisponibile | Errore rilevato, nessuna falsa conferma, procedura di assistenza qualificata |

Per ogni caso confrontare dati sintetici e impronte delle regioni protette
prima e dopo. Le sole impronte non escludono scritture temporanee. Richiedere
anche una traccia delle regioni scritte o cancellate, distinguendo otadata,
slot candidato, operazioni del normale avvio e dati utente. Un cambiamento
inatteso, una traccia incompleta o l’identità incerta della versione di
ritorno sospendono l’accettazione. Ripetere a ruoli invertiti prima di
considerare verificato il riutilizzo degli slot.
