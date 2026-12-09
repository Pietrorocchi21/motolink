import '@testing-library/react-native/extend-expect';
import AsyncStorage from '@react-native-async-storage/async-storage';
import {
  act,
  fireEvent,
  render,
  screen,
  waitFor,
} from '@testing-library/react-native';
import React from 'react';
import {StyleSheet} from 'react-native';
import App from '../src/App';
import {demos} from '../src/demo/catalog';

beforeEach(async () => {
  jest.useFakeTimers();
  jest.clearAllMocks();
  await AsyncStorage.clear();
});

afterEach(() => {
  act(() => jest.runOnlyPendingTimers());
  jest.useRealTimers();
});

function openTab(name: string) {
  fireEvent.press(screen.getByLabelText(name));
}

test('apre le quattro schede e mostra lo stato del dispositivo reale', async () => {
  render(<App />);
  expect(await screen.findByText('Dispositivo non connesso')).toBeVisible();
  for (const tab of ['Naviga', 'Viaggi', 'Altro', 'Home']) {
    openTab(tab);
    expect(screen.getByRole('header', {name: tab})).toBeVisible();
  }
});

test('salva Advanced, lo rilegge al riavvio e nasconde i moduli passando a Core', async () => {
  const app = render(<App />);
  await screen.findByText('Dispositivo non connesso');
  openTab('Viaggi');
  expect(screen.queryByLabelText('Demo Track Mode')).toBeNull();

  openTab('Altro');
  fireEvent.press(screen.getByRole('radio', {name: 'Advanced'}));
  await waitFor(() =>
    expect(screen.getByRole('radio', {name: 'Advanced'})).toBeChecked(),
  );
  app.unmount();

  render(<App />);
  await screen.findByText('Dispositivo non connesso');
  openTab('Viaggi');
  expect(screen.getByLabelText('Demo Track Mode')).toBeVisible();

  openTab('Altro');
  fireEvent.press(screen.getByRole('radio', {name: 'Core'}));
  await waitFor(() =>
    expect(screen.getByRole('radio', {name: 'Core'})).toBeChecked(),
  );
  expect(screen.queryByLabelText('Demo Smartphone e action camera')).toBeNull();
  openTab('Viaggi');
  expect(screen.queryByLabelText('Demo Track Mode')).toBeNull();
});

test('mostra un errore e mantiene Core se il salvataggio fallisce', async () => {
  jest.mocked(AsyncStorage.setItem).mockRejectedValueOnce(new Error('storage'));
  render(<App />);
  await screen.findByText('Dispositivo non connesso');
  openTab('Altro');
  fireEvent.press(screen.getByRole('radio', {name: 'Advanced'}));
  expect(await screen.findByRole('alert')).toHaveTextContent(
    /Impossibile salvare/,
  );
  expect(screen.getByRole('radio', {name: 'Core'})).toBeChecked();
});

test('avvia Core con un avviso se la lettura del profilo fallisce', async () => {
  jest.mocked(AsyncStorage.getItem).mockRejectedValueOnce(new Error('storage'));
  render(<App />);
  expect(screen.getByText('Caricamento configurazione…')).toBeVisible();
  await screen.findByText('Dispositivo non connesso');
  openTab('Altro');
  expect(screen.getByRole('radio', {name: 'Core'})).toBeChecked();
  expect(screen.getByRole('alert')).toHaveTextContent(/Impossibile leggere/);
});

test('tutte le demo sono marcate e mostrano un risultato locale interattivo', async () => {
  await AsyncStorage.setItem('motolink:tier', 'Advanced');
  render(<App />);
  await screen.findByText('Dispositivo non connesso');

  expect(demos).toHaveLength(14);
  for (const demo of demos) {
    openTab(demo.tab);
    fireEvent.press(screen.getByLabelText(`Demo ${demo.title}`));
    expect(screen.getByText('Demo · Dati simulati')).toBeVisible();
    expect(screen.getByText(demo.sample)).toBeVisible();
    if (demo.id === 'telemetry') {
      expect(StyleSheet.flatten(screen.getByText('60').props.style).color).toBe(
        '#FFFFFF',
      );
    }
    fireEvent.press(screen.getByRole('button', {name: demo.action}));
    expect(screen.getByText(demo.result)).toBeVisible();
    if (demo.id === 'telemetry') {
      expect(StyleSheet.flatten(screen.getByText('78').props.style).color).toBe(
        '#FF626A',
      );
    }
    fireEvent.press(screen.getByRole('button', {name: 'Chiudi demo'}));
    expect(screen.queryByText('Demo · Dati simulati')).toBeNull();
  }
});

test('analizza un GPX incollato e rimuove il risultato quando cambia il testo', async () => {
  render(<App />);
  await screen.findByText('Dispositivo non connesso');
  openTab('Naviga');
  const input = screen.getByLabelText('Contenuto GPX');
  const button = screen.getByRole('button', {name: 'Analizza GPX'});

  expect(button).toBeDisabled();
  fireEvent.changeText(
    input,
    '<gpx><rte><rtept lat="0" lon="0"/><rtept lat="0" lon="1"/></rte></gpx>',
  );
  fireEvent.press(button);
  expect(screen.getByText('2 punti · 1 segmento · 111,19 km')).toBeVisible();

  fireEvent.changeText(input, '<gpx/>');
  expect(screen.queryByText(/111,19 km/)).toBeNull();
  fireEvent.press(button);
  expect(screen.getByRole('alert')).toHaveTextContent(/non contiene tracce/);
});
