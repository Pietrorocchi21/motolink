import React, {useState} from 'react';
import {
  Modal,
  Pressable,
  ScrollView,
  StyleSheet,
  Text,
  View,
} from 'react-native';
import {SafeAreaView} from 'react-native-safe-area-context';
import TelemetryCard from '../components/TelemetryCard';
import {demos, Tab, Tier} from '../demo/catalog';
import GpxPreview from '../gpx/GpxPreview';

type Props = {
  tab: Tab;
  tier: Tier;
  saving: boolean;
  error: string | null;
  onTierChange: (tier: Tier) => void;
};

export default function Dashboard({
  tab,
  tier,
  saving,
  error,
  onTierChange,
}: Props) {
  const [selectedId, setSelectedId] = useState<string | null>(null);
  const [showResult, setShowResult] = useState(false);
  const available = demos.filter(
    demo => demo.tab === tab && (!demo.advancedOnly || tier === 'Advanced'),
  );
  const current = available.find(demo => demo.id === selectedId);

  function closeDemo() {
    setSelectedId(null);
    setShowResult(false);
  }

  return (
    <SafeAreaView edges={['top', 'left', 'right']} style={styles.screen}>
      <ScrollView
        contentContainerStyle={styles.page}
        keyboardShouldPersistTaps="handled">
        {tab === 'Home' && (
          <View style={styles.brand}>
            <View style={styles.mark}>
              <Text style={styles.markText}>M</Text>
            </View>
            <Text style={styles.heading}>MotoLink</Text>
          </View>
        )}
        <Text
          accessibilityRole="header"
          style={tab === 'Home' ? styles.title : styles.heading}>
          {tab}
        </Text>
        {tab === 'Home' && (
          <Text style={styles.muted}>Dispositivo non connesso</Text>
        )}
        {tab === 'Altro' && (
          <View style={styles.panel}>
            <Text accessibilityRole="header" style={styles.title}>
              Configurazione
            </Text>
            <View style={styles.options}>
              {(['Core', 'Advanced'] as const).map(option => (
                <Pressable
                  key={option}
                  accessibilityRole="radio"
                  accessibilityState={{
                    checked: tier === option,
                    disabled: saving,
                  }}
                  disabled={saving}
                  onPress={() => onTierChange(option)}
                  style={[styles.option, tier === option && styles.selected]}>
                  <Text style={styles.title}>{option}</Text>
                </Pressable>
              ))}
            </View>
            {saving && <Text style={styles.muted}>Salvataggio…</Text>}
            {error && (
              <Text accessibilityRole="alert" style={styles.muted}>
                {error}
              </Text>
            )}
          </View>
        )}
        {tab === 'Naviga' && <GpxPreview />}
        {available.map(demo => (
          <Pressable
            key={demo.id}
            accessibilityRole="button"
            accessibilityLabel={`Demo ${demo.title}`}
            onPress={() => setSelectedId(demo.id)}
            style={styles.row}>
            <Text style={styles.title}>{demo.title}</Text>
            <Text style={styles.demo}>Demo</Text>
          </Pressable>
        ))}
        {current && (
          <Modal animationType="slide" onRequestClose={closeDemo}>
            <SafeAreaView style={styles.modal}>
              <ScrollView contentContainerStyle={styles.page}>
                <Pressable
                  accessibilityRole="button"
                  onPress={closeDemo}
                  style={styles.option}>
                  <Text style={styles.title}>Chiudi demo</Text>
                </Pressable>
                <Text style={styles.demo}>Demo · Dati simulati</Text>
                <Text accessibilityRole="header" style={styles.heading}>
                  {current.title}
                </Text>
                {current.id === 'telemetry' && (
                  <TelemetryCard speed={showResult ? 78 : 60} />
                )}
                <Text accessibilityLiveRegion="polite" style={styles.title}>
                  {showResult ? current.result : current.sample}
                </Text>
                <Pressable
                  accessibilityRole="button"
                  onPress={() => setShowResult(previous => !previous)}
                  style={styles.option}>
                  <Text style={styles.title}>
                    {showResult ? 'Torna all’esempio' : current.action}
                  </Text>
                </Pressable>
              </ScrollView>
            </SafeAreaView>
          </Modal>
        )}
      </ScrollView>
    </SafeAreaView>
  );
}

const styles = StyleSheet.create({
  screen: {flex: 1},
  page: {padding: 20, gap: 12},
  brand: {flexDirection: 'row', alignItems: 'center', gap: 12, marginBottom: 8},
  mark: {
    borderRadius: 22,
    width: 44,
    height: 44,
    borderWidth: 2,
    borderColor: '#76E3BA',
    alignItems: 'center',
    justifyContent: 'center',
  },
  markText: {color: '#76E3BA', fontSize: 22, fontWeight: '700'},
  heading: {color: '#FFFFFF', fontSize: 32, fontWeight: '700'},
  title: {color: '#FFFFFF', fontSize: 17, fontWeight: '600', flexShrink: 1},
  muted: {color: '#CAD4DE', fontSize: 16},
  panel: {backgroundColor: '#1B2631', padding: 14, borderRadius: 12, gap: 10},
  options: {flexDirection: 'row', flexWrap: 'wrap', gap: 8},
  option: {
    alignSelf: 'flex-start',
    borderRadius: 8,
    padding: 12,
    borderWidth: 1,
    borderColor: '#65788A',
    backgroundColor: '#1B2631',
  },
  selected: {borderColor: '#76E3BA', backgroundColor: '#25473E'},
  row: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    alignItems: 'center',
    gap: 12,
    padding: 16,
    backgroundColor: '#1B2631',
    borderRadius: 12,
  },
  demo: {color: '#76E3BA', fontWeight: '700'},
  modal: {flex: 1, backgroundColor: '#101820'},
});
