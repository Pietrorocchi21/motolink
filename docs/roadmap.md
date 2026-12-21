# MotoLink — Roadmap basata sul repository

## Evidenze attuali del ramo di banco · da ae02302 a b422353

**Progetto intero 22/100 (22%)** · precedente 22/100 · delta 0 · restano 78.
La baseline storica di 20/100 è riportata sotto. I due punti successivi
premiano l’[isolamento dopo errore SD](../firmware/os/tests/console_app_host/run.sh).
Le nuove prove estendono criteri PC e build già conteggiati. Nessuna chiude
una tappa fisica, mobile o di distribuzione ancora aperta.

| Area | Punti | % area | Restano | Evidenza disponibile | Prossima verifica |
|---|---:|---:|---:|---|---|
| Design | 2/8 | 25% | 6 | Bande e perdita fix simulate [ae02302], pattern RGB565 [55fea09] | Leggibilità sul pannello |
| Firmware | 12/27 | 44,4% | 15 | GNSS e V1 su PC (4), IMU e GATT simulati (3), build target (3), isolamento SD (2) | Banco sensori e SD, BLE reale, strada, aggiornamento e ripristino |
| Hardware | 2/20 | 10% | 18 | [Mappa candidata](OMNIRIQ_GPIO.md), vincoli LCD [c48b0a8] e guardia SPI [6a29629] | Revisione elettrica e prototipo alimentato |
| Android | 1/10 | 10% | 9 | Progetto Android e test condivisi [585f681] | Build installabile e prova su telefono Android |
| iOS | 1/10 | 10% | 9 | Progetto iOS e stessi test condivisi [585f681] | Build installabile e ricezione su iPhone dopo riconnessione |
| Backend | 2/8 | 25% | 6 | Health e catalogo locali [6931794] | Isolamento dati, persistenza e monitoraggio |
| Sito | 1/5 | 20% | 4 | Versione 5 ad accesso personalizzato, evidenza esterna della baseline | Mobile, accessibilità e percorso pubblico |
| Validazione e conformità | 1/9 | 11,1% | 8 | [Procedura USB](OMNIRIQ_USB.md) e cattura unica simulata [a8b8e94] | Verbali di banco e strada, privacy e conformità |
| Commercializzazione | 0/3 | 0% | 3 | Nessuna tappa accettata | Costi, fornitura e assistenza |

### Prove firmware e limiti

- **PC** · [a230359] verifica il rilascio SPI e un tentativo esplicito dopo errore BMI270. [f4e6ec9] verifica la chiusura del viaggio con IMU indisponibile. [ea00b87] copre partenza a metà rotta e incrocio ambiguo. [8be8822] verifica i punti leggibili da copie incomplete senza promuoverle a viaggi salvati.
- **ESP32-S3 con ESP-IDF 5.4.1** · [fc14e5e] verifica l’isolamento delle build e il rifiuto di immagini scambiate. I [profili mantenuti](HANDOFF.md) sono distinti dagli esempi storici [76c3547]. Le dimensioni seguenti appartengono a revisioni diverse, con partizione applicativa di 1.048.576 byte.
- **Profilo n16r8-lcd** · [988fca9] aggiunge `IMU_TIMING`. Immagine 959.808 byte, margine 88.768. Ritardi e rollover verificati con clock simulato. Cadenza fisica da misurare.
- **Profilo n16r8-nav** · [b422353] aggiunge `GNSS_RX`. Immagine 943.136 byte, margine 105.440. UART, RMC senza fix e ripresa verificati su PC. Nessuna misura su ricevitore reale.

Le evidenze di app, API e sito sono quelle della baseline separata. Nessuna nuova verifica su dispositivo o sul sito in questo intervallo.

[55fea09]: https://github.com/Pietrorocchi21/motolink/commit/55fea092fb6014f6a28ea39c683e2f5f17913a95
[585f681]: https://github.com/Pietrorocchi21/motolink/commit/585f681398b421de9e6b6dd3b1abecbe3dda2831
[6931794]: https://github.com/Pietrorocchi21/motolink/commit/6931794f8a76894906d73e4553297e2610ac8638
[6a29629]: https://github.com/Pietrorocchi21/motolink/commit/6a29629339863693728527b341f91e5c4177e6e7
[76c3547]: https://github.com/Pietrorocchi21/motolink/commit/76c35470d1361022121fa815f0c156e1550353e0
[8be8822]: https://github.com/Pietrorocchi21/motolink/commit/8be8822a368984c02fdad9a767f341d23e172507
[988fca9]: https://github.com/Pietrorocchi21/motolink/commit/988fca9a512f6822ab386f5b60273f5e62a0ea0e
[a230359]: https://github.com/Pietrorocchi21/motolink/commit/a230359d5c4484686361864bf54e9506e07dd5d2
[a8b8e94]: https://github.com/Pietrorocchi21/motolink/commit/a8b8e944913eb8caaacd2a495e730d25f159ceab
[ae02302]: https://github.com/Pietrorocchi21/motolink/commit/ae02302ef376b897ae2b2a18eaae1589d6eb5f3e
[b422353]: https://github.com/Pietrorocchi21/motolink/commit/b422353a0f7d83c803c4f966dd66d4229422d84e
[c48b0a8]: https://github.com/Pietrorocchi21/motolink/commit/c48b0a80c9ab2642128e0ab68293751dc18b0191
[ea00b87]: https://github.com/Pietrorocchi21/motolink/commit/ea00b870a8877b27e0c88f41993cceebd4049631
[f4e6ec9]: https://github.com/Pietrorocchi21/motolink/commit/f4e6ec9116720af0c9c940e3091f1c059b00d49d
[fc14e5e]: https://github.com/Pietrorocchi21/motolink/commit/fc14e5eaa8f677213d78335b7c7e41ffefbb71b9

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
