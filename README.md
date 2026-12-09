# MotoLink

MotoLink è un progetto di dispositivo circolare e app companion per motociclisti. L'obiettivo è integrare navigazione, telemetria, viaggi, sicurezza, gruppi e multimedia in un'esperienza modulare Core/Advanced.

> **Stato reale:** la base mobile include navigazione, profilo Core/Advanced persistente e Demo locali. È disponibile anche un’anteprima GPX locale da testo incollato. L’API risponde a `GET /health`. Firmware e servizi live sono ancora scheletrici. Gli esiti delle verifiche sono nel [HANDOFF](docs/HANDOFF.md).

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

Il workflow di governance verifica documenti, skill locali e manifest JSON tramite `scripts/validate_project.py`. Il workflow applicativo esegue i test e tenta la build Android.

## Struttura attualmente presente

- `app/`: app React Native / TypeScript, progetti Android/iOS e suite Jest.
- `api/`: server Fastify installabile con endpoint health e route feature placeholder.
- `firmware/` e `motolink/firmware/`: sorgenti firmware iniziali in due percorsi distinti; percorso canonico da decidere.
- `docs/`: requisiti, catalogo, wireframe e documentazione di progetto.

## Stato build e test

Per installazione, avvio e comandi di verifica vedi [app/README.md](app/README.md).

## API locale

Con Node.js 20 o successivo, da `api/`:

```sh
npm ci
npm test
PORT=3211 npm start
```

`GET http://127.0.0.1:3211/health` restituisce `{"status":"ok"}`. Il servizio si lega a loopback per impostazione predefinita. Il workflow `.github/workflows/verify.yml` esegue i test API e le verifiche Android su GitHub Actions.

## Repository

[GitHub — Pietrorocchi21/motolink](https://github.com/Pietrorocchi21/motolink)
