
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

Con CONFIG_MOTOLINK_GNSS_DEMO_ROUTE attivo (ad esempio n16r8-nav),
app_main legge una volta per ciclo il pulsante di servizio. Una pressione
breve alterna Solo freccia e Con minimappa. L'evento arriva dopo la
finestra di doppio clic di 400 ms dal rilascio stabilizzato. Due rilasci
brevi stabilizzati entro la finestra selezionano l'altro itinerario demo.
Restano il feedback LED e la gestione separata delle pressioni lunghe,
incluso il blocco del riavvio durante una registrazione asincrona attiva.

La scelta vive in RAM. Senza fix rimane ATTESA GPS e la vista scelta
si applica alla successiva posizione confermata. Al riavvio si riparte
da Solo freccia. Il profilo ordinario ha questa demo disattivata.
Il replay esercita le viste via software e non configura il dispositivo.
Nessun salvataggio della preferenza in NVS o comando BLE.

La prova tests/status_host/test.cpp usa GPIO simulato, ServiceButton,
il gestore della demo usato in app_main, NMEA sintetico e bande RGB565.
Prima della correzione si perdeva il secondo clic se il fronte di pressione
superava i 20 ms di antirimbalzo alla scadenza del primo clic e il
pulsante risultava già rilasciato al campionamento successivo.
Ora vengono emessi due eventi brevi distinti. Sul banco verificare i
tempi del pulsante reale sotto carico e il feedback LED con e senza fix.
