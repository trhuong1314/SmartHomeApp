import React, {useState, useEffect} from 'react';
import {
  View,
  Text,
  StyleSheet,
  ScrollView,
  TouchableOpacity,
  SafeAreaView,
  Alert,
  Linking,
} from 'react-native';
import Card from '../components/Card';
import StatusPanel from '../components/StatusPanel';
import {COLORS} from '../styles/colors';
import WifiService, {Link} from '../services/WifiService';
import ProtocolParser, {StatusData} from '../services/ProtocolParser';
import HistoryScreen from './HistoryScreen';
import HistoryService from '../services/HistoryService';

const DashboardScreen = () => {
  // Dữ liệu thật từ MCU
  const [status, setStatus] = useState<StatusData>({});
  const [link, setLink] = useState<Link>('off');
  const online = link === 'online';
  const [feedback, setFeedback] = useState('');
  const pending = React.useRef<{cmd: string; timer: ReturnType<typeof setTimeout>}>();
  const clearPending = () => {
    clearTimeout(pending.current?.timer);
    pending.current = undefined;
  };
  const [showHistory, setShowHistory] = useState(false);

  // Lắng nghe dữ liệu từ MCU
  useEffect(() => {
    let expiry: ReturnType<typeof setTimeout> | undefined;
    WifiService.onData(
      (raw: string) => {
        console.log('[Dashboard] Nhận:', raw);

        // Tách nhiều message nếu có (do MCU có thể gửi liền nhau)
        const messages = raw.split('\n').filter(m => m.trim());

        messages.forEach(msg => {
          const parsed = ProtocolParser.parse(msg);
          console.log('[Dashboard] Parsed:', parsed);

          if (parsed.type === 'STATUS') {
            if (!parsed.data.mode || !parsed.data.state || !parsed.data.alarm) {
              return;
            }
            setStatus({...parsed.data, time: new Date().toLocaleTimeString('vi-VN')});
            clearTimeout(expiry);
            expiry = setTimeout(() => setStatus({}), 3500);
          } else if (parsed.type === 'ACK') {
            if (pending.current?.cmd === parsed.command) {
              clearPending();
              setFeedback('STM32 đã nhận ' + parsed.command);
            }
            HistoryService.add('INFO', 'ACK ' + parsed.command);
          } else if (parsed.type === 'NACK') {
            if (pending.current?.cmd === parsed.command) {
              clearPending();
              setFeedback('Từ chối ' + parsed.command);
            }
            const errorMsg = ProtocolParser.getErrorMessage(parsed.error);
            Alert.alert('Lỗi', errorMsg);
            HistoryService.add(
              'INFO',
              `Lệnh thất bại: ${parsed.command} - ${errorMsg}`,
            );
          } else if (parsed.type === 'EVENT') {
            if (parsed.event === 'GAS_ALERT') {
              Alert.alert(
                'CẢNH BÁO GAS',
                'MQ-2 vượt ngưỡng cảnh báo của mô hình.',
              );
              HistoryService.add('GAS_ALERT', 'MQ-2 vượt ngưỡng cảnh báo');
            } else if (parsed.event === 'LOCKOUT') {
              HistoryService.add(
                'LOCKOUT',
                'Bàn phím bị khóa tạm do nhập sai nhiều lần',
              );
            }
          }
        });
      },
      next => {
        setLink(next);
        if (next !== 'online') {
          clearTimeout(expiry);
          clearPending();
          setStatus({});
          setFeedback('');
        }
      },
    );
    return () => {
      clearTimeout(expiry);
      clearPending();
      WifiService.onData();
      WifiService.disconnect();
    };
  }, []);

  const sendCommand = (cmd: string) => {
    const stop = cmd === 'ESTOP' || cmd === 'CURTAIN:STOP';
    if (!online) {
      Alert.alert('Chưa nối ESP32', 'Chọn Wi-Fi SmartHome-STM32 rồi kết nối.');
      return;
    }
    if (!stop && cmd !== 'STATUS:GET' && !status.state) {
      Alert.alert('Chưa nhận trạng thái STM32', 'Kiểm tra UART và GND chung.');
      return;
    }
    if (!stop && pending.current) return;
    if (!WifiService.send(cmd)) {
      Alert.alert('Không gửi được lệnh', 'Kiểm tra kết nối Wi-Fi.');
      return;
    }
    if (cmd === 'STATUS:GET') return;
    clearPending();
    setFeedback('Chờ phản hồi ' + cmd);
    pending.current = {cmd, timer: setTimeout(() => {
      pending.current = undefined;
      setFeedback('Chưa xác nhận ' + cmd + '. Kiểm tra thiết bị.');
    }, 2500)};
    HistoryService.add('COMMAND', 'Đã gửi ' + cmd);
  };

  const linkText = online
    ? status.state ? '● STM32 đang gửi dữ liệu' : '● Đã nối ESP32 · Chờ UART'
    : link === 'retry' ? 'Đang thử kết nối lại'
    : link === 'connecting' ? 'Đang nối ESP32…' : 'Chưa kết nối';

  const displayTemp =
    status.temperature == null ? '--' : `${status.temperature}°C`;
  const displayHum = status.humidity == null ? '--' : `${status.humidity}%`;
  const displayLight = status.light == null ? '--' : `${status.light} lux`;
  const displayGas = status.raw == null ? '--' : `${status.raw} ADC`;
  const displayTime = status.time || '--:--:--';
  const isLocked = status.lock === 'ON';
  const isFanOn = status.fan === 'ON';
  const curtainLabels: Record<string, string> = {
    DISABLED: 'Chưa hiệu chỉnh',
    UNSET: 'Chưa đặt mốc',
    JOGGING: 'Đang nhích',
    PAUSED: 'Đã dừng giữa hành trình',
    CLOSED: 'Đã đóng',
    OPENING: 'Đang mở',
    OPENED: 'Đã mở',
    CLOSING: 'Đang đóng',
    FAULT: 'Lỗi hành trình',
  };
  const position =
    status.curtain == null ? '' : ` · Ước tính ${status.curtain}%`;

  const canMove = ['OPENED', 'CLOSED', 'PAUSED'].includes(status.state || '');
  const confirmPosition = (closed: boolean) => {
    Alert.alert(
      closed ? 'Xác nhận vị trí đóng hết?' : 'Xác nhận vị trí mở hết?',
      'Chỉ xác nhận khi rèm đã dừng đúng vị trí bạn quan sát. Thao tác này chỉ đặt mốc, không quay động cơ.',
      [
        {text: 'Hủy', style: 'cancel'},
        {
          text: 'Đặt mốc',
          onPress: () =>
            sendCommand(closed ? 'CURTAIN:SETCLOSED' : 'CURTAIN:SETOPEN'),
        },
      ],
    );
  };

  if (showHistory) {
    return <HistoryScreen onBack={() => setShowHistory(false)} />;
  }

  return (
    <SafeAreaView style={styles.container}>
      <ScrollView contentContainerStyle={styles.scrollContent}>
        <View style={styles.header}>
          <View>
            <Text style={styles.headerTitle}>SMART HOME</Text>
            <Text
              style={[
                styles.headerSubtitle,
                {color: online && status.state ? COLORS.success : COLORS.danger},
              ]}>
              {linkText}
            </Text>
          </View>
          <TouchableOpacity
            style={styles.historyBtn}
            onPress={() => setShowHistory(true)}>
            <Text style={styles.historyBtnText}>Lịch sử</Text>
          </TouchableOpacity>
        </View>

        <Text style={styles.guide}>
          Chọn mạng SmartHome-STM32 và giữ kết nối khi Android báo không có Internet.
        </Text>
        <View style={styles.testRow}>
          <TouchableOpacity style={[styles.testBtn, {backgroundColor: COLORS.info}]}
            onPress={() => link === 'off' ? WifiService.connect() : WifiService.disconnect()}>
            <Text style={styles.testBtnText}>
              {link === 'off' ? 'KẾT NỐI ESP32' : online ? 'NGẮT KẾT NỐI' : 'HỦY KẾT NỐI'}
            </Text>
          </TouchableOpacity>
          <TouchableOpacity style={[styles.testBtn, {backgroundColor: COLORS.primary}]}
            onPress={() => Linking.sendIntent('android.settings.WIFI_SETTINGS')
              .catch(() => Alert.alert('Hãy mở Wi-Fi trong Cài đặt Android'))}>
            <Text style={styles.testBtnText}>MỞ WI-FI</Text>
          </TouchableOpacity>
          <TouchableOpacity style={[styles.testBtn, {backgroundColor: COLORS.warning}]}
            onPress={() => sendCommand('STATUS:GET')}>
            <Text style={styles.testBtnText}>CẬP NHẬT</Text>
          </TouchableOpacity>
        </View>
        {!!feedback && <Text style={styles.guide}>{feedback}</Text>}

        <StatusPanel
          temperature={displayTemp}
          humidity={displayHum}
          light={displayLight}
          gas={displayGas}
          time={displayTime}
        />

        {/* Khóa cửa */}
        <Card
          title="Khóa cửa"
          icon="🔒"
          status={
            isLocked
              ? 'Đã khóa'
              : status.lock === 'OFF'
              ? 'Đã mở'
              : 'Chưa rõ trạng thái'
          }
          statusColor={isLocked ? COLORS.success : COLORS.warning}>
          <View style={styles.btnRow}>
            <TouchableOpacity
              style={[styles.btn, styles.btnPrimary]}
              onPress={() => sendCommand('LOCK:OPEN')}>
              <Text style={styles.btnText}>Mở cửa</Text>
            </TouchableOpacity>
            <TouchableOpacity
              style={[styles.btn, styles.btnDanger]}
              onPress={() => sendCommand('LOCK:CLOSE')}>
              <Text style={styles.btnText}>Đóng cửa</Text>
            </TouchableOpacity>
          </View>
        </Card>

        {/* Quạt */}
        <Card
          title="Quạt hút khí gas"
          icon="🌀"
          status={
            status.fan ? (isFanOn ? 'Đang bật' : 'Đang tắt') : 'Chưa có dữ liệu'
          }
          statusColor={isFanOn ? COLORS.warning : COLORS.textSecondary}
        />

        {/* Rèm */}
        <Card
          title="Rèm cửa"
          icon="🪟"
          status={`${
            curtainLabels[status.state || ''] || 'Chưa có dữ liệu'
          }${position}${status.mode === 'AUTO' ? ' · Tự động' : ''}`}
          statusColor={COLORS.info}>
          {status.state === 'UNSET' && (
            <>
              <Text style={styles.guide}>
                Quan sát rèm khi nhích từng đoạn. Dừng trước khi chạm giới hạn
                cơ khí rồi chọn đúng mốc bên dưới.
              </Text>
              <View style={styles.btnRow}>
                <TouchableOpacity
                  style={[styles.btn, styles.btnPrimary]}
                  onPress={() => sendCommand('CURTAIN:JOGUP')}>
                  <Text style={styles.btnText}>Nhích lên</Text>
                </TouchableOpacity>
                <TouchableOpacity
                  style={[styles.btn, styles.btnPrimary]}
                  onPress={() => sendCommand('CURTAIN:JOGDOWN')}>
                  <Text style={styles.btnText}>Nhích xuống</Text>
                </TouchableOpacity>
              </View>
              <View style={styles.btnRow}>
                <TouchableOpacity
                  style={[styles.btn, styles.btnSuccess]}
                  onPress={() => confirmPosition(true)}>
                  <Text style={styles.btnText}>Đã đóng hết</Text>
                </TouchableOpacity>
                <TouchableOpacity
                  style={[styles.btn, styles.btnSuccess]}
                  onPress={() => confirmPosition(false)}>
                  <Text style={styles.btnText}>Đã mở hết</Text>
                </TouchableOpacity>
              </View>
            </>
          )}
          <View style={styles.btnRow}>
            {canMove && (
              <>
                <TouchableOpacity
                  style={[styles.btn, styles.btnPrimary]}
                  onPress={() => sendCommand('CURTAIN:OPEN')}>
                  <Text style={styles.btnText}>Mở</Text>
                </TouchableOpacity>
                <TouchableOpacity
                  style={[styles.btn, styles.btnPrimary]}
                  onPress={() => sendCommand('CURTAIN:CLOSE')}>
                  <Text style={styles.btnText}>Đóng</Text>
                </TouchableOpacity>
                <TouchableOpacity
                  style={[styles.btn, styles.btnPrimary]}
                  onPress={() =>
                    sendCommand(
                      status.mode === 'AUTO'
                        ? 'CURTAIN:MANUAL'
                        : 'CURTAIN:AUTO',
                    )
                  }>
                  <Text style={styles.btnText}>
                    {status.mode === 'AUTO'
                      ? 'Chuyển thủ công'
                      : 'Chuyển tự động'}
                  </Text>
                </TouchableOpacity>
              </>
            )}
            <TouchableOpacity
              style={[styles.btn, styles.btnDanger]}
              onPress={() => sendCommand('CURTAIN:STOP')}>
              <Text style={styles.btnText}>Dừng</Text>
            </TouchableOpacity>
            {(canMove || status.state === 'FAULT') && (
              <TouchableOpacity
                style={[styles.btn, styles.btnWarning]}
                onPress={() => sendCommand('CURTAIN:CAL')}>
                <Text style={styles.btnText}>Đặt lại mốc</Text>
              </TouchableOpacity>
            )}
          </View>
        </Card>

        <Card
          title="Cảm biến gas MQ-2"
          icon="🔥"
          status={
            status.alarm === 'ON'
              ? 'Đang cảnh báo'
              : status.raw == null
              ? 'Chưa có mẫu hợp lệ'
              : displayGas
          }
          statusColor={
            status.alarm === 'ON' ? COLORS.danger : COLORS.textSecondary
          }
        />

        {/* Emergency Stop */}
        <TouchableOpacity
          style={styles.estopBtn}
          onPress={() => sendCommand('ESTOP')}>
          <Text style={styles.estopText}>DỪNG RÈM VÀ HỦY CHẾ ĐỘ TỰ ĐỘNG</Text>
        </TouchableOpacity>

        <View style={styles.spacer} />
      </ScrollView>
    </SafeAreaView>
  );
};

