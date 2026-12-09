# MotoLink — HANDOFF per nuovo account ChatGPT / Codex

**Ultimo aggiornamento:** 9 dicembre 2026  
**Repository:** https://github.com/Pietrorocchi21/motolink  
**Branch:** `master`

> Questo è il documento da leggere per primo quando si riprende MotoLink con un altro account. Descrive lo stato osservato nel repository e le decisioni di prodotto da non perdere.

## 1. Istruzioni immediate per il nuovo agente

Leggi in quest'ordine:
1. `AGENTS.md`
2. `docs/HANDOFF.md` (questo file)
3. `README.md`
4. `docs/functional_spec.md`
5. `docs/architecture.md`
6. `docs/roadmap.md`
7. `docs/decisions.md`

Poi ispeziona il branch `master` e verifica che i file non siano cambiati. Non iniziare dichiarando che MotoLink è già funzionante: la base di codice presente è ancora scheletrica.

## 2. Visione prodotto da preservare

MotoLink è un ecosistema per motociclisti formato da dispositivo circolare e app companion. Moduli previsti:
- Home e dashboard;
- navigazione, anteprima percorso e GPX;
- telemetria e Track Mode;
- viaggi e analisi guida;
- gruppi e condivisione posizione;
- sicurezza;
- Waveify e controlli multimediali;
- smartphone e action camera;
- meteo;
- dispositivo, firmware, account e garage.

### Decisioni vincolanti
- MotoLink e il dispositivo hanno identità circolare.
- L'app deve essere semplice, con la direzione di navigazione Home / Naviga / Viaggi / Altro.
- Core/Advanced è la struttura di prodotto: la scelta deve persistere; in Core le opzioni Advanced devono essere nascoste.
- V1 deve permettere di esplorare tutti i moduli previsti almeno in modalità Demo. Demo e dati reali devono essere inequivocabilmente distinti.
- Non usare l'inclinazione del telefono come sensore di piega.
- Telemetria: velocità protagonista; requisito visivo discusso: bianco fino a 60 km/h, rosso oltre 60 km/h.
- UI pulita: niente testi decorativi, “SCORRI…” o layer duplicati.
- Prezzi discussi (Core 149 €, Advanced 199 €, add-on/servizi fino a ~20 €/mese) sono ipotesi, non listino approvato.
- Waveify è previsto nell'ecosistema; non promettere streaming finché API, sorgente e diritti non sono chiariti.

## 3. Stato effettivo del repository al 9/12/2026

### App
- `app/package.json` dichiara React 18.2.0, React Native 0.74.0 e `react-native-ble-plx`.
- `app/src/App.tsx` importa React Navigation e Dashboard.
- `Dashboard.tsx`, `FeatureManagerScreen.tsx`, `SetupWizard.tsx` restituiscono placeholder.
- `FeatureToggle.tsx` e `TelemetryCard.tsx` sono placeholder; TelemetryCard restituisce un `div` HTML, non un componente React Native.
- I servizi BLE, FeatureManager, Group, Navigation, Safety, Telemetry e Waveify hanno metodi vuoti o valori fissi.
- `@react-navigation/native` è importato ma non dichiarato nel manifest app.
- Non è stato individuato un progetto Android/iOS completo nel tree ispezionato.

### API
- `api/server.js` crea un server Fastify con `GET /health`.
- `api/routes/features.js` restituisce catalogo vuoto e risposte statiche per attivazione/disattivazione.
- Non c'è un manifest npm root/API rilevato nel tree.

### Firmware
- `firmware/src/main.cpp`: setup/loop vuoti.
- `motolink/firmware/src/motocan.cpp`: frammento di client BLE MotoCAN.
- Il secondo include `motolink/motocan.hpp`, che non risulta presente nel tree ispezionato.
- Non è stata individuata configurazione di build firmware o una toolchain verificata.
- Esistono quindi due percorsi firmware; non scegliere arbitrariamente quello canonico.

### Test e build
- Non è stata individuata una suite test automatizzata nel tree.
- Non è stata eseguita una build in questa revisione, né generato un APK.
- Qualunque vecchia indicazione di test passati o prototipo funzionante va ricontrollata sul codice corrente prima di essere riutilizzata.

## 4. Prototipi e cronologia UI da non confondere con il codice

- 3–4 novembre 2026: revisioni UI richieste per distanza alla prossima manovra, velocità protagonista, indicatore telemetria, righe gruppi e Waveify ridisegnato.
- 12 novembre 2026: requisito V1 di avere tutti i moduli esplorabili in Demo.
- 17 novembre 2026: app semplificata, Core nasconde le funzioni Advanced, MotoLink circolare, rimozione testi decorativi e richiesta di logo PR più curato.
- URL di prototipo/concept precedentemente usati:
  - https://motolink.pietrorocchii.chatgpt.site/
  - https://motolink-companion.pietrorocchii.chatgpt.site
  Questi link non dimostrano che il codice corrispondente sia presente o aggiornato nel repository.

## 5. Prossima attività concreta

**Priorità 1: rendere la app mobile una base realmente avviabile e verificabile.**

Procedi in questo ordine:
1. Ispeziona tutto il tree e identifica eventuali file mancanti o non tracciati rispetto alla configurazione React Native.
2. Decidi con motivazione se React Native 0.74 resta lo stack canonico; non migrare framework senza necessità.
3. Completa manifest e dipendenze: React Navigation, entry point, configurazione Android e iOS, script utili. Non inventare versioni: verifica compatibilità con React Native 0.74.
4. Correggi componenti non React Native (in particolare `div` in TelemetryCard).
5. Implementa una shell minima navigabile Home / Naviga / Viaggi / Altro.
6. Implementa selettore Core/Advanced persistente e gating corretto.
7. Implementa Demo esplicite per i moduli V1, senza fingere connessioni reali.
8. Aggiungi test automatici per navigazione, gating e stati Demo.
9. Esegui installazione, lint/typecheck/test e build Android; riporta i comandi e gli esiti reali.
10. Aggiorna roadmap e questo HANDOFF con commit, test, blocchi e prossima attività.

Non iniziare con integrazioni cloud, billing o funzioni di sicurezza reali: prima serve una base app funzionante.

## 6. Criteri di completamento del prossimo step

- La app si installa e si avvia in un ambiente documentato.
- Le quattro aree principali sono navigabili.
- Core/Advanced persiste e il gating è testato.
- Ogni modulo previsto ha almeno una Demo esplicitamente marcata.
- Nessun dato Demo viene presentato come dato live.
- Test e build sono riproducibili.
- README, roadmap e HANDOFF descrivono lo stato effettivo.

## 7. Come continuare in una nuova chat

Incolla o invia questo messaggio dopo aver aperto il repository:

> Apri il repository Pietrorocchi21/motolink sul branch master. Leggi AGENTS.md e docs/HANDOFF.md per intero, poi verifica lo stato reale del codice. Non riscrivere la visione prodotto e non considerare implementate le funzioni che sono solo placeholder. Riparti dalla sezione “Prossima attività concreta”: rendi prima l'app React Native avviabile, con Home / Naviga / Viaggi / Altro, Core/Advanced persistente e Demo esplicite. Prima di modificare, mostrami un breve piano basato sui file effettivi; poi procedi con modifiche piccole, test e build verificabili. Aggiorna docs/HANDOFF.md alla fine.

---
**Regola di continuità:** quando si chiude una sessione di sviluppo, aggiornare questo file con cosa è stato cambiato, commit, test effettivamente eseguiti, problemi rimasti e un singolo prossimo task preciso.
