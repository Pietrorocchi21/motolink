# MotoLink — Istruzioni per Codex

## Regola principale
Prima di intervenire, ispezionare il repository e identificare quali componenti esistono davvero. La documentazione storica può descrivere un'architettura desiderata e non necessariamente quella presente nel codice.

## Panoramica prodotto
MotoLink è un ecosistema motociclistico modulare con concept Core/Advanced. I moduli previsti sono navigazione, telemetria, track mode, gruppi, sicurezza, multimedia/Waveify, smartphone/action camera, meteo, analisi guida e gestione dispositivo/firmware/account.

La specifica funzionale è in `docs/functional_spec.md`. Una funzione elencata è un requisito, non prova di implementazione.

## Prima di modificare
1. Leggere README, questa guida, specifiche e roadmap effettivamente presenti.
2. Elencare file e directory reali; non assumere che esistano `api/`, `app/`, `firmware/` o altri percorsi finché non verificati.
3. Leggere manifest e lockfile per identificare stack e versioni reali.
4. Individuare i workflow CI e i test esistenti.
5. Presentare un piano breve prima di refactor che coinvolgano più componenti.

## Architettura
L'ecosistema desiderato può includere:
- app companion mobile;
- dispositivo embedded e firmware;
- backend e servizi cloud opzionali.

La tecnologia e la struttura effettivamente implementate devono essere dedotte dai file del repository, non da questa descrizione. Non migrare framework o creare nuove directory per rendere vera una vecchia documentazione.

## Comportamento prodotto
- Core/Advanced deve essere persistente e applicare feature gating coerente.
- Non mostrare funzioni non disponibili come attive.
- Distinguere dati demo, dati locali e dati reali.
- Distinguere route preview da navigazione GPS live.
- Velocità: requisito visivo del concept: bianco fino a 60 km/h, rosso oltre 60 km/h.
- La UI deve evitare layer duplicati, elementi decorativi inutili e stati ambigui.
- Il logo prodotto è circolare.

## Verifica
Usare solo comandi supportati dai manifest e dagli script effettivamente presenti. Prima di dichiarare un'attività completata:
- eseguire lint/format disponibili;
- eseguire test pertinenti;
- eseguire build della piattaforma interessata, se l'ambiente lo consente;
- riportare chiaramente i controlli non eseguiti e le limitazioni dell'ambiente.

Non affermare mai che un test, una build o una connessione hardware sia riuscita se non è stata verificata.

## Sicurezza
- Non committare `.env` reali, API key, token, password, certificati o chiavi private.
- Usare file di esempio privi di segreti.
- Non stampare credenziali nei log.
- Trattare dati di posizione, telemetria e account come dati personali.
- Richiedere consenso esplicito per condivisione posizione e dati.

## Git
- Preferire branch dedicati per modifiche non banali.
- Usare commit Conventional Commits (es. `feat(telemetry): add sensor status`).
- Non fare force-push su main.
- Non aggiungere dipendenze senza motivazione, verifica di compatibilità e aggiornamento della documentazione.

## Documentazione
Mantenere README, specifiche e istruzioni Codex coerenti con il codice. Separare sempre:
- implementato e testato;
- implementato ma non verificato;
- demo/simulato;
- pianificato;
- bloccato da hardware, provider o servizi esterni.
