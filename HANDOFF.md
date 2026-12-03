# MotoLink · checkpoint 003

3 dicembre 2026. Ripartire da `origin/chore/companion-ci` nel repository privato `Pietrorocchi21/motolink`. Il ramo parte dal checkpoint 002 verificato, `fa2d90f62d9547592883980f1a42c2412d500750`. Il checkpoint precedente documenta il catalogo in sola lettura e le prove HTTP e Metro. [Handoff 002](https://github.com/Pietrorocchi21/motolink/blob/fa2d90f62d9547592883980f1a42c2412d500750/HANDOFF.md)

## CI companion

Il commit `6358d9f589b2d7c1323b22839d788306e7ba7575` aggiunge `.github/workflows/companion.yml`. Il workflow parte su push e pull request che modificano `app/**`, il workflow stesso o `api/.nvmrc`, condiviso con la CI API. Il job usa Ubuntu 24.04 e installa le dipendenze da `app/package-lock.json`. [Workflow verificato](https://github.com/Pietrorocchi21/motolink/blob/6358d9f589b2d7c1323b22839d788306e7ba7575/.github/workflows/companion.yml)

Dalla directory `app/`, con Node 24.22.1, npm 11.9.0 e `CI=true`, sono passati in locale gli stessi tre passaggi del job.

| Comando | Esito locale |
| --- | --- |
| `npm ci --no-audit --no-fund` | Installati 751 pacchetti dal lockfile |
| `npm run typecheck` | `tsc --noEmit` terminato con codice 0 |
| `npm test` | 2 suite Jest passate, 12/12 test offline del client e della schermata |

GitHub Actions ha completato con successo il run Companion #1 sul commit `6358d9f`. Installazione, typecheck e test hanno restituito esito positivo. [Run Companion](https://github.com/Pietrorocchi21/motolink/actions/runs/47099307141)

La CI API conserva il workflow del checkpoint 002. Il suo ultimo risultato verificato è il job verde su `301bbd9`. [Run API](https://github.com/Pietrorocchi21/motolink/actions/runs/47098828999)

## Prossimi task atomici

1. Ripristinare il progetto nativo `app/android/` per React Native 0.74 e verificare la compilazione della variante debug.
2. Avviare la build debug su emulatore Android e verificare il percorso dashboard → catalogo pianificato con l’API locale.
3. Ripristinare il progetto `app/ios/` e verificare lo stesso percorso su simulatore con macOS e Xcode.
4. Inventariare i prerequisiti di compilazione del firmware MotoLink e documentare il comando di build offline.

Le verifiche di questo checkpoint coprono TypeScript e Jest. La prova su emulatore resta aperta.
