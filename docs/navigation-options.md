# Navigazione tra telefono e quadrante

Proposta tecnica da valutare. Oggi il [servizio BLE](protocol.md) trasporta
telemetria IMU. Nessuna delle due opzioni è attiva nell’app.

| Aspetto | Rotta preparata sul telefono | Indicazioni puntuali dal telefono |
|---|---|---|
| Senza Internet | Dopo la validazione, il firmware usa geometria, manovre esplicite e GNSS locale. | Il telefono deve poter calcolare le indicazioni offline e continuare a eseguire la navigazione. |
| Connessione interrotta | Una proposta incompleta lascia attiva la rotta precedente. Una rotta già attivata resta utilizzabile nella sessione con fix affidabile. | Il quadrante deve oscurare istruzioni scadute e attendere un aggiornamento attuale alla ripresa. |
| Quadrante | Il firmware determina progressione, distanza e svolta, gestisce perdita del fix e disegna entrambe le viste. | Il telefono decide la manovra e la distanza. Il firmware gestisce validità e resa. La sola svolta non basta per disegnare la geometria della minimappa. |
| Telemetria | Occorre verificare la continuità delle notifiche IMU durante il trasferimento iniziale. | Occorre verificarla durante aggiornamenti ripetuti e riconnessioni. |

Consiglio la rotta preparata perché riusa la [sessione locale](../firmware/os/include/motolink/bench_route_session.hpp),
il matcher GNSS e il renderer. Il costo è validare e conservare una proposta
entro i limiti di memoria prima di sostituire la rotta attiva. Il banco GPX
attuale accetta una sola manovra esplicita per richiesta. Restano da valutare
gli itinerari più complessi e il trasferimento dall’app. In entrambi i casi
la sottoscrizione IMU resta indipendente e non conferma la ricezione di una rotta.
