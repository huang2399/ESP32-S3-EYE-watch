#include <stdio.h>
#include <math.h>
#include <string.h>
#include <time.h>
#include "bsp/esp-bsp.h"
#include "lvgl.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "Clock";

// ===================== 绝对固定的坐标参数，100%%精准 =====================
// 屏幕全局参数
#define SCREEN_W    320
#define SCREEN_H    240
#define SCREEN_CX   160
#define SCREEN_CY   120

// 表盘参数（200x200圆形，居中在屏幕）
#define CLOCK_SIZE  200
#define CLOCK_R     (CLOCK_SIZE / 2)
// 表盘内部的中心坐标（相对于表盘自己的左上角）
#define CLOCK_CX    (CLOCK_SIZE / 2)
#define CLOCK_CY    (CLOCK_SIZE / 2)

// 手表指针参数（真实手表比例）
#define HOUR_W      6
#define HOUR_H      50
#define MINUTE_W    4
#define MINUTE_H    75
#define SECOND_W    2
#define SECOND_H    85

// 颜色参数
#define BG_COLOR        lv_color_hex(0x000000)
#define CLOCK_BG_COLOR  lv_color_hex(0x101020)
#define HAND_COLOR      lv_color_hex(0xFFFFFF)
#define SECOND_COLOR    lv_color_hex(0x00FFFF)
#define TEXT_COLOR      lv_color_hex(0xFFFFFF)
#define DOT_COLOR       lv_color_hex(0xFFD700)

// ===================== 全局UI对象 =====================
static lv_obj_t *clock_face;
static lv_obj_t *hour_hand;
static lv_obj_t *minute_hand;
static lv_obj_t *second_hand;
static lv_obj_t *center_dot;
static lv_obj_t *date_label;
static lv_obj_t *time_label;
static lv_timer_t *clock_timer;

// 流体模式参数
static bool fluid_mode = false;
static lv_obj_t *fluid_canvas = NULL;
static uint8_t *fluid_buf = NULL;
#define MAX_PARTICLES 64
typedef struct {
    float x, y;
    float vx, vy;
    uint8_t size;
    lv_color_t color;
} particle_t;
static particle_t particles[MAX_PARTICLES];
static int particle_count = 0;
static float gravity_x = 0.0f;
static float gravity_y = 1.0f;
static lv_obj_t *clock_container = NULL;

// ===================== 流体逻辑（完全保留原有功能）=====================
static void init_particles(void) {
    particle_count = MAX_PARTICLES;
    for (int i = 0; i < MAX_PARTICLES; i++) {
        particles[i].x = (float)(rand() % SCREEN_W);
        particles[i].y = (float)(rand() % SCREEN_H);
        particles[i].vx = 0;
        particles[i].vy = 0;
        particles[i].size = (uint8_t)(2 + (rand() % 3));
        particles[i].color = SECOND_COLOR;
    }
}

static void update_particles(void) {
    for (int i = 0; i < particle_count; i++) {
        particles[i].vx += gravity_x * 0.2f;
        particles[i].vy += gravity_y * 0.2f;
        particles[i].x += particles[i].vx;
        particles[i].y += particles[i].vy;

        if (particles[i].x < 0) { particles[i].x = 0; particles[i].vx *= -0.7f; }
        if (particles[i].x > SCREEN_W) { particles[i].x = SCREEN_W; particles[i].vx *= -0.7f; }
        if (particles[i].y < 0) { particles[i].y = 0; particles[i].vy *= -0.7f; }
        if (particles[i].y > SCREEN_H) { particles[i].y = SCREEN_H; particles[i].vy *= -0.7f; }
    }
}

static void draw_particles(void) {
    if (!fluid_canvas || !fluid_mode) return;
    lv_canvas_fill_bg(fluid_canvas, lv_color_hex(0x0a0a12), LV_OPA_COVER);
    for (int i = 0; i < particle_count; i++) {
        int px = (int)particles[i].x;
        int py = (int)particles[i].y;
        lv_canvas_set_px(fluid_canvas, px, py, particles[i].color, LV_OPA_COVER);
    }
}

