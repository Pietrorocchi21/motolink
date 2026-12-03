// The read-only catalog does not use Bluetooth. Enable native linking when pairing is implemented.
module.exports = {
  dependencies: {
    'react-native-ble-plx': {platforms: {android: null, ios: null}},
  },
};
