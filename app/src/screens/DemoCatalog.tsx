import React from 'react';
import {SafeAreaView, StyleSheet, Text} from 'react-native';
import {catalog} from '../../../api/catalog';
import CatalogList from '../components/CatalogList';
import {parseCatalog} from '../services/FeatureCatalog';

const items = parseCatalog(catalog);

export default function DemoCatalog() {
  return (
    <SafeAreaView style={styles.screen}>
      <Text accessibilityRole="header" style={styles.title}>Catalogo demo</Text>
      <Text style={styles.description}>Dati locali · {items.length} funzioni pianificate</Text>
      <CatalogList items={items} />
    </SafeAreaView>
  );
}

const styles = StyleSheet.create({
  screen: {flex: 1, padding: 16},
  title: {fontSize: 24, fontWeight: '600'},
  description: {marginTop: 4, marginBottom: 16},
});
