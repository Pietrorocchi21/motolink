# AGENTS.md — Istruzioni per ChatGPT, Codex e agenti di sviluppo

## Prima di modificare il progetto
1. Leggi `README.md`, `docs/HANDOFF.md`, `docs/functional_spec.md`, `docs/architecture.md`, `docs/roadmap.md` e `docs/decisions.md`.
2. Ispeziona il branch e i file reali prima di assumere che la documentazione sia aggiornata.
3. Distingui sempre tra **implementato**, **scheletro/placeholder**, **demo**, **pianificato** e **non verificato**.
4. La specifica descrive il prodotto desiderato: non è prova di implementazione.

## Stato tecnico noto al 2026-12-09
- Branch predefinito: `master`.
- App: `app/`, React Native 0.74.0 e React 18.2.0 dichiarati in `app/package.json`; TypeScript presente nei sorgenti.
- API: `api/server.js` usa Fastify e ha un endpoint health minimale; `api/routes/features.js` espone route placeholder.
- Firmware: esistono due percorsi distinti (`firmware/src/main.cpp` e `motolink/firmware/src/motocan.cpp`). Non assumere quale sia quello canonico.
- I componenti e i servizi in `app/src` sono in larga parte stub. Non dichiarare l'app funzionante o pronta alla build.
- Non è presente un manifest npm per la root o per l'API; il manifest app contiene solo script React Native e dipendenze minime. Verificare e correggere le dipendenze prima di tentare la build.
- Non risultano test automatizzati nel tree ispezionato. Non dichiarare test superati senza eseguirli.

## Regole di prodotto da rispettare
- MotoLink è un dispositivo/app companion per motociclisti, con design e dispositivo circolari.
- L'esperienza mobile deve restare semplice: navigazione principale Home / Naviga / Viaggi / Altro è la direzione UI concordata.
- La selezione Core/Advanced deve persistere. In modalità Core le opzioni non supportate/incluse in Advanced devono essere nascoste, non mostrate come attive.
- MotoLink V1 deve permettere di esplorare tutti i moduli previsti almeno in modalità Demo, ma la Demo deve essere chiaramente separata da dati reali.
- Non introdurre il sensore angolo telefono come sostituto del sensore hardware.
- Nella schermata telemetria, la velocità è protagonista; la specifica visiva discussa prevede bianco fino a 60 km/h e rosso oltre 60 km/h. Verificare nel codice prima di considerarla completata.
- Evitare testi decorativi, sottotitoli superflui e layer UI duplicati. Mantenere leggibilità e gerarchia.

## Moduli previsti
Waveify/controlli musicali, navigazione e GPX, telemetria, Track Mode, gruppi, sicurezza, smartphone/action camera, meteo, analisi viaggi/guida, gestione dispositivo/firmware, account/garage/sincronizzazione. Implementarli in modo incrementale e con stati espliciti.

## Regole di implementazione
- Non inventare API, protocolli BLE/USB/CAN, sensori, provider, licenze o capacità hardware.
- Prima di integrare un servizio esterno, verificare API, costi, termini, permessi e gestione dei segreti.
- Non committare token, password, chiavi private, file `.env` o credenziali reali.
- Non inserire dati simulati nella UI senza etichettarli chiaramente come Demo.
- Gestire loading, errori, assenza connessione, permessi negati e dati mancanti.
- Preferire modifiche piccole, verificabili e coerenti con lo stack effettivo.
- Aggiornare documentazione e HANDOFF quando cambia lo stato reale del progetto.

## Verifica e consegna
- Prima di eseguire comandi, controlla i manifest e gli script effettivamente presenti.
- Esegui i test pertinenti e riporta il comando e il risultato reale. Se non eseguibili, spiega il blocco.
- Non affermare che APK, IPA, firmware o build siano stati generati se non esiste un artefatto verificato.
- Alla fine riepiloga file modificati, test eseguiti/non eseguiti e prossima attività concreta.
