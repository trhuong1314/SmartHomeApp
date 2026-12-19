import {afterEach, beforeEach, expect, jest, test} from '@jest/globals';
import bridge from '../src/services/WifiService';
import parser from '../src/services/ProtocolParser';

class Socket {
  static OPEN = 1;
  static current: Socket;
  readyState = 1;
  send = jest.fn();
  close = jest.fn();
  onopen = jest.fn();
  onclose = jest.fn();
  onmessage = jest.fn();
  constructor(public url: string, protocols: string[], public options: object) {
    Socket.current = this;
  }
}
const original = global.WebSocket;
beforeEach(() => {
  jest.useFakeTimers();
  Object.assign(global, {WebSocket: Socket});
});
afterEach(() => {
  bridge.disconnect();
  bridge.onData();
  Object.assign(global, {WebSocket: original});
  jest.useRealTimers();
});
test('Khung điều khiển không phát lại sau mất kết nối', () => {
  const receive = jest.fn<(line: string) => void>();
  bridge.onData(receive);
  bridge.connect();
  const a = Socket.current;
  expect(a.url).toBe('ws://192.168.4.1/ws');
  expect(a.options).toEqual({headers:{'X-SmartHome':'uart-v1'}});
  a.onopen();
  expect(a.send).toHaveBeenCalledWith('STATUS:GET');
  expect(bridge.send('CURTAIN:OPEN')).toBe(true);
  expect(bridge.send('ESTOP\nESTOP')).toBe(false);
  a.onmessage({data:'PONG'});
  expect(receive).not.toHaveBeenCalled();
  a.onclose();
  jest.advanceTimersByTime(1000);
  const b = Socket.current;
  b.onopen();
  a.onmessage({data:'ACK:CURTAIN:OPEN'});
  expect(receive).not.toHaveBeenCalled();
  expect(b.send.mock.calls).toEqual([['STATUS:GET']]);
  b.onmessage({data:'EVENT:GAS:ALERT'});
  expect(parser.parse(receive.mock.calls[0][0])).toMatchObject({event:'GAS_ALERT'});
  jest.advanceTimersByTime(8000);
  expect(b.close).toHaveBeenCalled();
  bridge.disconnect();
  jest.advanceTimersByTime(30000);
  expect(Socket.current).toBe(b);
});
