# MotoLink — Specifica funzionale

> Documento di prodotto e requisiti. La presenza di una funzione in questa specifica non dimostra che sia già implementata: verificare codice, test e integrazioni prima di dichiararla disponibile.

## 1. Visione
MotoLink è un ecosistema per motociclisti composto da dispositivo Core/Advanced, app companion e servizi opzionali. L'obiettivo è riunire telemetria, navigazione, sicurezza, gruppi e multimedia in un'esperienza modulare.

## 2. Principi di prodotto
- Le funzioni devono essere modulari e attivabili in modo comprensibile.
- La disponibilità dipende da hardware, piano e configurazione effettivamente supportati.
- La selezione Core/Advanced deve essere persistente. Se è selezionato Core, le opzioni non disponibili su Core devono essere nascoste o chiaramente indicate come non incluse; non devono apparire come attive.
- Ogni funzione deve mostrare stato: disponibile, inclusa, attiva, da configurare, non supportata o non connessa.
- Le schermate Demo devono essere chiaramente distinguibili dai dati reali: non simulare connessioni, GPS, ECU o sensori come se fossero live.
- Non promettere servizi cloud, streaming, chiamate o localizzazione in tempo reale finché backend, licenze e permessi non sono operativi.

## 3. Dispositivo e livelli
### Core
Configurazione hardware di base. La dotazione esatta e le funzioni incluse devono essere definite dalla distinta base e dalla documentazione firmware prima della vendita.

### Advanced
Configurazione con capacità hardware aggiuntive. Le funzioni che dipendono da sensori o interfacce avanzate devono essere abilitate solo quando il dispositivo le supporta davvero.

Prezzi di riferimento discussi nel concept (non prezzi commerciali confermati):
- Core: 149 €
- Advanced: 199 €
- Eventuali add-on/servizi: fino a circa 20 €/mese come ipotesi da validare.

## 4. Moduli funzionali

### Navigazione
- Visualizzazione percorso e indicazioni.
- Importazione e visualizzazione tracce GPX.
- Mappe e gestione offline, se i dati cartografici e le licenze lo consentono.
- Distanza alla prossima svolta e riepilogo percorso.
- Separare route preview da navigazione GPS turn-by-turn in tempo reale.

### Telemetria
- Velocità e dati veicolo disponibili dalla fonte hardware.
- Inclinazione solo con sensore compatibile e calibrazione valida.
- Dati ECU solo tramite protocollo/adattatore compatibile e testato.
- Registrazione sessioni e analisi successiva.
- Black box solo dopo aver definito retention, privacy e affidabilità dei dati.

### Track mode
- Schermata essenziale per uso in pista.
- Cronometraggio e analisi solo con sorgenti dati e precisione documentate.
- Non presentare misure stimate come strumenti certificati.

### Gruppi
- Creazione e gestione gruppi.
- Condivisione posizione, distanza e stato solo con consenso esplicito e connessione attiva.
- Chat/chiamate sono funzionalità dipendenti da servizi esterni e da una valutazione privacy.

### Sicurezza
- Allarme/antifurto e notifiche solo con sensori e connettività realmente disponibili.
- Rilevamento caduta come funzione di assistenza, non sostitutiva dei dispositivi di emergenza.
- Condivisione posizione e contatti di emergenza configurabili dall'utente.

### Multimedia / Waveify
- Controlli del player e integrazione con Waveify.
- Non dichiarare streaming musicale integrato finché sorgente, diritti e backend non sono definiti.
- I controlli devono rispettare i limiti delle API e dei servizi collegati.

### Smartphone e action camera
- Controlli compatibili con le API ufficiali dei dispositivi supportati.
- Dichiarare in modo esplicito modelli e funzioni effettivamente testati.

### Meteo e analisi guida
- Meteo basato su provider configurato e posizione autorizzata.
- Analisi guida con spiegazione delle metriche e dei limiti; evitare giudizi di sicurezza non supportati.

### Dispositivo, firmware e account
- Pairing, stato connessione, batteria e versione firmware quando disponibili.
- Aggiornamenti firmware con verifica integrità e procedura di recupero.
- Garage, profilo, sincronizzazione e abbonamenti solo se i relativi servizi backend sono presenti.

## 5. Esperienza UI
- Interfaccia pulita e coerente, con priorità alle informazioni utili durante la guida.
- Velocità: specifica visiva richiesta nel concept: valore bianco fino a 60 km/h, rosso oltre 60 km/h. Il comportamento va verificato nell'implementazione.
- Le schermate devono avere gerarchia e stati coerenti; evitare layer duplicati o testi decorativi non funzionali.
- Il logo MotoLink è circolare.
- La navigazione deve distinguere chiaramente anteprima percorso, navigazione attiva e assenza di segnale.
- Le demo non devono confondere dati fittizi e dati reali.

## 6. Demo e test
- Ogni modulo previsto può avere una modalità Demo per esplorare UI e flussi.
- La Demo non equivale a integrazione hardware/backend.
- Testare almeno: cambio Core/Advanced, persistenza selezione, feature gating, stati non configurati, perdita connessione, permessi negati, dati mancanti e modalità offline.
- Testare layout e leggibilità su più dimensioni schermo.

## 7. Sicurezza e privacy
- Richiedere consenso prima di condividere posizione o dati personali.
- Conservare solo i dati necessari e definire tempi di retention.
- Proteggere credenziali e token tramite storage sicuro.
- Non inserire API key o segreti nei repository.
- Documentare provider esterni, permessi e trattamento dati.

## 8. Criteri di accettazione
Una funzione può essere marcata come implementata solo se:
1. esiste codice funzionante nel repository;
2. sono presenti test o una verifica riproducibile;
3. dipendenze hardware/backend/permessi sono documentate;
4. la UI rappresenta correttamente stati di errore e assenza del servizio;
5. README e documentazione corrispondono al comportamento reale.

## 9. Stato e decisioni da confermare
Prima di una release commerciale occorre verificare:
- architettura effettiva di app, backend e firmware;
- protocolli BLE/USB/ECU supportati;
- modelli hardware e sensori;
- servizi cloud e costi operativi;
- licenze mappe, streaming e provider;
- piani Core/Advanced e modello di abbonamento;
- test su dispositivo fisico e processo OTA.
