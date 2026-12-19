// Giữ mã Bluetooth cũ trong repo để đối chiếu, bỏ module native khỏi APK.
module.exports = {
  dependencies: {
    'react-native-bluetooth-classic': {platforms: {android: null}},
  },
};
