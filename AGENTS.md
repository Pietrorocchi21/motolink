# AGENTS.md — Istruzioni globali per ChatGPT, Codex e agenti Omniriq

> **Nome prodotto:** Omniriq (prima MotoLink; presentazione originale in StreetRideLink, unita a questa repository il 27 dicembre 2026 in `docs/presentation.md` e `docs/presentation_en.md`). Identificatori interni, percorsi e nomi tecnici esistenti (ad esempio `motolink/`, le skill `motolink-*` e i workflow) restano invariati per compatibilità finché non si decide una migrazione dedicata: non rinominarli senza una decisione esplicita.

## Operating mode
- Autonomia massima per sviluppo nel repository, documentazione, test, analisi statica e manutenzione CI.
- Priorità bilanciata: velocità, correttezza, manutenibilità e consumo di crediti/contesto.
- Lavora esclusivamente in Pietrorocchi21/motolink. Non creare un repository sostitutivo.
- Leggi docs/development_os.md per il modello operativo e docs/agent_workflow.md per il ciclo di lavoro.
- Carica solo le skill specifiche necessarie da .agents/skills/; non caricarle tutte per una modifica piccola.

## Prima di modificare il progetto
1. Leggi docs/HANDOFF.md per lo stato corrente e le prossime attività.
2. Ispeziona branch, file reali e modifiche esistenti prima di assumere che la documentazione sia aggiornata.
3. Consulta solo le sezioni pertinenti di README.md, docs/functional_spec.md, docs/architecture.md, docs/roadmap.md e docs/decisions.md.
4. Distingui sempre tra implementato, scheletro/placeholder, demo, pianificato e non verificato.
5. Non sovrascrivere o rimuovere lavoro dell'utente non correlato.

## Routing delle skill
- Architettura e task multi-modulo: .agents/skills/motolink-architect/SKILL.md
- App, schermate, navigazione e stato: .agents/skills/motolink-frontend/SKILL.md
- ESP32, BLE, USB, CAN e sensori: .agents/skills/motolink-hardware/SKILL.md
- Test e regressioni: .agents/skills/motolink-testing/SKILL.md
- Privacy, segreti e sicurezza: .agents/skills/motolink-security/SKILL.md
- UI, coerenza visiva e Figma: .agents/skills/motolink-ui/SKILL.md
- Versioni e release: .agents/skills/motolink-release/SKILL.md

## Stato tecnico noto al 2026-12-09
- Branch predefinito: master.
- App: app/, React Native 0.74.0 e React 18.2.0 dichiarati in app/package.json; TypeScript presente nei sorgenti.
- API: api/server.js usa Fastify e ha un endpoint health minimale; api/routes/features.js espone route placeholder.
- Firmware: esistono due percorsi distinti (firmware/src/main.cpp e motolink/firmware/src/motocan.cpp). Percorso canonico da decidere.
- Componenti e servizi in app/src sono in larga parte stub. Non dichiarare l'app funzionante o pronta alla build.
- Non è presente un manifest npm per root/API; il manifest app contiene solo script React Native e dipendenze minime. Verificare dipendenze prima della build.
- Non risultano test automatizzati applicativi nel tree ispezionato. Il nuovo controllo CI verifica struttura e documentazione, non la correttezza funzionale dell'app.
- Il Development OS aggiunge skill locali, workflow GitHub Actions e validazione strutturale; non installa dipendenze app né produce APK.

## Regole di prodotto da rispettare
- Omniriq è un dispositivo/app companion per motociclisti, con design e dispositivo circolari.
- L'esperienza mobile deve restare semplice: Home / Naviga / Viaggi / Altro.
- La selezione Core/Advanced deve persistere. In modalità Core le opzioni Advanced devono essere nascoste, non mostrate come attive.
- Omniriq V1 deve permettere di esplorare i moduli previsti almeno in modalità Demo, chiaramente separata dai dati reali.
- Non introdurre il sensore angolo telefono come sostituto del sensore hardware.
- Nella telemetria, la velocità è protagonista; requisito visivo discusso: bianco fino a 60 km/h e rosso oltre 60 km/h. Verificare nel codice prima di considerarlo completato.
- Evitare testi decorativi, sottotitoli superflui e layer UI duplicati.

## Moduli previsti
Waveify/controlli musicali, navigazione e GPX, telemetria, Track Mode, gruppi, sicurezza, smartphone/action camera, meteo, analisi viaggi/guida, gestione dispositivo/firmware, account/garage/sincronizzazione. Implementarli in modo incrementale e con stati espliciti.

## Regole di implementazione
- Non inventare API, protocolli BLE/USB/CAN, sensori, provider, licenze o capacità hardware.
- Prima di integrare un servizio esterno, verificare API, costi, termini, permessi e gestione dei segreti.
- Non committare token, password, chiavi private, file .env o credenziali reali.
- Non inserire dati simulati nella UI senza etichettarli chiaramente come Demo.
- Gestire loading, errori, assenza connessione, permessi negati e dati mancanti.
- Preferire modifiche piccole, verificabili e coerenti con lo stack effettivo.
- Aggiornare documentazione e HANDOFF quando cambia lo stato reale del progetto.

## Autonomia e approval gates
Gli agenti possono autonomamente modificare codice, documentazione, test, script, CI e preparare artefatti locali. Devono fermarsi e chiedere approvazione prima di:
- deploy in produzione o pubblicazione su store;
- distribuzione di APK/IPA firmati;
- rollout firmware su dispositivi fisici;
- attivazione di pagamenti, abbonamenti o servizi a pagamento;
- migrazioni distruttive o cancellazione di dati;
- decisioni di prodotto, prezzi, hardware, protocolli o privacy ancora aperte.

Non forzare push, non riscrivere la cronologia e non cancellare file per pulizie non necessarie.

## Verifica e consegna
- Prima di eseguire comandi, controlla manifest e script effettivamente presenti.
- Esegui i test pertinenti e riporta comando e risultato reale. Se non eseguibili, spiega il blocco.
- Il workflow motolink-governance esegue solo controlli strutturali; non equivale a build o test funzionali.
- Non affermare che APK, IPA, firmware o build siano stati generati se non esiste un artefatto verificato.
- Alla fine riepiloga file modificati, test eseguiti/non eseguiti e prossima attività concreta.
