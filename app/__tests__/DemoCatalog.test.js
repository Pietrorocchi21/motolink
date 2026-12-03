import React from 'react';
import {render, screen} from '@testing-library/react-native';
import DemoCatalog from '../src/screens/DemoCatalog';

test('opens the labeled local demo without contacting a server', () => {
  const request = jest.spyOn(global, 'fetch');
  try {
    render(<DemoCatalog />);
    expect(screen.getByRole('header', {name: 'Catalogo demo'})).toBeTruthy();
    expect(screen.getByText('Dati locali · 26 funzioni pianificate')).toBeTruthy();
    expect(screen.getByText('Turn-by-Turn')).toBeTruthy();
    expect(screen.getAllByText('Pianificata').length).toBeGreaterThan(0);
    expect(request).not.toHaveBeenCalled();
  } finally {
    request.mockRestore();
  }
});
