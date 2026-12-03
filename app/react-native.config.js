// The catalog uses HTTP only. The installed BLE 2.x Android library targets an
// older Android Gradle Plugin and has no namespace for AGP 8.
module.exports = {
  dependencies: {
    'react-native-ble-plx': {platforms: {android: null}},
  },
};
