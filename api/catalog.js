'use strict';

const groups = {
  navigation: {
    'turn-by-turn': 'Turn-by-Turn',
    'gpx-import': 'Import GPX',
    'offline-navigation': 'Navigazione offline',
    'navigation-dashboard': 'Dashboard navigazione',
  },
  telemetry: {
    'live-speed': 'Velocità in tempo reale',
    'lean-angle': 'Inclinometro',
    'ecu-data': 'Dati ECU',
    'ride-recorder': 'Black box',
    'ride-analysis': 'Analisi stile guida',
  },
  groups: {
    'rider-location': 'Posizione compagni',
    'rider-distance': 'Distanza motociclisti',
    'location-sharing': 'Condivisione posizione',
    'group-chat': 'Chat gruppo',
    'voice-calls': 'Chiamate vocali',
  },
  safety: {
    'anti-theft': 'Antifurto',
    'motorcycle-location': 'Localizzazione moto',
    'crash-detection': 'Rilevamento cadute',
    'emergency-assistance': 'Funzioni emergenza',
  },
  media: {
    waveify: 'Waveify',
    'music-controls': 'Controlli musicali',
    'action-cam': 'Controllo Action Cam',
    'moment-marking': 'Marcatura momenti',
  },
  interface: {
    weather: 'Meteo',
    'night-mode': 'Modalità notturna',
    'custom-dashboard': 'Dashboard personalizzata',
    'voice-assistant': 'Assistente vocale',
  },
};

const categories = Object.freeze(Object.keys(groups));
const catalog = Object.freeze(
  Object.entries(groups).flatMap(([category, entries]) =>
    Object.entries(entries).map(([id, name]) =>
      Object.freeze({ id, name, category, availability: 'planned' }),
    ),
  ),
);

module.exports = { catalog, categories };
