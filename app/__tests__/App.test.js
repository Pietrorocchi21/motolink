import React from 'react';
import {fireEvent, render, screen} from '@testing-library/react-native';
import App from '../src/App';

const item = {id: 'waveify', name: 'Waveify', category: 'media', availability: 'planned'};
const reply = payload => ({ok: true, json: async () => payload});

afterEach(() => jest.restoreAllMocks());

test('opens the catalog from the dashboard and retries an invalid response', async () => {
  const request = jest.spyOn(global, 'fetch')
    .mockResolvedValueOnce(reply([{...item, availability: 'active'}]))
    .mockResolvedValueOnce(reply([item]));
  render(<App />);
  fireEvent.press(screen.getByRole('button', {name: 'Catalogo funzioni'}));
  expect(screen.getByText('Caricamento del catalogo…')).toBeTruthy();
  await screen.findByText('Il formato del catalogo ricevuto non è valido.');
  fireEvent.press(screen.getByRole('button', {name: 'Riprova'}));
  await screen.findByText('Waveify');
  expect(screen.getByText('Pianificata')).toBeTruthy();
  expect(screen.getAllByRole('button')).toHaveLength(1);
  fireEvent.press(screen.getByRole('button', {name: 'Torna alla dashboard'}));
  expect(screen.getByRole('button', {name: 'Catalogo funzioni'})).toBeTruthy();
  expect(request.mock.calls.map(([, options]) => options.method)).toEqual(['GET', 'GET']);
});

test('recovers from an offline API and displays an empty catalog', async () => {
  jest.spyOn(global, 'fetch').mockRejectedValueOnce(new TypeError('Network request failed'))
    .mockResolvedValueOnce(reply([]));
  render(<App />);
  fireEvent.press(screen.getByRole('button', {name: 'Catalogo funzioni'}));
  await screen.findByText('Impossibile caricare il catalogo.');
  fireEvent.press(screen.getByRole('button', {name: 'Riprova'}));
  await screen.findByText('Nessuna funzione in catalogo.');
});
