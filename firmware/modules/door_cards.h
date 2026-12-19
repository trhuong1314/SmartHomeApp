#pragma once
#include "rc522.h"

/* Thêm UID đã đối chiếu trong debugger RC522 vào đây. Mặc định không cấp quyền.
 * Mỗi dòng có dạng {độ dài, {dãy byte UID}}. Dòng {0, {0}} là mốc kết thúc.
 * UID là mã nhận dạng có thể sao chép. Chỉ dùng cho mô hình đồ án.
 */
static const rc522_uid_t door_cards[] = {
    {0, {0}},
};
