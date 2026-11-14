import React from 'react';
import { NavigationContainer } from '@react-navigation/native';
import Dashboard from './screens/Dashboard';

export default function App(){
  return (
    <NavigationContainer>
      <Dashboard />
    </NavigationContainer>
  );
}
