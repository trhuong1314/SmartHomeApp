/* Kiểm tra logic thật, không dùng thời gian của PC. */
#include <assert.h>
#include <stdio.h>
#include "limit_input.h"

static void expect(limit_input_t *ctx, bool raw, uint32_t ms, limit_state_t state)
{
    assert(limit_input_update(ctx, raw, ms) == state);
    assert(limit_input_blocks_down(ctx, raw, ms) == (state != LIMIT_RELEASED));
}

int main(void)
{
    limit_input_t ctx = {0};
    assert(!limit_input_init(NULL, false, 0U));
    expect(NULL, false, 0U, LIMIT_INVALID);
    expect(&ctx, false, 0U, LIMIT_INVALID);

    /* Boot hở, mốc 19/20 ms, đọc thô ngay trước khi cập nhật lọc. */
    assert(limit_input_init(&ctx, false, 0U));
    assert(limit_input_blocks_down(&ctx, false, 0U));
    expect(&ctx, false, 10U, LIMIT_UNKNOWN);
    expect(&ctx, false, 19U, LIMIT_UNKNOWN);
    expect(&ctx, false, 20U, LIMIT_RELEASED);
    assert(limit_input_blocks_down(&ctx, true, 21U));
    assert(!limit_input_blocks_down(&ctx, false, 30U));
    assert(limit_input_blocks_down(&ctx, false, 31U));

    /* Đứt lịch 11 ms không được giữ quyền đi xuống. */
    expect(&ctx, false, 31U, LIMIT_UNKNOWN);
    expect(&ctx, false, 41U, LIMIT_UNKNOWN);
    expect(&ctx, false, 51U, LIMIT_RELEASED);
    expect(&ctx, true, 52U, LIMIT_UNKNOWN);
    expect(&ctx, false, 53U, LIMIT_UNKNOWN);
    expect(&ctx, true, 54U, LIMIT_UNKNOWN);
    expect(&ctx, true, 64U, LIMIT_UNKNOWN);
    expect(&ctx, true, 74U, LIMIT_ACTIVE);
    expect(&ctx, true, 74U, LIMIT_ACTIVE);
    expect(&ctx, true, 85U, LIMIT_UNKNOWN);

    /* Boot chạm đáy cũng phải lọc. Dội lúc nhả kéo dài thời gian chặn. */
    assert(limit_input_init(&ctx, true, 0U));
    assert(ctx.state == LIMIT_UNKNOWN);
    expect(&ctx, true, 10U, LIMIT_UNKNOWN);
    expect(&ctx, true, 20U, LIMIT_ACTIVE);
    expect(&ctx, false, 25U, LIMIT_UNKNOWN);
    expect(&ctx, true, 30U, LIMIT_UNKNOWN);
    expect(&ctx, false, 35U, LIMIT_UNKNOWN);
    expect(&ctx, false, 45U, LIMIT_UNKNOWN);
    expect(&ctx, false, 55U, LIMIT_RELEASED);

    assert(limit_input_init(&ctx, true, UINT32_MAX - 10U));
    expect(&ctx, true, UINT32_MAX, LIMIT_UNKNOWN);
    expect(&ctx, true, 8U, LIMIT_UNKNOWN);
    expect(&ctx, true, 9U, LIMIT_ACTIVE);
    return 0;
}
