# MotoLink: checkpoint 001

Data: 3 dicembre 2026. Repository: PietroRocchi21/motolink, non waveify.
Base verificata: master, 8ee610ffc761e4d996369eb379141cf2fbe77e7d.
Questo checkpoint termina con l'API di base; app, firmware e database non sono stati implementati o verificati in questo ciclo.

## Modifiche

- api/package.json e api/package-lock.json: manifest e lockfile Fastify; avvio e test npm riproducibili.
- api/server.js: factory Fastify, registrazione del catalogo, health invariata, validazione di HOST e PORT, avvio sul loopback per impostazione predefinita.
- api/catalog.js e api/routes/features.js: 26 elementi con ID stabili, sei categorie, schema di risposta in sola lettura. `planned` non è un entitlement né un'attivazione.
- api/test/server.test.js: cinque test per health, catalogo, assenza di scritture simulate e configurazione del listener.
- api/README.md: avvio, contratto HTTP e limiti.

Non attivare/disattivare feature fino a quando autenticazione, persistenza per utente e autorizzazione non sono implementate. I documenti esistenti non concordano ancora sul gating commerciale di Waveify; non assumere un prezzo né un tier.

## Verifica riproducibile

- Node 24.22.3: `npm --prefix api ci --ignore-scripts --no-audit --no-fund`.
- `npm --prefix api test`: 5/5 passati.
- Smoke HTTP su listener 127.0.0.1 con porta effimera: status 200 e corpo atteso per /health e /features/catalog.
- Verificato il sottoinsieme API scaricato tramite il connettore GitHub e le modifiche locali; non validato il checkout completo nel computer Dot. Da verificare Node 20 in CI; nessun test hardware o iOS.

## Coda Codex

1. Aggiungere una CI minima che esegua npm ci e npm test per l'API su una versione Node LTS supportata. Verificare anche la versione minima Node documentata oppure riallinearla; se Node 20 non è più supportata, aggiornare engines e documentazione distinguendo compatibilità e supporto. Niente segreti per il catalogo.
2. Integrare nel companion un client tipizzato per GET /features/catalog e collegarlo alla schermata funzioni. Gestire loading, errore, retry e dati non validi. Mostrare lo stato pianificato; non simulare entitlement o acquisti come reali. Aggiungere test del client e della schermata nei limiti del tooling disponibile.
3. Progettare e implementare una prima slice per lo stato delle funzioni di un utente autenticato, con migrazione, vincolo univoco utente/funzione, validazione degli ID e test d'isolamento tra utenti. Tenere disabilitati i flussi a pagamento fino a definire prezzi e diritti.
4. Inventariare app e firmware separatamente: registrare i prerequisiti mancanti per avviarli e ordinare una demo di navigazione telefono-display; non attribuire a MotoLink i run osservati nel repository Waveify.

Al termine della prossima slice, aggiornare HANDOFF.md con file, commit, test effettivamente eseguiti e 3–5 task. Lavorare su un branch, senza merge su master, deploy, contatti esterni o modifiche a dispositivi reali. Non ripetere l'analisi iniziale: verificare il ramo e ripartire dal task 1.
