# MotoLink

MotoLink è un concept di ecosistema connesso per motociclisti: dispositivo Core/Advanced, app companion e moduli software per navigazione, telemetria, gruppi, sicurezza e multimedia.

> **Nota sullo stato:** questo README descrive il prodotto e la direzione funzionale. Non implica che tutte le funzioni elencate siano già integrate con hardware, GPS, ECU o servizi cloud. Consultare la specifica e verificare codice e test prima di considerare una funzione pronta.

## Moduli previsti
- Navigazione e percorsi GPX
- Telemetria e analisi di guida
- Track mode
- Gruppi e condivisione posizione
- Sicurezza e notifiche
- Integrazione multimedia con Waveify
- Controlli smartphone e action camera
- Meteo
- Pairing, stato dispositivo e firmware
- Account, garage e sincronizzazione

## Core e Advanced
Il prodotto prevede due livelli hardware. Le funzioni devono essere abilitate in base alle capacità effettive del dispositivo e al piano selezionato. Il concept iniziale ha considerato prezzi indicativi di 149 € per Core e 199 € per Advanced; non sono prezzi commerciali confermati.

## Documentazione
- [Specifiche funzionali](docs/functional_spec.md)
- [Istruzioni per Codex](AGENTS.md)

## Stato tecnico
Prima di eseguire build o modifiche strutturali, controllare la struttura effettiva del repository, i manifest, i workflow e i test. La documentazione storica può contenere riferimenti a stack o directory non più attuali.

## Regole di sicurezza
- Non committare file `.env`, token, password, chiavi private o credenziali.
- Non dichiarare real-time una funzione che usa dati demo o simulati.
- Non considerare pronta una funzione senza verifica riproducibile.
- Per posizione, dati veicolo e gruppi, rispettare permessi e consenso esplicito.

