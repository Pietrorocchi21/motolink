# MotoLink Companion

## Catalogo funzioni

Dalla radice del repository, avvia l’[API locale](../api/README.md). In un secondo terminale avvia Metro per il companion React Native 0.74.

```sh
npm --prefix app ci --no-audit --no-fund
npm --prefix app start
```

Dalla dashboard, **Catalogo funzioni** carica `GET /features/catalog`. Ogni voce riporta il nome e lo stato **Pianificata**. Se il servizio è irraggiungibile o i dati sono invalidi, **Riprova** ripete la lettura. **Torna alla dashboard** chiude il catalogo.

L’entry point è `index.js` e il componente registrato è `MotoLink`. La configurazione locale usa `127.0.0.1:3000` per il simulatore iOS e `10.0.2.2:3000` per l’emulatore Android standard. Il checkout contiene il codice JS/TS; per l’esecuzione nativa servono i progetti `android/` e `ios/`.

## Verifica locale

```sh
npm --prefix app run typecheck
npm --prefix app test
```

Il typecheck copre il codice raggiungibile da `index.js`. I test coprono validazione del catalogo, navigazione dalla dashboard, caricamento, errore, retry e catalogo vuoto. Con l’API avviata in locale su `127.0.0.1:3000`, lo smoke apre il componente registrato nel renderer di test e verifica i dati ricevuti via HTTP.

```sh
npm --prefix app run test:catalog:live
```

Per verificare i bundle dalla radice, avvia Metro con `npm --prefix app start -- --host 127.0.0.1 --port 8091` e richiedi le due piattaforme da un altro terminale.

```sh
curl -fsS 'http://127.0.0.1:8091/index.bundle?platform=android&dev=true&minify=false' -o /dev/null
curl -fsS 'http://127.0.0.1:8091/index.bundle?platform=ios&dev=true&minify=false' -o /dev/null
```

## Obiettivi MVP

- Pairing dispositivo
- Dashboard telemetria live
- Profili pilota
- Export GPX
