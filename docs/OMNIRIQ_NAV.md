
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
