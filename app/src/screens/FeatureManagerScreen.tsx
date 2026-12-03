import React, {useEffect, useState} from 'react';
import {Button, FlatList, StyleSheet, Text, View} from 'react-native';
import {fetchFeatureCatalog, InvalidCatalogError} from '../services/FeatureCatalog';
import type {CatalogFeature} from '../services/FeatureCatalog';

type State =
  | {status: 'loading'}
  | {status: 'error'; message: string}
  | {status: 'ready'; items: CatalogFeature[]};

export default function FeatureManagerScreen({baseUrl}: {baseUrl: string}) {
  const [state, setState] = useState<State>({status: 'loading'});
  const [attempt, setAttempt] = useState(0);

  useEffect(() => {
    const request = new AbortController();
    setState({status: 'loading'});
    fetchFeatureCatalog(baseUrl, request.signal).then(
      items => {
        if (!request.signal.aborted) setState({status: 'ready', items});
      },
      error => {
        if (request.signal.aborted) return;
        const message = error instanceof InvalidCatalogError
          ? 'Il formato del catalogo ricevuto non è valido.'
          : 'Impossibile caricare il catalogo.';
        setState({status: 'error', message});
      },
    );
    return () => request.abort();
  }, [baseUrl, attempt]);

  return (
    <View style={styles.screen}>
      <Text accessibilityRole="header" style={styles.heading}>Catalogo funzioni</Text>
      {state.status === 'loading' && <Text>Caricamento del catalogo…</Text>}
      {state.status === 'error' && (
        <View>
          <Text accessibilityRole="alert">{state.message}</Text>
          <Button title="Riprova" onPress={() => setAttempt(n => n + 1)} />
        </View>
      )}
      {state.status === 'ready' && (
        <FlatList
          data={state.items}
          keyExtractor={item => item.id}
          ListEmptyComponent={<Text>Nessuna funzione in catalogo.</Text>}
          renderItem={({item}) => (
            <View style={styles.row}>
              <Text style={styles.name}>{item.name}</Text>
              <Text>Pianificata</Text>
            </View>
          )}
        />
      )}
    </View>
  );
}

const styles = StyleSheet.create({
  screen: {flex: 1, padding: 16},
  heading: {fontSize: 24, fontWeight: '600', marginBottom: 16},
  row: {paddingVertical: 8},
  name: {fontWeight: '600'},
});
