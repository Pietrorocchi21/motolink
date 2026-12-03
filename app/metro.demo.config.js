const path = require('node:path');
const {mergeConfig} = require('@react-native/metro-config');
const config = require('./metro.config');

module.exports = mergeConfig(config, {
  watchFolders: [path.resolve(__dirname, '../api')],
  resolver: {nodeModulesPaths: [path.resolve(__dirname, 'node_modules')]},
});
