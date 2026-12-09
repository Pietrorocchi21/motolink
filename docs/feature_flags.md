# Feature gating e configurazione

## Principi
- Il prodotto prevede i livelli hardware Core e Advanced.
- La scelta del livello deve essere persistente.
- Con Core selezionato, le funzioni non disponibili su Core devono essere nascoste, non visualizzate come attive.
- La disponibilità dipende da hardware, configurazione, permessi e servizi realmente integrati.
- Gli stati devono distinguere almeno: incluso, disponibile da configurare, attivo, non connesso, non supportato e Demo.

## Demo
Ogni modulo previsto può essere esplorato in modalità Demo. I dati devono essere chiaramente etichettati come simulati e non devono essere confusi con telemetria o posizione reali.

## Da definire
- Matrice ufficiale Core/Advanced basata su distinta base e firmware.
- Persistenza locale e/o remota della selezione.
- Modello di acquisto e attivazione degli add-on.
- Migrazione dei vecchi identificatori feature e compatibilità.

Le etichette “Pro+” e “Premium” presenti in versioni precedenti non sono una decisione commerciale confermata e non devono essere usate come livelli prodotto senza approvazione.