static void fluid_timer_cb(lv_timer_t *timer) {
    (void)timer;
    if (fluid_mode) {
        update_particles();
        draw_particles();
    }
}

// ===================== 核心：100%%中心对齐的表盘&指针创建 =====================
static void create_clock_ui(void) {
    // 1. 全屏背景容器
    clock_container = lv_obj_create(lv_screen_active());
    lv_obj_set_size(clock_container, SCREEN_W, SCREEN_H);
    lv_obj_align(clock_container, LV_ALIGN_CENTER, 0, 0);
    lv_obj_clear_flag(clock_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(clock_container, BG_COLOR, 0);
    lv_obj_set_style_bg_opa(clock_container, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(clock_container, 0, 0);
    lv_obj_set_style_pad_all(clock_container, 0, 0); // 清除所有内边距

    // 2. 表盘圆形容器（核心！彻底清除默认样式，坐标100%%准确）
    clock_face = lv_obj_create(clock_container);
    lv_obj_set_size(clock_face, CLOCK_SIZE, CLOCK_SIZE);
    lv_obj_align(clock_face, LV_ALIGN_CENTER, 0, 0); // 居中在屏幕中心
    // 彻底清除所有默认样式，确保内部坐标无偏移
    lv_obj_set_style_bg_color(clock_face, CLOCK_BG_COLOR, 0);
    lv_obj_set_style_border_color(clock_face, TEXT_COLOR, 0);
    lv_obj_set_style_border_width(clock_face, 2, 0);
    lv_obj_set_style_radius(clock_face, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(clock_face, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(clock_face, 0, 0); // 关键！清除所有内边距
    lv_obj_set_style_outline_width(clock_face, 0, 0);
    lv_obj_set_style_shadow_width(clock_face, 0, 0);

    // 3. 12个时刻数字（全局屏幕坐标，居中对齐）
    for (int i = 0; i < 12; i++) {
        float angle = (i * 30.0f - 90.0f) * M_PI / 180.0f;
        int x = SCREEN_CX + (int)(85 * cosf(angle));
        int y = SCREEN_CY + (int)(85 * sinf(angle));
        lv_obj_t *label = lv_label_create(clock_container);
        lv_label_set_text_fmt(label, "%d", i == 0 ? 12 : i);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(label, TEXT_COLOR, 0);
        lv_obj_align(label, LV_ALIGN_CENTER, x - SCREEN_CX, y - SCREEN_CY);
    }

    // 4. 分钟刻度线
    for (int i = 0; i < 60; i++) {
        float angle = (i * 6.0f - 90.0f) * M_PI / 180.0f;
        int len = (i % 5 == 0) ? 10 : 5;
        int x1 = SCREEN_CX + (int)((100 - len) * cosf(angle));
        int y1 = SCREEN_CY + (int)((100 - len) * sinf(angle));
        int x2 = SCREEN_CX + (int)(100 * cosf(angle));
        int y2 = SCREEN_CY + (int)(100 * sinf(angle));
        
        lv_obj_t *line = lv_line_create(clock_container);
        lv_point_precise_t points[] = {{x1 - SCREEN_CX, y1 - SCREEN_CY}, {x2 - SCREEN_CX, y2 - SCREEN_CY}};
        lv_line_set_points(line, points, 2);
        lv_obj_set_style_line_width(line, (i % 5 == 0) ? 2 : 1, 0);
        lv_obj_set_style_line_color(line, TEXT_COLOR, 0);
    }

    // ===================== 核心！指针100%%中心对齐 =====================
    // 1. 时针：白色短粗，根部完全在表盘中心
    hour_hand = lv_obj_create(clock_face);
    lv_obj_set_size(hour_hand, HOUR_W, HOUR_H);
    // 关键！位置精准：指针底部刚好在表盘中心(CLOCK_CX, CLOCK_CY)
    lv_obj_set_pos(hour_hand, 
        CLOCK_CX - (HOUR_W / 2), 
        CLOCK_CY - HOUR_H
    );
    // 清除所有默认样式
    lv_obj_set_style_bg_color(hour_hand, HAND_COLOR, 0);
    lv_obj_set_style_radius(hour_hand, 3, 0);
    lv_obj_set_style_border_width(hour_hand, 0, 0);
    lv_obj_set_style_pad_all(hour_hand, 0, 0);
    // 关键！旋转锚点：指针自己的底部中心（相对于指针自身的坐标）
    lv_obj_set_style_transform_pivot_x(hour_hand, HOUR_W / 2, 0);
    lv_obj_set_style_transform_pivot_y(hour_hand, HOUR_H, 0);
    lv_obj_move_foreground(hour_hand);

    // 2. 分针：白色细长
    minute_hand = lv_obj_create(clock_face);
    lv_obj_set_size(minute_hand, MINUTE_W, MINUTE_H);
    lv_obj_set_pos(minute_hand, 
        CLOCK_CX - (MINUTE_W / 2), 
        CLOCK_CY - MINUTE_H
    );
    lv_obj_set_style_bg_color(minute_hand, HAND_COLOR, 0);
    lv_obj_set_style_radius(minute_hand, 2, 0);
    lv_obj_set_style_border_width(minute_hand, 0, 0);
    lv_obj_set_style_pad_all(minute_hand, 0, 0);
    lv_obj_set_style_transform_pivot_x(minute_hand, MINUTE_W / 2, 0);
    lv_obj_set_style_transform_pivot_y(minute_hand, MINUTE_H, 0);
    lv_obj_move_foreground(minute_hand);

    // 3. 秒针：青色极细
    second_hand = lv_obj_create(clock_face);
    lv_obj_set_size(second_hand, SECOND_W, SECOND_H);
    lv_obj_set_pos(second_hand, 
        CLOCK_CX - (SECOND_W / 2), 
        CLOCK_CY - SECOND_H
    );
    lv_obj_set_style_bg_color(second_hand, SECOND_COLOR, 0);
    lv_obj_set_style_radius(second_hand, 1, 0);
    lv_obj_set_style_border_width(second_hand, 0, 0);
    lv_obj_set_style_pad_all(second_hand, 0, 0);
    lv_obj_set_style_transform_pivot_x(second_hand, SECOND_W / 2, 0);
    lv_obj_set_style_transform_pivot_y(second_hand, SECOND_H, 0);
    lv_obj_move_foreground(second_hand);

    // 4. 中心金色圆点：完全在表盘中心，最顶层，盖住指针根部
    center_dot = lv_obj_create(clock_face);
    lv_obj_set_size(center_dot, 8, 8);
    lv_obj_set_pos(center_dot, 
        CLOCK_CX - 4, 
        CLOCK_CY - 4
    );
    lv_obj_set_style_bg_color(center_dot, DOT_COLOR, 0);
    lv_obj_set_style_radius(center_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(center_dot, 0, 0);
    lv_obj_set_style_pad_all(center_dot, 0, 0);
    lv_obj_move_foreground(center_dot); // 强制最顶层

    // 5. 时间日期标签
    date_label = lv_label_create(clock_container);
    lv_obj_align(date_label, LV_ALIGN_TOP_MID, 0, 20);
    lv_obj_set_style_text_font(date_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(date_label, TEXT_COLOR, 0);

    time_label = lv_label_create(clock_container);
    lv_obj_align(time_label, LV_ALIGN_BOTTOM_MID, 0, -20);
    lv_obj_set_style_text_font(time_label, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(time_label, TEXT_COLOR, 0);
}

// ===================== 指针更新逻辑 =====================
static void update_clock(lv_timer_t *timer) {
    (void)timer;
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);

    // 兜底时间，正常走时
    static uint32_t tick = 0;
    tick++;
    if (tm->tm_year < 70) {
        tm->tm_year = 126;
        tm->tm_mon = 3;
        tm->tm_mday = 20;
        tm->tm_hour = 12;
        tm->tm_min = (tick / 60) % 60;
        tm->tm_sec = tick % 60;
    }

    uint8_t hour = tm->tm_hour;
    uint8_t minute = tm->tm_min;
    uint8_t second = tm->tm_sec;

    // 真实手表角度计算
    int hour_angle = (hour % 12) * 30 + minute * 0.5f;
    int minute_angle = minute * 6;
    int second_angle = second * 6;

    // 旋转指针（单位0.1度，乘以10）
    lv_obj_set_style_transform_angle(hour_hand, hour_angle * 10, 0);
    lv_obj_set_style_transform_angle(minute_hand, minute_angle * 10, 0);
    lv_obj_set_style_transform_angle(second_hand, second_angle * 10, 0);

    // 更新时间日期
    lv_label_set_text_fmt(time_label, "%02d:%02d:%02d", hour, minute, second);
    lv_label_set_text_fmt(date_label, "%04d-%02d-%02d", tm->tm_year + 1900, tm->tm_mon + 1, tm->tm_mday);
}

// ===================== 模式切换 =====================
static void switch_mode(void) {
    fluid_mode = !fluid_mode;
    if (fluid_mode) {
        lv_obj_add_flag(clock_container, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(fluid_canvas, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(clock_container, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(fluid_canvas, LV_OBJ_FLAG_HIDDEN);
    }
}

static void button_event_cb(lv_event_t *e) {
    if (lv_event_get_code(e) == LV_EVENT_CLICKED) {
        switch_mode();
    }
}

static void init_buttons(void) {
    lv_obj_t *btn = lv_btn_create(lv_screen_active());
    lv_obj_set_size(btn, 60, 30);
    lv_obj_align(btn, LV_ALIGN_TOP_LEFT, 10, 10);
    lv_obj_add_event_cb(btn, button_event_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x3399FF), 0);
    
    lv_obj_t *label = lv_label_create(btn);
    lv_label_set_text(label, "MODE");
    lv_obj_set_style_text_color(label, lv_color_white(), 0);
    lv_obj_center(label);
    lv_obj_move_foreground(btn);
}

// ===================== 主函数 =====================
void app_main(void) {
    ESP_LOGI(TAG, "ESP32-S3-EYE Clock - 100%% Center Fixed");
    
    // LVGL显示配置
    #define LVGL_BUF_HEIGHT 20
    #define LVGL_BUF_SIZE (SCREEN_W * LVGL_BUF_HEIGHT * 2)
    
    bsp_display_cfg_t disp_cfg = { 
        .lvgl_port_cfg = ESP_LVGL_PORT_INIT_CONFIG(),
        .buffer_size = LVGL_BUF_SIZE,
        .double_buffer = false,
        .flags = { .buff_dma = true }
    };
    
    bsp_display_start_with_config(&disp_cfg);
    bsp_display_backlight_on();

    // 流体画布初始化
    fluid_canvas = lv_canvas_create(lv_screen_active());
    lv_obj_set_size(fluid_canvas, SCREEN_W, SCREEN_H);
    lv_obj_align(fluid_canvas, LV_ALIGN_CENTER, 0, 0);
    fluid_buf = malloc(SCREEN_W * SCREEN_H * 2);
    if (fluid_buf) {
        lv_canvas_set_buffer(fluid_canvas, fluid_buf, SCREEN_W, SCREEN_H, LV_COLOR_FORMAT_RGB565);
    }
    lv_obj_add_flag(fluid_canvas, LV_OBJ_FLAG_HIDDEN);

    // 创建UI
    create_clock_ui();
    init_buttons();
    init_particles();

    // 创建定时器
    clock_timer = lv_timer_create(update_clock, 1000, NULL);
    lv_timer_create(fluid_timer_cb, 33, NULL);

    ESP_LOGI(TAG, "System Started! Perfect Center Alignment!");
}