import React from 'react';
import {AppRegistry} from 'react-native';
import {render, fireEvent, screen} from '@testing-library/react-native';

test('registered MotoLink entry opens the live API catalog', async () => {
  const registry = jest.spyOn(AppRegistry, 'registerComponent');
  require('../index');
  const [, getRoot] = registry.mock.calls.find(([name]) => name === 'MotoLink');
  const App = getRoot();
  render(<App />);
  fireEvent.press(screen.getByRole('button', {name: 'Catalogo funzioni'}));
  await screen.findByText('Turn-by-Turn', {}, {timeout: 5000});
  expect(screen.getAllByText('Pianificata').length).toBeGreaterThan(0);
});
