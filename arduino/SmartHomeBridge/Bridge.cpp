#include <Arduino.h>
#include <esp_http_server.h>  // Có sẵn trong gói board Arduino-ESP32.
#include <unistd.h>
#include <atomic>
#include "Bridge.h"

namespace {
httpd_handle_t server = nullptr;
int client = -1;  // Chỉ task HTTP truy cập.
uint32_t lastCommand = 0;
std::atomic<uint32_t> session{0};
uint32_t nextSession = 0;

// Trả slot cho loop sau khi HTTP gửi xong. Không chuyển phản hồi cũ sang phiên mới.
struct Packet {
  uint32_t owner;
  char text[128];
};
Packet slots[8];
QueueHandle_t availableSlots;

void onClose(httpd_handle_t, int fd) {
  if (fd == client) {
    session.store(0);
    client = -1;
    Serial.println("WebSocket disconnected");
  }
  close(fd);
}

void forwardLine(void *arg) {
  Packet *pkt = static_cast<Packet *>(arg);
  if (client >= 0 && session.load() == pkt->owner &&
      httpd_ws_get_fd_info(server, client) == HTTPD_WS_CLIENT_WEBSOCKET) {
    httpd_ws_frame_t frame = {};
    frame.type = HTTPD_WS_TYPE_TEXT;
    frame.payload = reinterpret_cast<uint8_t *>(pkt->text);
    frame.len = strlen(pkt->text);
    if (httpd_ws_send_frame_async(server, client, &frame) != ESP_OK) {
      httpd_sess_trigger_close(server, client);
      session.store(0);
      client = -1;
    }
  }
  xQueueSend(availableSlots, &pkt, 0);
}

esp_err_t reply(httpd_req_t *req, const char *text) {
  httpd_ws_frame_t frame = {};
  frame.type = HTTPD_WS_TYPE_TEXT;
  frame.payload = (uint8_t *)text;
  frame.len = strlen(text);
  return httpd_ws_send_frame(req, &frame);
}

esp_err_t handleSocket(httpd_req_t *req) {
  int fd = httpd_req_to_sockfd(req);
  if (req->method == HTTP_GET) {
    char marker[16];
    // Mã nhận diện mà WifiService.ts gửi khi mở WebSocket.
    if (httpd_req_get_hdr_value_str(req, "X-SmartHome", marker, sizeof marker) != ESP_OK ||
        strcmp(marker, "uart-v1") != 0) return ESP_FAIL;
    if (client >= 0 && client != fd) httpd_sess_trigger_close(server, client);
    client = fd;
    if (++nextSession == 0) ++nextSession;
    session.store(nextSession);
    Serial.println("WebSocket connected");
    return ESP_OK;
  }
  if (fd != client) return ESP_FAIL;
  char cmd[26] = {};
  httpd_ws_frame_t frame = {};
  frame.payload = reinterpret_cast<uint8_t *>(cmd);
  if (httpd_ws_recv_frame(req, &frame, 24) != ESP_OK ||
      frame.type != HTTPD_WS_TYPE_TEXT || !frame.final) return ESP_FAIL;
  size_t n = frame.len;
  if (n == 4 && !memcmp(cmd, "PING", 4)) return reply(req, "PONG");
  if (!allowed(cmd, n)) return reply(req, "NACK:FRAME:INVALID:ERR05");

  // Cho phép dừng ngay cả khi người dùng vừa nhấn nút khác.
  bool stop = !strcmp(cmd, "ESTOP") || !strcmp(cmd, "CURTAIN:STOP");
  uint32_t now = millis();
  if (!stop && lastCommand && now - lastCommand < 50) {
    char busy[48];
    snprintf(busy, sizeof busy, "NACK:%s:BUSY", cmd);
    return reply(req, busy);
  }
  lastCommand = now;
  cmd[n++] = '\n';
  // Chỉ STM32 được phát ACK sau khi xử lý lệnh.
  return Serial2.write(reinterpret_cast<uint8_t *>(cmd), n) == n ? ESP_OK : ESP_FAIL;
}
}  // namespace

bool startBridge() {
  availableSlots = xQueueCreate(8, sizeof(Packet *));
  if (!availableSlots) return false;
  for (auto &slot : slots) {
    Packet *ptr = &slot;
    xQueueSend(availableSlots, &ptr, 0);
  }
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.close_fn = onClose;
  config.lru_purge_enable = true;
  config.send_wait_timeout = 2;
  config.recv_wait_timeout = 2;
  if (httpd_start(&server, &config) != ESP_OK) return false;
  httpd_uri_t uri = {};
  uri.uri = "/ws";
  uri.method = HTTP_GET;
  uri.handler = handleSocket;
  uri.is_websocket = true;
  return httpd_register_uri_handler(server, &uri) == ESP_OK;
}

bool publishLine(const char *line) {
  uint32_t owner = session.load();
  if (!owner) return true;  // Không lưu bản tin lúc điện thoại chưa kết nối.
  Packet *pkt;
  if (!xQueueReceive(availableSlots, &pkt, 0)) return false;
  pkt->owner = owner;
  strlcpy(pkt->text, line, sizeof pkt->text);
  if (httpd_queue_work(server, forwardLine, pkt) == ESP_OK) return true;
  xQueueSend(availableSlots, &pkt, 0);
  return false;
}
