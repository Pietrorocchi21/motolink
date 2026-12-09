export type Tier = 'Core' | 'Advanced';
export type Tab = 'Home' | 'Naviga' | 'Viaggi' | 'Altro';

type Demo = {
  id: string;
  tab: Tab;
  title: string;
  advancedOnly?: boolean;
  sample: string;
  action: string;
  result: string;
};

export const demos: Demo[] = [
  {
    id: 'telemetry',
    tab: 'Home',
    title: 'Telemetria',
    sample: 'Velocità di esempio',
    action: 'Cambia velocità di esempio',
    result: 'Secondo campione di velocità',
  },
  {
    id: 'weather',
    tab: 'Home',
    title: 'Meteo',
    sample: 'Passo della Futa · 18 °C · Parzialmente nuvoloso',
    action: 'Vedi previsione',
    result: 'Ore 16:00 · 15 °C · Pioggia',
  },
  {
    id: 'music',
    tab: 'Home',
    title: 'Waveify',
    sample: 'Player in pausa · Strada aperta',
    action: 'Simula riproduzione',
    result: 'Riproduzione simulata · Strada aperta',
  },
  {
    id: 'route',
    tab: 'Naviga',
    title: 'Anteprima percorso',
    sample: 'Bologna → Passo della Futa · 68 km',
    action: 'Vedi prossima manovra',
    result: 'Tra 400 m svolta a destra sulla SP65',
  },
  {
    id: 'gpx',
    tab: 'Naviga',
    title: 'Traccia GPX',
    sample: 'appennino-demo.gpx · Traccia di esempio',
    action: 'Apri riepilogo traccia',
    result: '42 km · 780 m di dislivello · 126 punti',
  },
  {
    id: 'rides',
    tab: 'Viaggi',
    title: 'Storico viaggi',
    sample: 'Giro dell’Appennino · 14 giugno · 126 km',
    action: 'Vedi dettagli viaggio',
    result: '2 h 34 min · Lago di Suviana → Passo della Raticosa',
  },
  {
    id: 'analysis',
    tab: 'Viaggi',
    title: 'Analisi guida',
    advancedOnly: true,
    sample: 'Giro dell’Appennino · Riepilogo sessione',
    action: 'Vedi metriche',
    result: 'Velocità media in movimento · 49 km/h',
  },
  {
    id: 'track',
    tab: 'Viaggi',
    title: 'Track Mode',
    advancedOnly: true,
    sample: 'Sessione in pista · 3 giri',
    action: 'Vedi miglior giro',
    result: 'Giro 3 · 1:48.6',
  },
  {
    id: 'groups',
    tab: 'Altro',
    title: 'Gruppi',
    sample: 'Gruppo di esempio · 3 partecipanti',
    action: 'Vedi partecipanti',
    result: 'Anna · Luca · Sara',
  },
  {
    id: 'safety',
    tab: 'Altro',
    title: 'Sicurezza',
    sample: 'Antifurto e assistenza · Anteprima avvisi',
    action: 'Mostra esempio di avviso',
    result: 'Avviso simulato · Movimento rilevato',
  },
  {
    id: 'camera',
    tab: 'Altro',
    title: 'Smartphone e action camera',
    advancedOnly: true,
    sample: 'Action camera di esempio · In attesa',
    action: 'Simula registrazione',
    result: 'Registrazione simulata',
  },
  {
    id: 'device',
    tab: 'Altro',
    title: 'Dispositivo e firmware',
    sample: 'Dispositivo reale non connesso',
    action: 'Vedi scheda di esempio',
    result: 'MotoLink demo · Batteria 82% · Firmware di esempio 1.0',
  },
  {
    id: 'account',
    tab: 'Altro',
    title: 'Account, garage e sincronizzazione',
    sample: 'Profilo di esempio · Alex',
    action: 'Apri garage di esempio',
    result: '1 moto nel garage · Sincronizzazione non configurata',
  },
  {
    id: 'display',
    tab: 'Altro',
    title: 'Display',
    sample: 'Luminosità di esempio · 70%',
    action: 'Anteprima modalità notturna',
    result: 'Modalità notturna di esempio · 20%',
  },
];
