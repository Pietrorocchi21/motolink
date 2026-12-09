import React, {useState} from 'react';
import {Pressable, StyleSheet, Text, TextInput, View} from 'react-native';
import {GpxSummary, summarizeGpx} from './summarizeGpx';

export default function GpxPreview() {
  const [input, setInput] = useState('');
  const [result, setResult] = useState<GpxSummary | string | null>(null);
  return (
    <View style={styles.panel}>
      <Text accessibilityRole="header" style={styles.title}>
        Anteprima GPX locale
      </Text>
      <Text style={styles.text}>Incolla il contenuto del file GPX.</Text>
      <TextInput
        accessibilityLabel="Contenuto GPX"
        autoCapitalize="none"
        autoCorrect={false}
        multiline
        onChangeText={value => {
          setInput(value);
          setResult(null);
        }}
        style={styles.input}
        value={input}
      />
      <Pressable
        accessibilityRole="button"
        accessibilityState={{disabled: !input.trim()}}
        disabled={!input.trim()}
        onPress={() => {
          try {
            setResult(summarizeGpx(input));
          } catch (error) {
            setResult(
              error instanceof Error ? error.message : 'GPX non leggibile.',
            );
          }
        }}
        style={[styles.button, !input.trim() && styles.disabled]}>
        <Text style={styles.title}>Analizza GPX</Text>
      </Pressable>
      {typeof result === 'string' && (
        <Text accessibilityRole="alert" style={styles.text}>
          {result}
        </Text>
      )}
      {result && typeof result !== 'string' && (
        <Text accessibilityLiveRegion="polite" style={styles.text}>
          {result.points} {result.points === 1 ? 'punto' : 'punti'} ·{' '}
          {result.segments} {result.segments === 1 ? 'segmento' : 'segmenti'} ·{' '}
          {result.distanceKm.toFixed(2).replace('.', ',')} km
        </Text>
      )}
    </View>
  );
}

const styles = StyleSheet.create({
  panel: {backgroundColor: '#1B2631', padding: 14, borderRadius: 12, gap: 10},
  title: {color: '#FFFFFF', fontSize: 17, fontWeight: '600'},
  text: {color: '#CAD4DE', fontSize: 16},
  input: {
    minHeight: 88,
    maxHeight: 160,
    borderWidth: 1,
    borderColor: '#65788A',
    borderRadius: 8,
    padding: 10,
    color: '#FFFFFF',
    textAlignVertical: 'top',
  },
  button: {
    alignSelf: 'flex-start',
    backgroundColor: '#25473E',
    borderRadius: 8,
    padding: 12,
  },
  disabled: {opacity: 0.5},
});
