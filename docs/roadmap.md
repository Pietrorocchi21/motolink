# MotoLink — Roadmap basata sul repository

## Avanzamento dopo la baseline del 19 dicembre

La prova PC in `firmware/os/tests/console_app_host/run.sh` soddisfa il criterio di isolamento dopo errore SD integrato (+2). Firmware 12/27 (44,4%, residuo 15), totale 22/100 (precedente 20, delta +2, residuo 78). Altre aree invariate. Nessun credito per collaudo fisico. La tabella seguente conserva la baseline iniziale.

## Prontezza al lancio · baseline del 19 dicembre 2026

I pesi sono su 100. Questa prima ripartizione assegna punti interi solo a prove ripetibili o artefatti ispezionati. I numeri tra parentesi sono i pesi delle tappe. Ogni tappa aperta vale zero finché manca il riscontro. Le percentuali sono arrotondate. Pubblicazione del codice, MotoCAN e abbonamenti non danno punti e non sono requisiti di lancio.

| Area | Punti | % area | Restano | Accettato | Da dimostrare |
|---|---:|---:|---:|---|---|
| Design | 2/8 | 25% | 6 | Due viste e continuità grafica su PC (2) | Leggibilità sul display (3), usabilità in strada controllata (3) |
| Firmware | 10/27 | 37,0% | 17 | Ciclo GNSS e log V1 con interruzioni su PC (4), IMU e riconnessione GATT simulata (3), due build target verificate (3) | Isolamento dopo errore SD integrato (2), banco sensori e SD (5), BLE reale (3), prova su strada (4), aggiornamento e ripristino (3) |
| Hardware | 2/20 | 10% | 18 | Mappa candidata e controlli conflitto GPIO (2) | Revisione elettrica moduli (4), prototipo alimentato e display (5), involucro e fissaggio (4), prove ambientali e vibrazione (5) |
| Android | 1/10 | 10% | 9 | Progetto Android presente e test comuni PC (1) | Build installabile (2), pairing e ripresa su telefono (3), viaggio completo (2), distribuzione firmata (2) |
| iOS | 1/10 | 10% | 9 | Progetto iOS presente e test comuni PC (1) | Build installabile (2), pairing e ripresa su iPhone (3), viaggio completo (2), distribuzione firmata (2) |
| Backend | 2/8 | 25% | 6 | Health e catalogo testati in locale (2) | Accessi e isolamento dati (2), persistenza e ripristino (2), servizio monitorato (2) |
| Sito | 1/5 | 20% | 4 | Versione accessibile con permessi configurati (1) | Verifiche mobile e accessibilità (2), percorso pubblico e contatti testati (2) |
| Validazione e conformità | 1/9 | 11,1% | 8 | Procedura di banco con criteri di esito (1) | Verbali banco e strada (3), privacy e sicurezza (2), conformità applicabile documentata (3) |
| Commercializzazione | 0/3 | 0% | 3 | Nessuna evidenza accettata | Costi e prezzo verificati (1), fornitura (1), assistenza e resi (1) |
| **Totale** | **20/100** | **20%** | **80** | **Precedente N/D** | **Delta N/D** |

Precedente e delta sono N/D per tutte le aree. Le stime sul primo prototipo e sulla sola repo pubblica avevano perimetri diversi. Per i prossimi confronti conservare criteri e pesi e annotare la prova di ogni variazione.

Evidenze separate: suite PC del README e build ESP32-S3 con ESP-IDF 5.4.1, app su `codex/motolink-mobile-baseline` (585f681, lint, typecheck e 16 test Jest condivisi), API su `dot/motolink-api-baseline` (6931794, 5 test Node), sito versione 5 ad accesso personalizzato. Nessun punto per installazione mobile, ricezione fisica, banco o strada. La sezione successiva è storica.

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
