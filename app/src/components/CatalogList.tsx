import React from 'react';
import {FlatList, StyleSheet, Text, View} from 'react-native';
import type {CatalogFeature} from '../services/FeatureCatalog';

export default function CatalogList({items}: {items: CatalogFeature[]}) {
  return (
    <FlatList
      data={items}
      keyExtractor={item => item.id}
      ListEmptyComponent={<Text>Nessuna funzione in catalogo.</Text>}
      renderItem={({item}) => (
        <View style={styles.row}>
          <Text style={styles.name}>{item.name}</Text>
          <Text>Pianificata</Text>
        </View>
      )}
    />
  );
}

const styles = StyleSheet.create({
  row: {paddingVertical: 8},
  name: {fontWeight: '600'},
});
