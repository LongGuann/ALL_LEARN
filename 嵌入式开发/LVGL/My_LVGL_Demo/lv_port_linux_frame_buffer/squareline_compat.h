#ifndef SQUARELINE_COMPAT_H
#define SQUARELINE_COMPAT_H

#include "lvgl/lvgl.h"

/* SquareLine 8.3 导出接口在 LVGL 8.2 中不存在。
 * 用 8.2 的步长接口设置编辑位：0 为个位，1 为十位，以此类推。
 * 兼容代码保留在 ui/ 外，避免重新导出时被覆盖。 */
#if LVGL_VERSION_MAJOR == 8 && LVGL_VERSION_MINOR == 2 && LV_USE_SPINBOX
static inline void lv_spinbox_set_cursor_pos(lv_obj_t * obj, uint8_t pos)
{
    LV_ASSERT_OBJ(obj, &lv_spinbox_class);
    const lv_spinbox_t * spinbox = (const lv_spinbox_t *)obj;
    if(spinbox->digit_count == 0) return;
    if(pos >= spinbox->digit_count) pos = spinbox->digit_count - 1;

    uint32_t step = 1;
    for(uint8_t digit = 0; digit < pos; ++digit) step *= 10U;
    lv_spinbox_set_step(obj, step);
}
#endif

#endif
