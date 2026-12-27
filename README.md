# Omniriq

Omniriq è un progetto di dispositivo circolare e app companion per motociclisti. L'obiettivo è integrare navigazione, telemetria, viaggi, sicurezza, gruppi e multimedia in un'esperienza modulare Core/Advanced.

> **Stato reale:** il repository contiene al momento una base di codice iniziale e diversi placeholder. La visione e i moduli descritti nei documenti non devono essere interpretati come funzionalità già operative. Consultare sempre la roadmap e l'handoff.

> **Nome:** il prodotto si chiama ora **Omniriq** (prima MotoLink). Il 27 dicembre 2026 la presentazione originale della repository StreetRideLink è stata unita a questa repository: vedi [presentazione in italiano](docs/presentation.md) e [presentation in English](docs/presentation_en.md). Identificatori interni, percorsi e nomi tecnici esistenti (ad esempio `motolink/`, le skill `motolink-*` e i workflow) restano invariati per compatibilità finché non si decide una migrazione dedicata.

## Da dove riprendere

1. Leggere [AGENTS.md](AGENTS.md) prima di intervenire con Codex o un altro agente.
2. Leggere [docs/HANDOFF.md](docs/HANDOFF.md): è il punto di ripresa principale per un nuovo account.
3. Consultare [Development OS](docs/development_os.md) e [workflow agenti](docs/agent_workflow.md) per autonomia, skill e controlli.
4. Consultare [specifica funzionale](docs/functional_spec.md), [architettura verificata](docs/architecture.md), [roadmap](docs/roadmap.md) e [decisioni](docs/decisions.md).

## Visione prodotto

- App mobile semplice con navigazione principale Home / Naviga / Viaggi / Altro.
- Dispositivo e identità visiva Omniriq circolari.
- Modalità Core e Advanced con opzioni Advanced nascoste quando Core è selezionato.
- Tutti i moduli V1 esplorabili almeno in modalità Demo, chiaramente separata dai dati reali.
- Moduli previsti: navigazione/GPX, telemetria, Track Mode, gruppi, sicurezza, Waveify, smartphone/action camera, meteo, analisi viaggi, dispositivo/firmware e account.

Prezzi discussi (Core 149 €, Advanced 199 €, servizi/add-on fino a circa 20 €/mese) sono ipotesi di concept e non listino commerciale confermato.

## Development OS

Il progetto include skill locali in .agents/skills/, istruzioni globali in AGENTS.md, un workflow GitHub Actions e uno script di validazione strutturale senza dipendenze esterne. La CI iniziale non dichiara che app o firmware compilino: verifica solo la presenza dei documenti/skill e la validità dei manifest JSON.

## Struttura attualmente presente

- app/: sorgenti iniziali React Native / TypeScript.
- api/: server Fastify minimale e route placeholder.
- firmware/ e motolink/firmware/: sorgenti firmware iniziali in due percorsi distinti; percorso canonico da decidere.
- docs/: requisiti, catalogo, wireframe e documentazione di progetto.
- .agents/skills/: skill specifiche del progetto (identificatori interni `motolink-*` invariati per compatibilità).
- scripts/: controlli deterministici del repository.
- .github/workflows/: automazioni CI.

## Stato build e test

Al 9 dicembre 2026 non è stata verificata una build completa. I componenti e i servizi app ispezionati sono in gran parte stub; il repository non mostra una configurazione test automatizzata applicativa completa. Non considerare il progetto pronto per APK o uso su moto finché non vengono completati implementazione, test e prove hardware.

## Repository

[GitHub — Pietrorocchi21/motolink](https://github.com/Pietrorocchi21/motolink)
