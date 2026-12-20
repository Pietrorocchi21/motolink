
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