const styles = StyleSheet.create({
  spacer: {height: 30},
  container: {flex: 1, backgroundColor: COLORS.background},
  scrollContent: {padding: 16},
  header: {
    flexDirection: 'row',
    justifyContent: 'space-between',
    alignItems: 'center',
    marginBottom: 16,
  },
  headerTitle: {fontSize: 24, fontWeight: 'bold', color: COLORS.primary},
  headerSubtitle: {fontSize: 14, marginTop: 4},
  historyBtn: {
    backgroundColor: COLORS.primaryLight,
    paddingHorizontal: 16,
    paddingVertical: 8,
    borderRadius: 8,
  },
  historyBtnText: {color: COLORS.textLight, fontWeight: 'bold'},
  testRow: {flexDirection: 'row', gap: 8, marginBottom: 16},
  testBtn: {
    flex: 1,
    paddingVertical: 12,
    borderRadius: 8,
    alignItems: 'center',
  },
  testBtnText: {color: COLORS.textLight, fontWeight: 'bold', fontSize: 12},
  guide: {
    fontSize: 14,
    lineHeight: 20,
    color: COLORS.textSecondary,
    marginBottom: 12,
  },
  btnRow: {flexDirection: 'row', flexWrap: 'wrap', gap: 8},
  btn: {
    paddingVertical: 10,
    paddingHorizontal: 16,
    borderRadius: 8,
    minWidth: 80,
    alignItems: 'center',
    marginRight: 8,
    marginBottom: 8,
  },
  btnSuccess: {backgroundColor: COLORS.success},
  btnDanger: {backgroundColor: COLORS.danger},
  btnPrimary: {backgroundColor: COLORS.primary},
  btnWarning: {backgroundColor: COLORS.warning},
  btnText: {color: COLORS.textLight, fontWeight: 'bold'},
  estopBtn: {
    backgroundColor: COLORS.danger,
    paddingVertical: 16,
    borderRadius: 12,
    alignItems: 'center',
    marginTop: 8,
    borderWidth: 2,
    borderColor: '#B71C1C',
  },
  estopText: {color: COLORS.textLight, fontSize: 16, fontWeight: 'bold'},
});

export default DashboardScreen;
