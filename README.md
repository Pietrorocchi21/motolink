# MotoLink

## Firmware sperimentale ESP32-S3

Il ramo di banco raccoglie in [firmware/os](firmware/os) navigazione a bande, GNSS, BMI270, notifiche BLE e registrazione microSD. I due esempi firmware storici restano separati. Consultare [roadmap](docs/roadmap.md), [mappa candidata](docs/OMNIRIQ_GPIO.md) e [procedura USB](docs/OMNIRIQ_USB.md). Nessuna abilitazione per uso stradale.

Dalla radice con Bash, compilatore C++, Python 3 e Node.js eseguire `python3 scripts/validate_project.py` e `bash firmware/os/tests/run_bench_host.sh`. La suite standard usa dati sintetici. L’anteprima grafica privata è facoltativa ed esclusa. Il codice Bosch conserva [licenza e condizioni di redistribuzione](firmware/os/third_party/bmi270/LICENSE).

### Scegliere la prova

Dalla radice, con ESP-IDF 5.4.1 attivo, i comandi seguenti compilano senza accedere alla scheda.

| Obiettivo | Comando o profilo |
|---|---|
| Primo banco BMI270 e BLE, senza GNSS o microSD | `bash firmware/os/tools/build_bench_matrix.sh imu` |
| Banco integrato con GNSS, microSD, navigazione e [cattura USB unica](docs/HANDOFF.md#primo-banco-n16r8-nav-con-una-cattura-usb) | `bash firmware/os/tools/build_bench_matrix.sh n16r8-nav` |
| Import GPX locale o ponte LCD | Profili sperimentali separati `n16r8-gpx` e `n16r8-lcd`, disattivati di default. USB accetta una sola manovra. [Verifica GPX e pattern LCD su PC](docs/HANDOFF.md#controllo-gpx-e-lcd-su-pc). |

**Per il banco usare la matrice indicata sopra.** Su un checkout pulito, `idf.py build` in `firmware/os/espidf` usa [i default storici](firmware/os/espidf/sdkconfig.defaults) con `CONFIG_MOTOLINK_BLE_CLIENT_ENABLED=y`. Questa configurazione non compila con ESP-IDF 5.4.1 perché il client MotoCAN in `firmware/os/src/motocan.cpp` è disallineato con il suo header. La matrice applica [i default di banco](firmware/os/espidf/sdkconfig.bench.defaults) che escludono quel client. Nei profili `imu` e `n16r8-nav` resta attiva la telemetria BLE verso il telefono.

La matrice elimina le immagini temporanee. Per il primo banco seguire [identificazione della build e verifica IMU](docs/HANDOFF.md#profili-firmware-del-ramo-codexomniriq-os-audit). La mappa IMU cambia tra il profilo minimo e N16R8. L’accettazione GATT sul dispositivo lascia da verificare la ricezione su iPhone. Le simulazioni e le build non certificano il banco fisico.

MotoLink è un progetto di dispositivo circolare e app companion per motociclisti. L'obiettivo è integrare navigazione, telemetria, viaggi, sicurezza, gruppi e multimedia in un'esperienza modulare Core/Advanced.

> **Stato reale:** il repository contiene al momento una base di codice iniziale e diversi placeholder. La visione e i moduli descritti nei documenti non devono essere interpretati come funzionalità già operative. Consultare sempre la roadmap e l'handoff.

## Da dove riprendere

1. Leggere [AGENTS.md](AGENTS.md) prima di intervenire con Codex o un altro agente.
2. Leggere [docs/HANDOFF.md](docs/HANDOFF.md): è il punto di ripresa principale per un nuovo account.
3. Consultare [Development OS](docs/development_os.md) e [workflow agenti](docs/agent_workflow.md) per autonomia, skill e controlli.
4. Consultare [specifica funzionale](docs/functional_spec.md), [architettura verificata](docs/architecture.md), [roadmap](docs/roadmap.md) e [decisioni](docs/decisions.md).

## Visione prodotto

- App mobile semplice con navigazione principale Home / Naviga / Viaggi / Altro.
- Dispositivo e identità visiva MotoLink circolari.
- Modalità Core e Advanced con opzioni Advanced nascoste quando Core è selezionato.
- Tutti i moduli V1 esplorabili almeno in modalità Demo, chiaramente separata dai dati reali.
- Moduli previsti: navigazione/GPX, telemetria, Track Mode, gruppi, sicurezza, Waveify, smartphone/action camera, meteo, analisi viaggi, dispositivo/firmware e account.

Prezzi discussi (Core 149 €, Advanced 199 €, servizi/add-on fino a circa 20 €/mese) sono ipotesi di concept e non listino commerciale confermato.

## Development OS

Il progetto include skill locali in .agents/skills/, istruzioni globali in AGENTS.md, un workflow GitHub Actions e uno script di validazione strutturale senza dipendenze esterne. La CI iniziale non dichiara che app o firmware compilino: verifica solo la presenza dei documenti/skill e la validità dei manifest JSON.

## Struttura attualmente presente

- app/: sorgenti iniziali React Native / TypeScript.
- api/: server Fastify minimale e route placeholder.
- `firmware/os` contiene il firmware di banco. `firmware/src/main.cpp` e `motolink/firmware/src/motocan.cpp` sono esempi storici.
- docs/: requisiti, catalogo, wireframe e documentazione di progetto.
- .agents/skills/: skill specifiche MotoLink.
- scripts/: controlli deterministici del repository.
- .github/workflows/: automazioni CI.

## Stato storico di master al 9 dicembre 2026

Al 9 dicembre 2026 non è stata verificata una build completa. I componenti e i servizi app ispezionati sono in gran parte stub; il repository non mostra una configurazione test automatizzata applicativa completa. Non considerare il progetto pronto per APK o uso su moto finché non vengono completati implementazione, test e prove hardware.

## Repository

[GitHub — Pietrorocchi21/motolink](https://github.com/Pietrorocchi21/motolink)
