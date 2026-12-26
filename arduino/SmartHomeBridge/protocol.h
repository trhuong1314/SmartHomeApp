#pragma once
#include <stdbool.h>
#include <string.h>
#include <stdint.h>

// Chỉ cho qua các lệnh của giao diện, một lệnh trên mỗi tin WebSocket.
static bool allowed(const char *s, size_t n) {
    static const char *const commands[] = {
        "STATUS:GET", "LOCK:OPEN", "LOCK:CLOSE", "ESTOP", "CURTAIN:CAL",
        "CURTAIN:SETCLOSED", "CURTAIN:SETOPEN", "CURTAIN:JOGUP",
        "CURTAIN:JOGDOWN", "CURTAIN:OPEN", "CURTAIN:CLOSE",
        "CURTAIN:STOP", "CURTAIN:AUTO", "CURTAIN:MANUAL"
    };
    for (size_t i=0; i<sizeof commands/sizeof *commands; i++)
        if (strlen(commands[i])==n && !memcmp(s,commands[i],n)) return true;
    return false;
}

typedef struct {char data[128]; size_t n; bool discard;} line_t;
// Bỏ cả dòng hỏng đến LF để phần đuôi không trở thành bản tin mới.
static bool feed(line_t *l, uint8_t b) {
    if (b=='\n') {
        l->data[l->n]=0;
        bool ok=!l->discard && (!strncmp(l->data,"STATUS:",7) ||
            !strncmp(l->data,"ACK:",4) || !strncmp(l->data,"NACK:",5) ||
            !strncmp(l->data,"EVENT:",6));
        l->n=0;
        l->discard=false;
        return ok;
    }
    if (b<32 || b>126 || l->n>=sizeof l->data-1) l->discard=true;
    if (!l->discard) l->data[l->n++]=(char)b;
    return false;
}
