// Một WebSocket cho cả hai chiều. Không phát lại lệnh khi nối lại.
export type Link = 'off' | 'connecting' | 'retry' | 'online';
const URL_WS = 'ws://192.168.4.1/ws';

class WifiService {
  private socket?: WebSocket;
  private timer?: ReturnType<typeof setTimeout>;
  private heartbeat?: ReturnType<typeof setInterval>;
  private delay = 1000;
  private lastRx = 0;
  private active = false;
  private receive?: (line: string) => void;
  private change?: (state: Link) => void;

  onData(receive?: (line: string) => void, change?: (state: Link) => void) {
    this.receive = receive;
    this.change = change;
  }

  private clear() {
    clearTimeout(this.timer);
    clearInterval(this.heartbeat);
    const old = this.socket;
    this.socket = undefined;
    old?.close();
  }

  disconnect() {
    this.active = false;
    this.clear();
    this.change?.('off');
  }

  connect() {
    if (this.active) return;
    this.active = true;
    this.delay = 1000;
    this.open();
  }

  private retry() {
    this.clear();
    if (!this.active) return;
    this.change?.('retry');
    this.timer = setTimeout(() => this.open(), this.delay);
    this.delay = Math.min(10000, this.delay * 2);
  }

  private open() {
    this.change?.('connecting');
    let ws: WebSocket;
    try {
      ws = new WebSocket(URL_WS, [], {headers: {'X-SmartHome': 'uart-v1'}});
    } catch {
      this.retry();
      return;
    }
    this.socket = ws;
    this.timer = setTimeout(() => this.retry(), 6000);
    ws.onerror = ws.onclose = () => {
      if (this.socket === ws) this.retry();
    };
    ws.onopen = () => {
      if (this.socket !== ws) return;
      clearTimeout(this.timer);
      this.lastRx = Date.now();
      this.change?.('online');
      this.heartbeat = setInterval(() => {
        if (Date.now() - this.lastRx > 6500) this.retry();
        else this.send('PING');
      }, 2000);
      this.send('STATUS:GET');
    };
    ws.onmessage = event => {
      if (ws !== this.socket || typeof event.data !== 'string') return;
      this.delay = 1000;
      this.lastRx = Date.now();
      if (event.data !== 'PONG') this.receive?.(event.data);
    };
  }

  send(command: string): boolean {
    if (this.socket?.readyState !== WebSocket.OPEN ||
        !/^[A-Z:]{1,24}$/.test(command)) return false;
    try {
      this.socket.send(command);
      return true;
    } catch {
      this.retry();
      return false;
    }
  }
}
export default new WifiService();
