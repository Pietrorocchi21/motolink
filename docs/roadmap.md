# MotoLink — Roadmap basata sul repository

**Aggiornata:** 9 dicembre 2026  
Gli stati descrivono il contenuto ispezionato del branch master, non intenzioni o prototipi esterni.

Legenda:
- **Presente**: file o struttura trovati nel repository.
- **Placeholder**: codice presente ma non implementa il comportamento.
- **Da fare**: lavoro necessario.
- **Da verificare**: richiede esecuzione, dispositivo o accesso non disponibile durante l'ispezione.

## Fase 0 — Allineamento e baseline tecnica

| Attività | Stato | Evidenza / nota |
|---|---|---|
| Repository e documentazione iniziale | Presente | README, AGENTS e documenti in `docs/` |
| Specifica funzionale aggiornata | Presente | `docs/functional_spec.md` |
| Architettura verificata e limiti annotati | Presente | `docs/architecture.md` |
| Handoff per nuovo account | Presente | `docs/HANDOFF.md` |
| Roadmap e decision log | Presente | Questo file e `docs/decisions.md` |
| Identificare app e firmware canonici | Da fare | React Native 0.74 per la base app. Restano due percorsi firmware |
| Development OS, sette skill e workflow di governance | Presente | `docs/development_os.md`, `docs/agent_workflow.md`, `scripts/validate_project.py` |
| Bootstrap Android/iOS | Presente | Template React Native 0.74 e dipendenze fissate nel lockfile |
| Definire test e CI | Parziale | Suite app e API verificate. Workflow GitHub Actions validato staticamente. Prima esecuzione remota da verificare |

## Fase 1 — App Demo funzionante

| Attività | Stato |
|---|---|
| Entry point, dipendenze e configurazione Android/iOS | Presente |
| Home / Naviga / Viaggi / Altro | Presente |
| Persistenza locale Core/Advanced e filtro del catalogo | Presente |
| 14 flussi Demo con dati ed esiti locali | Demo |
| Caricamento, errori dello storage e dispositivo non connesso | Presente |
| Stati di permessi e rete per integrazioni live | Da fare quando saranno introdotte le integrazioni |
| Suite UI e bundle Metro | Verificati |
| APK debug e avvio Android | Bloccati dall’accesso agli AAR ufficiali. Dettagli nel [HANDOFF](HANDOFF.md) |
| Build e avvio iOS | Da verificare su macOS con Xcode |

**Criterio di uscita:** app avviabile, flussi principali navigabili, demo non ambigue, test eseguiti e documentati.

## Fase 2 — Dispositivo e telemetria reale

1. Scegliere il firmware canonico e la toolchain ESP32.
2. Definire protocollo BLE/USB/CAN, schema messaggi e compatibilità.
3. Definire hardware, sensori e distinta base Core/Advanced.
4. Implementare pairing, riconnessione, gestione errori e telemetria.
5. Testare con dispositivo fisico e registrare risultati.

**Criterio di uscita:** pairing e telemetria riproducibili su hardware dichiarato, con test e limiti documentati.

## Fase 3 — Navigazione e moduli collegati

1. Separare anteprima percorso da navigazione turn-by-turn GPS reale.
2. Estendere l’anteprima GPX locale già disponibile con selezione file, visualizzazione della traccia, esportazione e gestione viaggi.
3. Valutare mappe offline, licenze e costi provider.
4. Implementare Track Mode e analisi solo con dati validati.
5. Definire e implementare gruppi, sicurezza, meteo, smartphone/action cam e Waveify in base a API e permessi reali.

## Fase 4 — Servizi e release

1. Decidere se e quali funzioni richiedono backend.
2. Implementare account, sync e billing solo dopo aver definito modello commerciale.
3. Eseguire threat model, privacy review e test di sicurezza.
4. Automatizzare CI, build APK firmata e release.
5. Eseguire test sul campo e documentare compatibilità.

## Fuori scope fino a nuova decisione

- Non avviare checkout o abbonamenti usando i prezzi provvisori.
- Non dichiarare localizzazione, antifurto, chiamate o rilevamento cadute operativi senza hardware/backend testati.
- Non pubblicare una release commerciale prima di test su dispositivi reali.

| Primo run GitHub Actions governance | Completato | Run #5, ID 48312886162: successo; valida struttura, skill e JSON, non build/test app |
| CI dopo aggiornamento handoff/roadmap | Completato | Run #7, ID 48313035619: success |
