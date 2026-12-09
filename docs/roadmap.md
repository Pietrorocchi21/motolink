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
| Repository e documentazione iniziale | Presente | README, AGENTS e documenti in docs/ |
| Specifica funzionale aggiornata | Presente | docs/functional_spec.md |
| Architettura verificata e limiti annotati | Presente | docs/architecture.md |
| Handoff per nuovo account | Presente | docs/HANDOFF.md |
| Roadmap e decision log | Presente | Questo file e docs/decisions.md |
| MotoLink Development OS | Presente | docs/development_os.md e docs/agent_workflow.md |
| Skill agenti specializzate | Presente | Sette skill locali in .agents/skills/ |
| Validazione repository senza dipendenze | Presente | scripts/validate_project.py |
| Workflow CI governance | Presente | .github/workflows/motolink-governance.yml |
| Esecuzione CI e primo risultato | Da verificare | Attendere il run GitHub Actions dopo il push |
| Identificare app e firmware canonici | Da fare | Due percorsi firmware e stack incompleto |
| Rendere installabile la app | Da fare | Dipendenze e setup nativo incompleti |
| Definire test funzionali e CI app | Da fare | Baseline applicativa non riproducibile |

## Fase 1 — App Demo funzionante

1. Rendere avviabile la app React Native su Android.
2. Sistemare dipendenze, navigazione, entry point e componenti non compatibili con React Native.
3. Implementare shell UI essenziale: Home / Naviga / Viaggi / Altro.
4. Implementare selezione persistente Core/Advanced e feature gating.
5. Creare Demo esplicite per tutti i moduli V1, con dati simulati chiaramente etichettati.
6. Implementare stati loading, error, offline, permessi negati e device non connesso.
7. Aggiungere test unitari e test UI riproducibili.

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
2. Implementare import/export GPX e gestione viaggi.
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
