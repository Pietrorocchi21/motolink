# MotoLink — Decision log

**Aggiornato:** 9 dicembre 2026

Questo registro separa le decisioni espresse dall'utente dalle ipotesi e dalle scelte tecniche ancora aperte.

## Decisioni di prodotto espresse

### D-001 — MotoLink è un dispositivo/app companion circolare
- Stato: confermata.
- Implicazione: identità visiva e dispositivo devono mantenere la forma circolare; evitare mockup rettangolari come rappresentazione finale del prodotto.

### D-002 — Core e Advanced
- Stato: confermata come struttura di prodotto; matrice hardware ancora aperta.
- Implicazione: la scelta deve persistere. In modalità Core le opzioni Advanced devono essere nascoste, non lasciate visibili come se fossero disponibili.

### D-003 — V1 deve esplorare tutti i moduli in Demo
- Stato: confermata come requisito.
- Implicazione: Waveify, navigazione, telemetria, Track Mode, gruppi, sicurezza, smartphone/action cam, meteo, analisi guida, dispositivo e account devono avere flussi Demo utilizzabili. Demo non significa integrazione reale.

### D-004 — App semplice
- Stato: confermata.
- Direzione navigazione: Home / Naviga / Viaggi / Altro.
- Implicazione: ridurre elementi superflui e mantenere le informazioni indispensabili.

### D-005 — Prezzi concept
- Stato: ipotesi da validare.
- Valori discussi: Core 149 €, Advanced 199 €, servizi/add-on fino a circa 20 €/mese.
- Implicazione: non usarli come listino approvato né implementare billing prima di una decisione.

### D-006 — Waveify nell'ecosistema
- Stato: modulo previsto; integrazione e diritti da verificare.
- Implicazione: mantenere il modulo nel catalogo, senza promettere streaming finché sorgente e API non sono definite.

## Decisioni UI annotate nelle revisioni

### D-007 — Telemetria velocità
- Stato: requisito UI da verificare nel codice.
- Valore velocità protagonista; bianco fino a 60 km/h e rosso oltre 60 km/h.

### D-008 — Sensore inclinazione
- Stato: confermata esclusione della soluzione basata sull'angolo del telefono.
- Implicazione: usare solo sensore hardware compatibile e calibrato; altrimenti mostrare non disponibile/Demo.

### D-009 — UI pulita e gerarchica
- Stato: confermata.
- Rimuovere testi decorativi e sottotitoli superflui, “SCORRI…” e layer duplicati; mantenere titoli funzionali e gerarchia visiva.

## Decisioni tecniche ancora aperte

### T-001 — App mobile canonica
9 dicembre 2026 · Scelta per la base Demo. Si mantiene React Native 0.74.0 e si usa il suo template ufficiale per Android/iOS, perché i sorgenti esistenti sono già React Native e TypeScript. La scelta definitiva per la release resta aperta.

### T-002 — Firmware canonico
Esistono `firmware/src/main.cpp` e `motolink/firmware/src/motocan.cpp`. Scegliere un solo percorso e definire toolchain, target ESP32 e struttura sorgenti.

### T-003 — Protocollo e hardware
Definire interfacce USB/BLE/CAN, messaggi, sensori e matrice Core/Advanced sulla base dell'hardware reale.

### T-004 — Backend e persistenza
Il server Fastify è minimale. Decidere quali funzioni necessitano backend e quale storage usare; non assumere che database o Supabase siano già collegati.

### T-005 — Modello commerciale
Una bozza precedente proponeva abbonamenti per singola funzione con prezzi mensili specifici. Non è confermata. Decidere se usare pacchetti, add-on o servizi separati e verificare costi/licenze.

### T-006 — Mappe, musica e provider esterni
Verificare API, licenze, condizioni d'uso, costi, privacy e limiti prima di scegliere provider.

### T-007 — Filtro del catalogo Demo
9 dicembre 2026 · Provvisoria. Il catalogo in `app/src/demo/catalog.ts` riserva ad Advanced Track Mode, Analisi guida e Smartphone e action camera per verificare il filtro richiesto. La matrice hardware e commerciale richiede una decisione sulla distinta base e sulle integrazioni supportate.

## Regola per nuove decisioni

Ogni nuova decisione rilevante deve riportare data, stato (confermata/proposta/superata), motivazione e documenti/codice interessati. Non trasformare una proposta dell'agente in una decisione attribuita all'utente.
