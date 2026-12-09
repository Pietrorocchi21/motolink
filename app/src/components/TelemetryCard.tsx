import React from 'react';
import {StyleSheet, Text, View} from 'react-native';

export default function TelemetryCard({speed}: {speed: number}) {
  return (
    <View style={styles.dial} accessible accessibilityLabel={`${speed} km/h`}>
      <Text style={[styles.speed, speed > 60 && styles.overLimit]}>
        {speed}
      </Text>
      <Text style={styles.unit}>km/h</Text>
    </View>
  );
}

const styles = StyleSheet.create({
  dial: {
    width: 172,
    height: 172,
    alignSelf: 'center',
    alignItems: 'center',
    justifyContent: 'center',
    borderWidth: 3,
    borderColor: '#76E3BA',
    borderRadius: 86,
  },
  speed: {color: '#FFFFFF', fontSize: 64, fontWeight: '700'},
  overLimit: {color: '#FF626A'},
  unit: {color: '#CAD4DE', fontSize: 18},
});
