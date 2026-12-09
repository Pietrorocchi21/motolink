module.exports = {
  preset: 'react-native',
  setupFilesAfterEnv: ['./jest.setup.js'],
  transformIgnorePatterns: [
    'node_modules/(?!(@react-native(-community)?|react-native|@react-navigation|react-native-safe-area-context|react-native-screens)/)',
  ],
};
