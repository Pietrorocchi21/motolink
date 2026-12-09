# MotoLink

MotoLink è un progetto di dispositivo circolare e app companion per motociclisti. L'obiettivo è integrare navigazione, telemetria, viaggi, sicurezza, gruppi e multimedia in un'esperienza modulare Core/Advanced.

> **Stato reale:** il repository contiene al momento una base di codice iniziale e diversi placeholder. La visione e i moduli descritti nei documenti non devono essere interpretati come funzionalità già operative. Consultare sempre la roadmap e l'handoff.

## Da dove riprendere

1. Leggere [AGENTS.md](AGENTS.md) prima di intervenire con Codex o un altro agente.
2. Leggere [docs/HANDOFF.md](docs/HANDOFF.md): è il punto di ripresa principale per un nuovo account.
3. Consultare [specifica funzionale](docs/functional_spec.md), [architettura verificata](docs/architecture.md), [roadmap](docs/roadmap.md) e [decisioni](docs/decisions.md).

## Visione prodotto

- App mobile semplice con navigazione principale Home / Naviga / Viaggi / Altro.
- Dispositivo e identità visiva MotoLink circolari.
- Modalità Core e Advanced con opzioni Advanced nascoste quando Core è selezionato.
- Tutti i moduli V1 esplorabili almeno in modalità Demo, chiaramente separata dai dati reali.
- Moduli previsti: navigazione/GPX, telemetria, Track Mode, gruppi, sicurezza, Waveify, smartphone/action camera, meteo, analisi viaggi, dispositivo/firmware e account.

Prezzi discussi (Core 149 €, Advanced 199 €, servizi/add-on fino a circa 20 €/mese) sono ipotesi di concept e non listino commerciale confermato.

## Struttura attualmente presente

- `app/`: sorgenti iniziali React Native / TypeScript.
- `api/`: server Fastify minimale e route placeholder.
- `firmware/` e `motolink/firmware/`: sorgenti firmware iniziali in due percorsi distinti; percorso canonico da decidere.
- `docs/`: requisiti, catalogo, wireframe e documentazione di progetto.

## Stato build e test

Al 9 dicembre 2026 non è stata verificata una build completa. I componenti e i servizi app ispezionati sono in gran parte stub; il repository non mostra una configurazione test automatizzata completa. Non considerare il progetto pronto per APK o uso su moto finché non vengono completati implementazione, test e prove hardware.

## Repository

[GitHub — Pietrorocchi21/motolink](https://github.com/Pietrorocchi21/motolink)
