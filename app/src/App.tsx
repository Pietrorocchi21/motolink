import AsyncStorage from '@react-native-async-storage/async-storage';
import {createBottomTabNavigator} from '@react-navigation/bottom-tabs';
import {DarkTheme, NavigationContainer} from '@react-navigation/native';
import React, {useEffect, useRef, useState} from 'react';
import {
  ActivityIndicator,
  StatusBar,
  StyleSheet,
  Text,
  View,
} from 'react-native';
import {SafeAreaProvider} from 'react-native-safe-area-context';
import {Tab, Tier} from './demo/catalog';
import Dashboard from './screens/Dashboard';

const tierKey = 'motolink:tier';
const tabs: Tab[] = ['Home', 'Naviga', 'Viaggi', 'Altro'];
const Navigator = createBottomTabNavigator<Record<Tab, undefined>>();
const theme = {
  ...DarkTheme,
  colors: {
    ...DarkTheme.colors,
    primary: '#76E3BA',
    background: '#101820',
    card: '#1B2631',
  },
};

export default function App() {
  const [tier, setTier] = useState<Tier | null>(null);
  const [saving, setSaving] = useState(false);
  const [error, setError] = useState<string | null>(null);
  const writing = useRef(false);

  useEffect(() => {
    let mounted = true;
    async function loadTier() {
      try {
        const stored = await AsyncStorage.getItem(tierKey);
        if (mounted) {
          setTier(stored === 'Advanced' ? 'Advanced' : 'Core');
        }
      } catch {
        if (mounted) {
          setError('Impossibile leggere la configurazione salvata.');
          setTier('Core');
        }
      }
    }
    loadTier();
    return () => {
      mounted = false;
    };
  }, []);

  async function changeTier(next: Tier) {
    if (writing.current || (next === tier && !error)) {
      return;
    }
    writing.current = true;
    setSaving(true);
    setError(null);
    try {
      await AsyncStorage.setItem(tierKey, next);
      setTier(next);
    } catch {
      setError('Impossibile salvare la configurazione. Riprova.');
    } finally {
      writing.current = false;
      setSaving(false);
    }
  }

  return (
    <SafeAreaProvider>
      <StatusBar barStyle="light-content" backgroundColor="#101820" />
      {tier === null ? (
        <View style={styles.loading}>
          <ActivityIndicator color="#76E3BA" />
          <Text style={styles.loadingText}>Caricamento configurazione…</Text>
        </View>
      ) : (
        <NavigationContainer theme={theme}>
          <Navigator.Navigator
            screenOptions={{
              headerShown: false,
              tabBarLabelPosition: 'beside-icon',
              tabBarLabelStyle: styles.label,
              tabBarIconStyle: styles.hiddenIcon,
              tabBarInactiveTintColor: '#CAD4DE',
            }}>
            {tabs.map(tab => (
              <Navigator.Screen
                key={tab}
                name={tab}
                options={{tabBarAccessibilityLabel: tab}}>
                {() => (
                  <Dashboard
                    tab={tab}
                    tier={tier}
                    saving={saving}
                    error={error}
                    onTierChange={changeTier}
                  />
                )}
              </Navigator.Screen>
            ))}
          </Navigator.Navigator>
        </NavigationContainer>
      )}
    </SafeAreaProvider>
  );
}

const styles = StyleSheet.create({
  loading: {
    flex: 1,
    justifyContent: 'center',
    alignItems: 'center',
    gap: 12,
    backgroundColor: '#101820',
  },
  loadingText: {color: '#FFFFFF'},
  hiddenIcon: {display: 'none'},
  label: {fontSize: 14, fontWeight: '600', marginLeft: 0},
});
