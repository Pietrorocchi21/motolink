import React, {useState} from 'react';
import {Button, Platform, SafeAreaView, StyleSheet} from 'react-native';
import Dashboard from './screens/Dashboard';
import FeatureManagerScreen from './screens/FeatureManagerScreen';

const localApi = Platform.OS === 'android' ? 'http://10.0.2.2:3000' : 'http://127.0.0.1:3000';

export default function App() {
  const [showCatalog, setShowCatalog] = useState(false);
  return (
    <SafeAreaView style={styles.screen}>
      {showCatalog ? (
        <>
          <Button title="Torna alla dashboard" onPress={() => setShowCatalog(false)} />
          <FeatureManagerScreen baseUrl={localApi} />
        </>
      ) : (
        <>
          <Dashboard />
          <Button title="Catalogo funzioni" onPress={() => setShowCatalog(true)} />
        </>
      )}
    </SafeAreaView>
  );
}

const styles = StyleSheet.create({screen: {flex: 1}});
