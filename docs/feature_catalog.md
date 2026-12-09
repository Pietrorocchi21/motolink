# Catalogo funzionale MotoLink

Questo catalogo descrive i moduli previsti. **Non rappresenta una lista di funzionalità già implementate.** Ogni modulo deve riportare uno stato esplicito: pianificato, Demo, parziale, implementato e testato, bloccato.

## Moduli previsti per V1

### Esperienza principale
- Home / Dashboard
- Naviga: destinazione, anteprima percorso, distanza alla prossima manovra
- Viaggi: storico, dettagli, esportazione GPX
- Altro: impostazioni, dispositivo, account e gestione moduli

### Guida e telemetria
- Telemetria: velocità, inclinazione da sensore compatibile, dati ECU quando supportati
- Track Mode
- Analisi sessioni e viaggi
- Navigazione, mappe e import/export GPX

### Connettività e sicurezza
- Pairing e stato dispositivo
- Gruppi e condivisione posizione con consenso
- Sicurezza, antifurto e rilevamento cadute, solo con hardware/servizi disponibili
- Controlli smartphone e action camera compatibili

### Multimedia e informazioni
- Waveify e controlli player
- Meteo tramite provider configurato
- Impostazioni display e modalità notturna

## Core / Advanced

- La scelta Core/Advanced deve persistere.
- Se Core è selezionato, nascondere le opzioni riservate ad Advanced, come richiesto dal concept.
- Non mostrare funzioni come disponibili se manca l'hardware necessario.
- La matrice precisa delle funzioni incluse in ciascun dispositivo deve essere definita dopo la distinta base hardware e i test.

## Demo

Tutti i moduli previsti devono essere esplorabili almeno in modalità Demo, secondo il requisito V1. La Demo:
- usa dati fittizi dichiarati;
- non simula connessioni hardware, GPS o servizi esterni come reali;
- non deve attivare funzioni di sicurezza o inviare comunicazioni reali;
- deve consentire di provare i flussi UI e i relativi stati.

## Regola di completamento

Un modulo passa a “implementato e testato” solo quando codice, test riproducibili, dipendenze e comportamento sono verificati. Consultare `docs/roadmap.md`.
