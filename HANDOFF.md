# MotoLink · checkpoint 002

3 dicembre 2026. Ripartire dal ramo `feat/api-ci-catalog-client` di `Pietrorocchi21/motolink`. Il checkout iniziale e il ramo remoto `dot/motolink-api-baseline` puntavano entrambi a `6931794f8a76894906d73e4553297e2610ac8638`.

## Commit e comportamento verificato

- `e6f1824cce76c555f9eb57222da2a1232b3922f2` aggiunge la CI API in `.github/workflows/api.yml` per push e PR che toccano l’API o il workflow. Usa le azioni fissate per SHA, permesso di lettura, lockfile e versione Node in `api/.nvmrc`. La linea supportata è Node 24 LTS, con minimo verificato 24.22.1. Node 20 è a fine vita; la compatibilità con altre linee resta da verificare.
- `301bbd9b4a3b1c504e5b3f0c7c46e7291a16cdc8` collega la dashboard al catalogo. `app/src/services/FeatureCatalog.ts` legge e valida la risposta; `app/src/screens/FeatureManagerScreen.tsx` gestisce caricamento, lista, lista vuota, errore e retry. `app/index.js` registra MotoLink e `app/src/App.tsx` apre la schermata. Le 26 funzioni hanno stato pianificato. La schermata effettua solo GET.
- Per il diff di implementazione usare `git diff 6931794..301bbd9`. I comandi di riproduzione sono in [api/README.md](api/README.md) e [app/README.md](app/README.md).

## Verifiche eseguite

Ambiente Linux, Node 24.22.1, npm 11.9.0.

| Verifica | Esito |
| --- | --- |
| `npm ci --no-audit --no-fund` e `npm test` in `api/` | Installazione dal lockfile riuscita, 5/5 test passati |
| `npm --prefix api start` su 127.0.0.1:3000 | Health 200 con `{"status":"ok"}`, catalogo 200 con 26 voci pianificate, POST activate e deactivate entrambi 404 |
| `npm --prefix app ci --no-audit --no-fund` e `npm --prefix app run typecheck` | Installazione pulita e controllo TypeScript strict dall’entry point riusciti |
| `npm --prefix app test`, anche con `-- --no-cache` | 12/12 test passati, inclusi payload invalido, risposta HTTP di errore, rete assente, retry e ritorno alla dashboard |
| `npm --prefix app run test:catalog:live` con API avviata | 1/1 passato. Il renderer monta il componente registrato, apre il catalogo dalla dashboard e mostra «Turn-by-Turn» e «Pianificata» ricevuti via HTTP |
| `npm --prefix app start -- --host 127.0.0.1 --port 8091 --max-workers 1` | Metro ha servito `/index.bundle` con HTTP 200 per Android e iOS; entrambi i bundle contengono la schermata e la rotta del catalogo |

Anche il job remoto `test` sul commit `301bbd9` è passato, inclusi setup di Node, `npm ci` e `npm test`. [GitHub Actions · API #1](https://github.com/Pietrorocchi21/motolink/actions/runs/47098828999)

La prova su simulatore nativo resta aperta. Nel checkout mancano `app/android/` e `app/ios/`; nell’ambiente Linux mancano l’emulatore Android e Xcode. Firmware e dispositivi fisici sono fuori da questo ciclo.

## Prossimi task atomici

1. Aggiungere alla CI companion il typecheck e la suite offline a partire dal lockfile di `app/`.
2. Ripristinare un progetto Android per React Native 0.74 e provare il percorso dashboard → catalogo su emulatore con API locale.
3. Ripristinare il progetto iOS e provare lo stesso percorso su simulatore con macOS e Xcode.
4. Inventariare i prerequisiti di compilazione del firmware MotoLink e documentare il comando di build offline, senza flash.

Qualsiasi futura slice su stato personale, autenticazione o acquisti richiede un contratto separato. Il catalogo pubblico e i relativi test descrivono solo il piano prodotto.
