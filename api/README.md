# API MotoLink

MotoLink supporta la linea Node.js 24 LTS a partire da 24.22.1. La CI usa la versione minima esatta in `api/.nvmrc`. Node 20 ha raggiunto il fine vita e la compatibilità con altre linee non è verificata. [Calendario Node.js](https://github.com/nodejs/Release#release-schedule)

Dalla radice del repository, con quella versione attiva:

```sh
npm --prefix api ci --no-audit --no-fund
npm --prefix api test
npm --prefix api start
```

Per impostazione predefinita ascolta soltanto su `127.0.0.1:3000`.
`HOST` e `PORT` sono variabili d'ambiente del processo. Nessun database
o segreto è richiesto per questo primo endpoint in sola lettura.

- `GET /health`: restituisce `{"status":"ok"}` se il processo risponde.
- `GET /features/catalog`: restituisce i 26 elementi del catalogo. Ogni
  elemento ha `id` stabile, `name`, `category` e `availability: "planned"`.
  Il catalogo descrive il prodotto previsto, non i diritti dell'utente,
  le funzionalità già operative o i prezzi.
- Attivazione, disattivazione e stato utente sono ancora da implementare.
  Gli endpoint non registrati restituiscono 404.

Esempio: `curl --fail http://127.0.0.1:3000/features/catalog`.
