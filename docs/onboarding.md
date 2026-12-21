# Avvio per sviluppatori

Prima di iniziare, controllare dalla radice `git branch --show-current`
e `git rev-parse HEAD`. Consultare la [mappa dei rami](HANDOFF.md#quale-ramo-consultare).
Nessuna delle tre revisioni confrontate contiene un manifest npm alla radice.

## Firmware su codex/omniriq-os-audit

Dalla radice eseguire `python3 -B scripts/validate_project.py` per la struttura.
Seguire il [README](../README.md#scegliere-la-prova) per i profili di banco.
Il primo banco BMI270 e BLE usa `imu`. Per i servizi disponibili consultare
la [tabella GATT](protocol.md). Il servizio 0x2A56 riguarda solo il mock storico.

## Android e iOS nella PR mobile

Usare una copia separata di [codex/motolink-mobile-baseline a 585f681](https://github.com/Pietrorocchi21/motolink/tree/585f681398b421de9e6b6dd3b1abecbe3dda2831/app).
Prima di installare, controllare che in `app/` siano presenti `package-lock.json`,
`android/gradlew` e `ios/Podfile`. Questi file distinguono la baseline mobile
dallo scheletro presente nel ramo firmware.

Seguire la [guida mobile della stessa revisione](https://github.com/Pietrorocchi21/motolink/blob/585f681398b421de9e6b6dd3b1abecbe3dda2831/app/README.md)
per i prerequisiti e i comandi da eseguire in `app/`. La demo usa dati locali.
Su Android lasciare la porta 3000 libera per Metro.

## API facoltativa della PR

In `api/` della stessa copia, con Node.js 20 o successivo, eseguire
`npm ci` e `npm test`. Il server di prova espone `GET /health`.
Se Metro occupa la porta 3000, in Bash usare ad esempio `PORT=3001 npm start`
con la porta 3001 libera. Il controllo di salute non richiede PostgreSQL.
