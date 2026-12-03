/**
 * @file    view_games.c
 * @brief   游戏中心视图与内置小游戏核心逻辑实现
 * @details 包含游戏大厅、2048、贪吃蛇及单机/TCP 联机五子棋界面与逻辑，支持战绩持久化与主题热切换。
 */

#include "view_games.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "log.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_theme.h"

/**
 * @brief 本地持久化战绩记录结构（按二进制直接落盘至 logs/game_scores.dat）
 */
typedef struct {
    int best_2048;   /* best_2048: 2048 历史最高分 */
    int best_snake;  /* best_snake: 贪吃蛇历史最高分 */
    int gomoku_wins; /* gomoku_wins: 五子棋累计胜场数（含单机与联机） */
} game_scores_t;

/* 模块全局战绩与外部回调 */
static game_scores_t          g_scores = {0, 0, 0}; /* g_scores: 当前内存中的游戏历史战绩缓存 */
static view_games_callbacks_t g_cbs;                /* g_cbs: 游戏中心向主框架派发事件的回调表 */

/* 游戏中心主视图与子页面容器句柄 */
static lv_obj_t *g_root        = NULL; /* g_root: 游戏中心根节点容器 */
static lv_obj_t *g_lobby_pane  = NULL; /* g_lobby_pane: 游戏大厅选择面板 */
static lv_obj_t *g_2048_pane   = NULL; /* g_2048_pane: 2048 游戏子面板 */
static lv_obj_t *g_snake_pane  = NULL; /* g_snake_pane: 贪吃蛇游戏子面板 */
static lv_obj_t *g_gomoku_pane = NULL; /* g_gomoku_pane: 五子棋游戏子面板 */
static lv_obj_t *g_active_pane = NULL;

/* 游戏大厅各卡片副标题标签（用于同步刷新历史战绩） */
static lv_obj_t *g_lbl_best_2048   = NULL; /* g_lbl_best_2048: 大厅 2048 卡片最高分文本标签 */
static lv_obj_t *g_lbl_best_snake  = NULL; /* g_lbl_best_snake: 大厅贪吃蛇卡片最高分文本标签 */
static lv_obj_t *g_lbl_best_gomoku = NULL; /* g_lbl_best_gomoku: 大厅五子棋卡片胜场文本标签 */

/* 顶层全局联机邀战横幅状态（挂载于 lv_layer_top，支持跨页面响应对战邀请） */
static lv_obj_t *g_invite_banner   = NULL; /* g_invite_banner: 顶层浮动邀战提示横幅容器 */
static lv_obj_t *g_invite_lbl      = NULL; /* g_invite_lbl: 横幅内显示邀请者昵称的文本标签 */
static char      g_inviter_acc[32] = {0};  /* g_inviter_acc: 最近一次邀战发起方的用户账号 */
static char      g_inviter_nick[32]= {0};  /* g_inviter_nick: 最近一次邀战发起方的显示昵称 */

/* 主题换肤动态控件登记表 */
#define GAME_THEME_BTN_MAX 32                            /* GAME_THEME_BTN_MAX: 需随主题同步换色的主按钮容量上限 */
static lv_obj_t *g_theme_btns[GAME_THEME_BTN_MAX];       /* g_theme_btns: 已注册的主题强调色按钮句柄数组 */
static int       g_theme_btn_cnt = 0;                    /* g_theme_btn_cnt: 当前已登记的主题按钮数量 */
static lv_obj_t *g_lobby_icons[3] = { NULL, NULL, NULL };/* g_lobby_icons: 大厅三张游戏卡片的矢量徽章容器句柄数组 */

/**
 * @brief  从本地磁盘加载历史游戏战绩到内存缓存 g_scores
 */
static void load_scores(void)
{
    int fd = open("logs/game_scores.dat", O_RDONLY);
    if (fd >= 0) {
        ssize_t n = read(fd, &g_scores, sizeof(g_scores));
        (void)n;
        close(fd);
    }
}

/**
 * @brief  将当前内存战绩写入本地文件，并同步更新游戏大厅卡片显示文本
 */
static void save_scores(void)
{
    mkdir("logs", 0755);
    int fd = open("logs/game_scores.dat", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        ssize_t n = write(fd, &g_scores, sizeof(g_scores));
        (void)n;
        close(fd);
    }
    if (g_lbl_best_2048)   lv_label_set_text_fmt(g_lbl_best_2048, "最高分：%d", g_scores.best_2048);
    if (g_lbl_best_snake)  lv_label_set_text_fmt(g_lbl_best_snake, "最高分：%d", g_scores.best_snake);
    if (g_lbl_best_gomoku) lv_label_set_text_fmt(g_lbl_best_gomoku, "胜场：%d", g_scores.gomoku_wins);
}

/* =========================================================================
 * 子游戏 1：2048（4x4 矩阵合并逻辑、触控方向键及最高分持久化）
 * ========================================================================= */
static int       g_2048_grid[4][4];       /* g_2048_grid: 4x4 棋盘数值矩阵，0 表示空格，非 0 为 2 的幂次方块值 */
static int       g_2048_score = 0;        /* g_2048_score: 当前局 2048 累计得分 */
static lv_obj_t *g_2048_cells[4][4];      /* g_2048_cells: 4x4 棋盘对应的 LVGL 方块控件矩阵 */
static lv_obj_t *g_2048_score_lbl = NULL; /* g_2048_score_lbl: 顶部当前得分与历史最高分显示标签 */

/**
 * @brief  在 2048 棋盘的所有空格中随机选取一格生成新方块（90% 概率为 2，10% 概率为 4）
 */
static void g2048_spawn(void)
{
    int empty[16][2], cnt = 0; /* empty: 空格坐标列表 [行, 列]；cnt: 当前空格总数 */
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 4; c++)
            if (g_2048_grid[r][c] == 0) { empty[cnt][0] = r; empty[cnt][1] = c; cnt++; }
    if (cnt == 0) return;
    int pick = rand() % cnt;   /* pick: 随机命中的空格下标 */
    g_2048_grid[empty[pick][0]][empty[pick][1]] = (rand() % 10 == 0) ? 4 : 2;
}

/**
 * @brief  将 g_2048_grid 数据矩阵同步渲染至 LVGL 棋盘控件，并检查刷新历史最高分
 */
static void g2048_render(void)
{
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            int v = g_2048_grid[r][c];
            lv_obj_t *cell = g_2048_cells[r][c];
            lv_obj_t *lbl  = lv_obj_get_child(cell, 0);
            if (v == 0) {
                lv_label_set_text(lbl, "");
                lv_obj_set_style_bg_color(cell, lv_color_hex(UI_COLOR_SURFACE), 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(UI_COLOR_INK), 0);
            } else {
                lv_label_set_text_fmt(lbl, "%d", v);
                /* 按方块数值递增加深背景灰度，>= 64 使用当前主题主色突出高阶方块 */
                uint32_t bg = 0xE5E7EB;       /* bg: 方块背景色值 */
                uint32_t fg = UI_COLOR_INK;   /* fg: 方块文字前景色值 */
                if (v == 4)       { bg = 0xD1D5DB; }
                else if (v == 8)  { bg = 0x9CA3AF; fg = UI_COLOR_WHITE; }
                else if (v == 16) { bg = 0x4B5563; fg = UI_COLOR_WHITE; }
                else if (v == 32) { bg = 0x374151; fg = UI_COLOR_WHITE; }
                else if (v >= 64) { bg = ui_theme_current()->primary; fg = UI_COLOR_WHITE; }
                lv_obj_set_style_bg_color(cell, lv_color_hex(bg), 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(fg), 0);
            }
        }
    }
    if (g_2048_score > g_scores.best_2048) {
        g_scores.best_2048 = g_2048_score;
        save_scores();
    }
    if (g_2048_score_lbl) {
        lv_label_set_text_fmt(g_2048_score_lbl, "当前得分：%d    历史最高：%d",
                              g_2048_score, g_scores.best_2048);
    }
}

/**
 * @brief  重置 2048 棋盘状态、清零本局得分并生成两个初始方块
 */
static void g2048_reset(void)
{
    memset(g_2048_grid, 0, sizeof(g_2048_grid));
    g_2048_score = 0;
    g2048_spawn();
    g2048_spawn();
    g2048_render();
}

/**
 * @brief  对单行/单列 4 格执行向下标 0 方向的紧凑滑动与相邻等值合并
 * @param  line  长度为 4 的一维数组，原地更新合并后的结果
 * @return 若该行发生移动或合并返回 true，完全无变化返回 false
 */
static bool g2048_slide_line(int line[4])
{
    int orig[4];       /* orig: 滑动前快照，用于判定本行是否产生有效位移 */
    memcpy(orig, line, sizeof(orig));
    int tmp[4] = {0}, idx = 0; /* tmp: 去零紧凑后的临时行缓存；idx: 写入游标 */
    for (int i = 0; i < 4; i++) if (line[i]) tmp[idx++] = line[i];
    for (int i = 0; i < 3; i++) {
        if (tmp[i] && tmp[i] == tmp[i + 1]) {
            tmp[i] *= 2;
            g_2048_score += tmp[i];
            tmp[i + 1] = 0;
            i++;
        }
    }
    memset(line, 0, 4 * sizeof(int));
    idx = 0;
    for (int i = 0; i < 4; i++) if (tmp[i]) line[idx++] = tmp[i];
    return memcmp(orig, line, sizeof(orig)) != 0;
}

/**
 * @brief  按指定方向对整个 4x4 棋盘执行一次滑动合并操作
 * @param  dir  移动方向编码（0=左，1=右，2=上，3=下）
 */
static void g2048_move(int dir)
{
    bool moved = false; /* moved: 标记本次操作是否至少有一行/列发生位移或合并 */
    for (int i = 0; i < 4; i++) {
        int line[4];    /* line: 按目标方向抽取的一维操作行 */
        for (int j = 0; j < 4; j++) {
            if (dir == 0)      line[j] = g_2048_grid[i][j];
            else if (dir == 1) line[j] = g_2048_grid[i][3 - j];
            else if (dir == 2) line[j] = g_2048_grid[j][i];
            else               line[j] = g_2048_grid[3 - j][i];
        }
        if (g2048_slide_line(line)) {
            moved = true;
            for (int j = 0; j < 4; j++) {
                if (dir == 0)      g_2048_grid[i][j]     = line[j];
                else if (dir == 1) g_2048_grid[i][3 - j] = line[j];
                else if (dir == 2) g_2048_grid[j][i]     = line[j];
                else               g_2048_grid[3 - j][i] = line[j];
            }
        }
    }
    if (moved) {
        g2048_spawn();
        g2048_render();
    }
}

/**
 * @brief  2048 方向按键点击回调
 * @param  e  LVGL 事件对象，user_data 携带方向编码（0=左，1=右，2=上，3=下）
 */
static void on_2048_dir(lv_event_t *e) { g2048_move((int)(intptr_t)lv_event_get_user_data(e)); }

/**
 * @brief  2048 重开按钮点击回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_2048_rst(lv_event_t *e) { (void)e; g2048_reset(); }

/* =========================================================================
 * 子游戏 2：贪吃蛇（14x10 网格、LVGL 定时器驱动及触控方向控制）
 * ========================================================================= */
#define SNAKE_W 14                                  /* SNAKE_W: 贪吃蛇网格列数（X 轴范围 0..13） */
#define SNAKE_H 10                                  /* SNAKE_H: 贪吃蛇网格行数（Y 轴范围 0..9） */
static lv_obj_t   *g_snake_cells[SNAKE_H][SNAKE_W]; /* g_snake_cells: 10x14 网格对应的 LVGL 像素块句柄矩阵 */
static lv_obj_t   *g_snake_score_lbl = NULL;        /* g_snake_score_lbl: 顶部得分、最高分与运行状态标签 */
static lv_timer_t *g_snake_tmr       = NULL;        /* g_snake_tmr: 贪吃蛇步进定时器（周期 220ms） */
static int         g_snake_x[SNAKE_W * SNAKE_H];    /* g_snake_x: 蛇身各节 X 坐标队列，下标 0 为蛇头 */
static int         g_snake_y[SNAKE_W * SNAKE_H];    /* g_snake_y: 蛇身各节 Y 坐标队列，下标 0 为蛇头 */
static int         g_snake_len  = 3;                /* g_snake_len: 当前蛇身有效节数 */
static int         g_snake_dx   = 1, g_snake_dy = 0;/* g_snake_dx/g_snake_dy: 当前前进方向单位步长向量（-1/0/1） */
static int         g_food_x     = 8, g_food_y   = 5;/* g_food_x/g_food_y: 当前食物所在网格坐标 */
static int         g_snake_score = 0;               /* g_snake_score: 本局贪吃蛇得分（每吃 1 个食物 +10） */
static bool        g_snake_alive = false;           /* g_snake_alive: 蛇体存活状态标志，撞墙或撞自身后置 false */

/**
 * @brief  在未与蛇身重叠的随机网格位置生成新食物坐标
 */
static void snake_spawn_food(void)
{
    for (int tries = 0; tries < 200; tries++) {
        int fx = rand() % SNAKE_W; /* fx: 候选食物 X 坐标 */
        int fy = rand() % SNAKE_H; /* fy: 候选食物 Y 坐标 */
        bool clash = false;        /* clash: 候选坐标是否与现有蛇身重叠 */
        for (int i = 0; i < g_snake_len; i++) {
            if (g_snake_x[i] == fx && g_snake_y[i] == fy) { clash = true; break; }
        }
        if (!clash) { g_food_x = fx; g_food_y = fy; return; }
    }
}

/**
 * @brief  重绘贪吃蛇网格背景、食物及蛇头/蛇身颜色，并同步最高分与顶部状态文本
 */
static void snake_render(void)
{
    for (int y = 0; y < SNAKE_H; y++) {
        for (int x = 0; x < SNAKE_W; x++) {
            lv_obj_set_style_bg_color(g_snake_cells[y][x], lv_color_hex(UI_COLOR_SURFACE), 0);
        }
    }
    lv_obj_set_style_bg_color(g_snake_cells[g_food_y][g_food_x], lv_color_hex(UI_COLOR_RED), 0);
    for (int i = g_snake_len - 1; i >= 0; i--) {
        uint32_t col = (i == 0) ? ui_theme_current()->primary : 0x475569;
        lv_obj_set_style_bg_color(g_snake_cells[g_snake_y[i]][g_snake_x[i]], lv_color_hex(col), 0);
    }
    if (g_snake_score > g_scores.best_snake) {
        g_scores.best_snake = g_snake_score;
        save_scores();
    }
    if (g_snake_score_lbl) {
        lv_label_set_text_fmt(g_snake_score_lbl, "得分：%d   最高：%d   %s",
                              g_snake_score, g_scores.best_snake,
                              g_snake_alive ? "进行中" : "已结束（点重开）");
    }
}

/**
 * @brief  贪吃蛇步进定时器回调，负责推进蛇头、碰撞检测、进食生长与画面重绘
 * @param  tmr  触发回调的 LVGL 定时器句柄（未使用）
 */
static void snake_tick_cb(lv_timer_t *tmr)
{
    (void)tmr;
    if (!g_snake_alive) return;

    int nx = g_snake_x[0] + g_snake_dx; /* nx: 下一帧蛇头目标 X 坐标 */
    int ny = g_snake_y[0] + g_snake_dy; /* ny: 下一帧蛇头目标 Y 坐标 */

    if (nx < 0 || nx >= SNAKE_W || ny < 0 || ny >= SNAKE_H) {
        g_snake_alive = false;
        snake_render();
        return;
    }
    for (int i = 0; i < g_snake_len - 1; i++) {
        if (g_snake_x[i] == nx && g_snake_y[i] == ny) {
            g_snake_alive = false;
            snake_render();
            return;
        }
    }

    bool eat = (nx == g_food_x && ny == g_food_y); /* eat: 本步是否命中食物坐标 */
    if (eat && g_snake_len < SNAKE_W * SNAKE_H - 1) {
        g_snake_len++;
        g_snake_score += 10;
    }
    /* 从蛇尾向蛇头依次顺移坐标队列，最后将新蛇头写入下标 0 */
    for (int i = g_snake_len - 1; i > 0; i--) {
        g_snake_x[i] = g_snake_x[i - 1];
        g_snake_y[i] = g_snake_y[i - 1];
    }
    g_snake_x[0] = nx;
    g_snake_y[0] = ny;
    if (eat) snake_spawn_food();
    snake_render();
}

/**
 * @brief  重置贪吃蛇初始位置、长度与方向，并创建或恢复步进定时器
 */
static void snake_reset(void)
{
    g_snake_len   = 3;
    g_snake_x[0]  = 5; g_snake_y[0] = 5;
    g_snake_x[1]  = 4; g_snake_y[1] = 5;
    g_snake_x[2]  = 3; g_snake_y[2] = 5;
    g_snake_dx    = 1; g_snake_dy = 0;
    g_snake_score = 0;
    g_snake_alive = true;
    snake_spawn_food();
    snake_render();
    if (!g_snake_tmr) {
        g_snake_tmr = lv_timer_create(snake_tick_cb, 220, NULL);
    } else {
        lv_timer_resume(g_snake_tmr);
    }
}

/**
 * @brief  贪吃蛇方向键点击回调，禁止 180 度直接掉头以防瞬时自撞
 * @param  e  LVGL 事件对象，user_data 携带方向编码（0=左，1=右，2=上，3=下）
 */
static void on_snake_dir(lv_event_t *e)
{
    int dir = (int)(intptr_t)lv_event_get_user_data(e);
    if (dir == 0 && g_snake_dx != 1)  { g_snake_dx = -1; g_snake_dy = 0; }
    if (dir == 1 && g_snake_dx != -1) { g_snake_dx =  1; g_snake_dy = 0; }
    if (dir == 2 && g_snake_dy != 1)  { g_snake_dx =  0; g_snake_dy = -1; }
    if (dir == 3 && g_snake_dy != -1) { g_snake_dx =  0; g_snake_dy =  1; }
}

/**
 * @brief  贪吃蛇重开按钮点击回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_snake_rst(lv_event_t *e) { (void)e; snake_reset(); }

/* =========================================================================
 * 子游戏 3：五子棋（11x11 棋盘，支持单机启发式 AI 与 TCP 联机双人对战）
 * ========================================================================= */
#define GMK_N 11                               /* GMK_N: 五子棋棋盘边长（11x11 交叉格） */
static uint8_t   g_gmk_board[GMK_N][GMK_N];    /* g_gmk_board: 棋盘状态矩阵（0=空位，1=黑棋，2=白棋） */
static lv_obj_t *g_gmk_cells[GMK_N][GMK_N];    /* g_gmk_cells: 棋盘各格对应的 LVGL 容器控件矩阵 */
static lv_obj_t *g_gmk_status_lbl = NULL;      /* g_gmk_status_lbl: 顶部对局状态与回合提示标签 */
static bool      g_gmk_online     = false;     /* g_gmk_online: 对局模式标志（true=联机双人，false=单机人机） */
static bool      g_gmk_waiting    = false;     /* g_gmk_waiting: 联机邀战等待应答标志（true 时禁止落子） */
static bool      g_gmk_finished   = false;     /* g_gmk_finished: 当前对局是否已决出胜负 */
static uint8_t   g_gmk_my_stone   = 1;         /* g_gmk_my_stone: 本方所执棋色（1=黑棋先手，2=白棋后手） */
static uint8_t   g_gmk_turn       = 1;         /* g_gmk_turn: 当前轮次应落子棋色（1=黑，2=白） */
static char      g_gmk_peer_acc[32]  = {0};    /* g_gmk_peer_acc: 联机对手账号（广播邀战时为 "chatroom"） */
static char      g_gmk_peer_nick[32] = {0};    /* g_gmk_peer_nick: 联机对手显示昵称 */

/**
 * @brief  根据当前单机/联机状态更新五子棋顶部状态栏提示文本
 * @param  override_msg  若非 NULL，则直接显示该覆写文本；否则按内部状态机自动生成提示
 */
static void gmk_update_status(const char *override_msg)
{
    if (!g_gmk_status_lbl) return;
    if (override_msg) {
        lv_label_set_text(g_gmk_status_lbl, override_msg);
        return;
    }
    if (!g_gmk_online) {
        lv_label_set_text(g_gmk_status_lbl,
                          g_gmk_finished ? "对局已结束（点击「重开」再来一局）"
                                         : (g_gmk_turn == 1 ? "单机人机 · 请你执黑落子" : "AI 思考中..."));
    } else if (g_gmk_waiting) {
        lv_label_set_text_fmt(g_gmk_status_lbl, "已向 [%s] 发出五子棋邀战，等待对方应战...",
                              g_gmk_peer_nick[0] ? g_gmk_peer_nick : "在线大厅");
    } else if (g_gmk_finished) {
        lv_label_set_text(g_gmk_status_lbl, "联网对局结束（可点「重开」继续对战）");
    } else {
        lv_label_set_text_fmt(g_gmk_status_lbl, "联网对战 [%s] · 你执%s · %s",
                              g_gmk_peer_nick[0] ? g_gmk_peer_nick : g_gmk_peer_acc,
                              g_gmk_my_stone == 1 ? "黑棋" : "白棋",
                              (g_gmk_turn == g_gmk_my_stone) ? "轮到你落子！" : "等待对手落子...");
    }
}

/**
 * @brief  将棋盘单格数据状态同步渲染至对应棋子圆形子控件
 * @param  r  行索引（0..GMK_N-1）
 * @param  c  列索引（0..GMK_N-1）
 */
static void gmk_render_cell(int r, int c)
{
    lv_obj_t *cell = g_gmk_cells[r][c];
    lv_obj_t *dot  = lv_obj_get_child(cell, 0);
    uint8_t s = g_gmk_board[r][c];
    if (s == 0) {
        lv_obj_set_hidden(dot, true);
    } else if (s == 1) {
        lv_obj_set_hidden(dot, false);
        lv_obj_set_style_bg_color(dot, lv_color_hex(UI_COLOR_INK), 0);
        lv_obj_set_style_border_color(dot, lv_color_hex(UI_COLOR_INK), 0);
    } else {
        lv_obj_set_hidden(dot, false);
        lv_obj_set_style_bg_color(dot, lv_color_hex(UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(dot, lv_color_hex(UI_COLOR_INK), 0);
    }
}

/**
 * @brief  清空五子棋棋盘数据、复位胜负与先手轮次，并同步刷新所有格点 UI
 */
static void gmk_clear_board(void)
{
    memset(g_gmk_board, 0, sizeof(g_gmk_board));
    g_gmk_finished = false;
    g_gmk_turn     = 1;
    for (int r = 0; r < GMK_N; r++)
        for (int c = 0; c < GMK_N; c++)
            gmk_render_cell(r, c);
}

/**
 * @brief  判断在指定落子点 (r, c) 处是否形成横/竖/双斜任一方向的五子连珠
 * @param  r  落子行索引
 * @param  c  落子列索引
 * @param  s  待判定的棋色（1=黑，2=白）
 * @return 若任一方向连续同色棋子数 >= 5 返回 true，否则返回 false
 */
static bool gmk_check_win(int r, int c, uint8_t s)
{
    static const int dirs[4][2] = { {0,1}, {1,0}, {1,1}, {1,-1} }; /* dirs: 水平、垂直、主对角、副对角四个扫描方向 */
    for (int d = 0; d < 4; d++) {
        int cnt = 1; /* cnt: 当前方向上包含落子点在内的连续同色棋子计数 */
        for (int k = 1; k < 5; k++) {
            int nr = r + dirs[d][0] * k, nc = c + dirs[d][1] * k;
            if (nr >= 0 && nr < GMK_N && nc >= 0 && nc < GMK_N && g_gmk_board[nr][nc] == s) cnt++;
            else break;
        }
        for (int k = 1; k < 5; k++) {
            int nr = r - dirs[d][0] * k, nc = c - dirs[d][1] * k;
            if (nr >= 0 && nr < GMK_N && nc >= 0 && nc < GMK_N && g_gmk_board[nr][nc] == s) cnt++;
            else break;
        }
        if (cnt >= 5) return true;
    }
    return false;
}

/**
 * @brief  启发式单机五子棋单点估值函数，评估空位 (r, c) 落子棋色 s 后的棋型收益
 * @param  r  候选落子行索引
 * @param  c  候选落子列索引
 * @param  s  待评估棋色（1=黑，2=白）
 * @return 综合四个方向连子长度与活口数量计算出的启发式分值
 */
static int eval_point(int r, int c, uint8_t s)
{
    static const int dirs[4][2] = { {0,1}, {1,0}, {1,1}, {1,-1} }; /* dirs: 四个连珠方向增量 */
    int total = 0; /* total: 四个方向棋型评分总和 */
    for (int d = 0; d < 4; d++) {
        int cnt = 1, open = 0; /* cnt: 连续同色子数；open: 棋链两端的空位活口数（0~2） */
        for (int k = 1; k < 5; k++) {
            int nr = r + dirs[d][0] * k, nc = c + dirs[d][1] * k;
            if (nr >= 0 && nr < GMK_N && nc >= 0 && nc < GMK_N) {
                if (g_gmk_board[nr][nc] == s) cnt++;
                else { if (g_gmk_board[nr][nc] == 0) open++; break; }
            } else break;
        }
        for (int k = 1; k < 5; k++) {
            int nr = r - dirs[d][0] * k, nc = c - dirs[d][1] * k;
            if (nr >= 0 && nr < GMK_N && nc >= 0 && nc < GMK_N) {
                if (g_gmk_board[nr][nc] == s) cnt++;
                else { if (g_gmk_board[nr][nc] == 0) open++; break; }
            } else break;
        }
        if (cnt >= 5) total += 100000;
        else if (cnt == 4 && open == 2) total += 10000;
        else if (cnt == 4 && open == 1) total += 1500;
        else if (cnt == 3 && open == 2) total += 1000;
        else if (cnt == 2 && open == 2) total += 120;
        else total += cnt * 10;
    }
    return total;
}

/**
 * @brief  执行单机模式 AI（执白）决策落子，综合进攻分、1.1x 防守权重与天元偏置选取最优点
 */
static void gmk_ai_move(void)
{
    if (g_gmk_finished) return;
    int best_r = GMK_N / 2, best_c = GMK_N / 2, best_val = -1; /* best_r/best_c: 最优落子坐标；best_val: 对应最高综合评分 */
    for (int r = 0; r < GMK_N; r++) {
        for (int c = 0; c < GMK_N; c++) {
            if (g_gmk_board[r][c] != 0) continue;
            int attack = eval_point(r, c, 2);                                    /* attack: AI 执白进攻评分 */
            int defend = eval_point(r, c, 1);                                    /* defend: 阻断玩家黑棋评分 */
            int center_bonus = 10 - (abs(r - GMK_N / 2) + abs(c - GMK_N / 2));   /* center_bonus: 贴近棋盘中心的曼哈顿距离加权 */
            /* 若 AI 本步可直接成五则赋予最高优先级 200000，否则略偏向防守堵截玩家活三/冲四 */
            int val = (attack >= 100000) ? 200000 : (attack + defend * 11 / 10 + center_bonus);
            if (val > best_val) { best_val = val; best_r = r; best_c = c; }
        }
    }
    g_gmk_board[best_r][best_c] = 2;
    gmk_render_cell(best_r, best_c);
    if (gmk_check_win(best_r, best_c, 2)) {
        g_gmk_finished = true;
        gmk_update_status("AI 执白获胜！点击「重开」再战一局");
        ui_show_toast("AI 获胜，再接再厉！", false);
    } else {
        g_gmk_turn = 1;
        gmk_update_status(NULL);
    }
}

/**
 * @brief  五子棋棋盘格点点击回调，完成合法性校验、本地落子、联机信令上报及单机 AI 应答
 * @param  e  LVGL 事件对象，user_data 携带压缩格点编码 (r * GMK_N + c)
 */
static void on_gmk_cell_clicked(lv_event_t *e)
{
    int code = (int)(intptr_t)lv_event_get_user_data(e); /* code: 一维格点线性编号 */
    int r = code / GMK_N;                                /* r: 解码得到的棋盘行索引 */
    int c = code % GMK_N;                                /* c: 解码得到的棋盘列索引 */

    if (g_gmk_finished || g_gmk_waiting || g_gmk_board[r][c] != 0) return;
    if (g_gmk_turn != g_gmk_my_stone) {
        ui_show_toast("还没轮到你落子哦~", false);
        return;
    }

    g_gmk_board[r][c] = g_gmk_my_stone;
    gmk_render_cell(r, c);

    /* 协议约定 game_x 对应列号 c，game_y 对应行号 r */
    if (g_gmk_online && g_cbs.on_game_send) {
        g_cbs.on_game_send("move", g_gmk_peer_acc, c, r, g_gmk_my_stone);
    }

    if (gmk_check_win(r, c, g_gmk_my_stone)) {
        g_gmk_finished = true;
        g_scores.gomoku_wins++;
        save_scores();
        gmk_update_status("恭喜你五子连珠获胜！");
        ui_show_toast("五子连珠，恭喜获胜！", false);
        return;
    }

    g_gmk_turn = (g_gmk_my_stone == 1) ? 2 : 1;
    gmk_update_status(NULL);

    if (!g_gmk_online) {
        gmk_ai_move();
    }
}

/**
 * @brief  切换游戏中心当前可见子面板，切离贪吃蛇页面时自动暂停其步进定时器
 * @param  pane  目标显示的子面板句柄（大厅、2048、贪吃蛇或五子棋之一）
 */
static void show_sub_pane(lv_obj_t *pane)
{
    lv_obj_t *old_pane = g_active_pane;
    if (pane == old_pane) return;

    if (g_snake_tmr && pane != g_snake_pane) {
        lv_timer_pause(g_snake_tmr);
    }

    lv_obj_t *panes[4] = { g_lobby_pane, g_2048_pane, g_snake_pane, g_gomoku_pane };
    for (int i = 0; i < 4; i++) {
        if (panes[i] && panes[i] != old_pane && panes[i] != pane) {
            ui_anim_cancel(panes[i]);
            lv_obj_set_hidden(panes[i], true);
        }
    }

    g_active_pane = pane;
    /* 进入游戏向右推进 (+48 -> 0)，返回大厅向左滑回 (-48 -> 0) */
    int32_t dx = (pane == g_lobby_pane) ? -48 : 48;
    ui_anim_switch_pane(old_pane, pane, dx, 0, 190);
}

/**
 * @brief  返回游戏大厅按钮点击回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_back_lobby(lv_event_t *e) { (void)e; show_sub_pane(g_lobby_pane); }

/**
 * @brief  大厅「2048」入口按钮点击回调，切换至 2048 子页面并初始化棋盘
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_open_2048(lv_event_t *e)  { (void)e; show_sub_pane(g_2048_pane); g2048_reset(); }

/**
 * @brief  大厅「贪吃蛇」入口按钮点击回调，切换至贪吃蛇子页面并启动对局
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_open_snake(lv_event_t *e) { (void)e; show_sub_pane(g_snake_pane); snake_reset(); }

/**
 * @brief  大厅「五子棋」入口按钮点击回调，以单机人机执黑先手模式进入棋盘页
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_open_gomoku(lv_event_t *e)
{
    (void)e;
    g_gmk_online   = false;
    g_gmk_waiting  = false;
    g_gmk_my_stone = 1;
    gmk_clear_board();
    gmk_update_status(NULL);
    show_sub_pane(g_gomoku_pane);
}

/**
 * @brief  五子棋「重开」按钮点击回调，清空本地棋盘并在联机模式下通知对手同步重开
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_gmk_restart(lv_event_t *e)
{
    (void)e;
    gmk_clear_board();
    gmk_update_status(NULL);
    if (g_gmk_online && g_cbs.on_game_send && g_gmk_peer_acc[0]) {
        g_cbs.on_game_send("restart", g_gmk_peer_acc, -1, -1, 0);
    }
}

/**
 * @brief  五子棋「大厅联网邀战」按钮点击回调，向公共聊天室广播对战邀请
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_gmk_broadcast_invite(lv_event_t *e)
{
    (void)e;
    view_games_start_online_invite("chatroom", "公共大厅");
}

/**
 * @brief  顶层邀战横幅「接受」按钮点击回调，以执白后手身份切入联机五子棋并回复 accept 信令
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_accept_invite(lv_event_t *e)
{
    (void)e;
    if (g_invite_banner) lv_obj_set_hidden(g_invite_banner, true);

    g_gmk_online   = true;
    g_gmk_waiting  = false;
    g_gmk_my_stone = 2; /* 受邀方固定执白后手，发起方执黑先手 */
    snprintf(g_gmk_peer_acc, sizeof(g_gmk_peer_acc), "%s", g_inviter_acc);
    snprintf(g_gmk_peer_nick, sizeof(g_gmk_peer_nick), "%s", g_inviter_nick);

    gmk_clear_board();
    gmk_update_status(NULL);
    show_sub_pane(g_gomoku_pane);

    if (g_cbs.on_switch_to_games_tab) g_cbs.on_switch_to_games_tab();
    if (g_cbs.on_game_send) g_cbs.on_game_send("accept", g_gmk_peer_acc, -1, -1, 2);
    ui_show_toast("已接受五子棋对战！对方执黑先手", false);
}

/**
 * @brief  顶层邀战横幅「忽略」按钮点击回调，隐藏邀战提示条
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_decline_invite(lv_event_t *e)
{
    (void)e;
    if (g_invite_banner) lv_obj_set_hidden(g_invite_banner, true);
}

/**
 * @brief  创建游戏中心通用主题强调色按钮，并登记至主题换肤表以便动态刷新配色
 * @param  parent  父容器 LVGL 对象
 * @param  txt     按钮显示文本
 * @param  w       按钮宽度（像素）
 * @param  h       按钮高度（像素）
 * @param  cb      点击事件回调函数
 * @param  ud      透传给事件回调的用户数据指针
 * @return 创建成功的按钮 LVGL 对象
 */
static lv_obj_t *make_black_btn(lv_obj_t *parent, const char *txt, int w, int h,
                                lv_event_cb_t cb, void *ud)
{
    const ui_theme_preset_t *th = ui_theme_current();
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_bg_color(b, lv_color_hex(th->primary), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font_zh_14(), 0);
    lv_obj_set_style_text_color(l, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(l);
    if (g_theme_btn_cnt < GAME_THEME_BTN_MAX) {
        g_theme_btns[g_theme_btn_cnt++] = b;
    }
    return b;
}

/**
 * @brief  全局主题变更监听器，同步刷新游戏中心按钮、大厅徽章边框、邀战横幅及棋盘强调色
 */
static void apply_games_theme(void)
{
    const ui_theme_preset_t *th = ui_theme_current();
    for (int i = 0; i < g_theme_btn_cnt; i++) {
        if (g_theme_btns[i]) {
            lv_obj_set_style_bg_color(g_theme_btns[i], lv_color_hex(th->primary), 0);
            lv_obj_set_style_bg_color(g_theme_btns[i], lv_color_hex(th->primary_press), LV_STATE_PRESSED);
        }
    }
    for (int i = 0; i < 3; i++) {
        if (g_lobby_icons[i]) {
            lv_obj_set_style_bg_color(g_lobby_icons[i], lv_color_hex(th->soft_bg), 0);
            lv_obj_set_style_border_color(g_lobby_icons[i], lv_color_hex(th->primary), 0);
        }
    }
    if (g_invite_banner) {
        lv_obj_set_style_border_color(g_invite_banner, lv_color_hex(th->primary), 0);
    }
    if (g_2048_cells[0][0]) g2048_render();
    if (g_snake_cells[0][0]) snake_render();
}

/**
 * @brief  使用纯 LVGL 基础几何控件绘制游戏大厅卡片徽章，避免外部图标字体缺字风险
 * @param  icon_box   徽章容器 LVGL 对象（108x108）
 * @param  game_type  游戏类型编号（0=2048，1=贪吃蛇，其余=五子棋）
 */
static void populate_game_badge(lv_obj_t *icon_box, int game_type)
{
    if (game_type == 0) {
        /* 2048 徽章：2x2 渐变灰度数字方块 */
        lv_obj_set_style_pad_all(icon_box, 12, 0);
        lv_obj_set_flex_flow(icon_box, LV_FLEX_FLOW_ROW_WRAP);
        lv_obj_set_flex_align(icon_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(icon_box, 6, 0);
        lv_obj_set_style_pad_column(icon_box, 6, 0);
        static const char *nums[4] = { "2", "0", "4", "8" };                              /* nums: 四格字符标签 */
        static const uint32_t bgs[4] = { 0xE2E8F0, 0xCBD5E1, 0x64748B, 0x0F172A };        /* bgs: 四格阶梯背景色 */
        static const uint32_t fgs[4] = { 0x0F172A, 0x0F172A, 0xFFFFFF, 0xFFFFFF };        /* fgs: 四格对应文字前景色 */
        for (int i = 0; i < 4; i++) {
            lv_obj_t *tile = lv_obj_create(icon_box);
            lv_obj_set_size(tile, 36, 36);
            lv_obj_set_style_bg_color(tile, lv_color_hex(bgs[i]), 0);
            lv_obj_set_style_border_width(tile, 0, 0);
            lv_obj_set_style_radius(tile, 7, 0);
            lv_obj_set_style_pad_all(tile, 0, 0);
            lv_obj_set_scrollable(tile, false);
            lv_obj_t *nl = lv_label_create(tile);
            lv_label_set_text(nl, nums[i]);
            lv_obj_set_style_text_font(nl, font_zh_20(), 0);
            lv_obj_set_style_text_color(nl, lv_color_hex(fgs[i]), 0);
            lv_obj_center(nl);
        }
    } else if (game_type == 1) {
        /* 贪吃蛇徽章：折线圆角蛇身节段与红色圆形食物 */
        static const int segs[5][2] = { {18, 22}, {40, 22}, {62, 22}, {62, 44}, {62, 66} }; /* segs: 5 节蛇身左上角坐标 */
        for (int i = 0; i < 5; i++) {
            lv_obj_t *s = lv_obj_create(icon_box);
            lv_obj_set_size(s, 20, 20);
            lv_obj_set_pos(s, segs[i][0], segs[i][1]);
            lv_obj_set_style_radius(s, i == 0 ? 10 : 6, 0);
            lv_obj_set_style_bg_color(s, lv_color_hex(i == 0 ? 0x0F172A : 0x334155), 0);
            lv_obj_set_style_border_width(s, 0, 0);
            lv_obj_set_scrollable(s, false);
        }
        lv_obj_t *food = lv_obj_create(icon_box);
        lv_obj_set_size(food, 18, 18);
        lv_obj_set_pos(food, 20, 66);
        lv_obj_set_style_radius(food, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(food, lv_color_hex(UI_COLOR_RED), 0);
        lv_obj_set_style_border_width(food, 0, 0);
        lv_obj_set_scrollable(food, false);
    } else {
        /* 五子棋徽章：2x2 对角排布黑白棋子 */
        static const int pos[4][2] = { {20, 20}, {58, 20}, {20, 58}, {58, 58} };          /* pos: 4 枚棋子坐标 */
        static const bool blk[4]   = { true, false, false, true };                        /* blk: 各棋子是否为黑子 */
        for (int i = 0; i < 4; i++) {
            lv_obj_t *st = lv_obj_create(icon_box);
            lv_obj_set_size(st, 28, 28);
            lv_obj_set_pos(st, pos[i][0], pos[i][1]);
            lv_obj_set_style_radius(st, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_color(st, lv_color_hex(blk[i] ? 0x0F172A : 0xFFFFFF), 0);
            lv_obj_set_style_border_color(st, lv_color_hex(0x0F172A), 0);
            lv_obj_set_style_border_width(st, 2, 0);
            lv_obj_set_scrollable(st, false);
        }
    }
}

/**
 * @brief  创建游戏大厅单张入口卡片（含矢量徽章、标题、历史战绩副标题与启动按钮）
 * @param  parent       大厅卡片行容器
 * @param  game_type    游戏类型编号（0=2048，1=贪吃蛇，2=五子棋）
 * @param  title        游戏主标题文本
 * @param  sub          初始战绩副标题文本
 * @param  out_sub_lbl  输出参数，回传副标题标签句柄供后续战绩刷新，可为 NULL
 * @param  cb           「开始游戏」按钮点击回调函数
 * @return 创建成功的卡片 LVGL 容器对象
 */
static lv_obj_t *create_game_card(lv_obj_t *parent, int game_type,
                                  const char *title, const char *sub,
                                  lv_obj_t **out_sub_lbl, lv_event_cb_t cb)
{
    const ui_theme_preset_t *th = ui_theme_current();
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_flex_grow(card, 1);
    lv_obj_set_height(card, 396);
    ui_style_elevated_card(card, 18);
    lv_obj_set_style_pad_all(card, 22, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(card, false);

    /* 矢量几何图案徽章容器 */
    lv_obj_t *icon_box = lv_obj_create(card);
    lv_obj_set_size(icon_box, 108, 108);
    lv_obj_set_style_bg_color(icon_box, lv_color_hex(th->soft_bg), 0);
    lv_obj_set_style_border_color(icon_box, lv_color_hex(th->primary), 0);
    lv_obj_set_style_border_width(icon_box, 2, 0);
    lv_obj_set_style_radius(icon_box, 18, 0);
    lv_obj_set_style_pad_all(icon_box, 0, 0);
    lv_obj_set_scrollable(icon_box, false);
    populate_game_badge(icon_box, game_type);
    if (game_type >= 0 && game_type < 3) g_lobby_icons[game_type] = icon_box;

    lv_obj_t *t = lv_label_create(card);
    lv_label_set_text(t, title);
    lv_obj_set_style_text_font(t, font_zh_20(), 0);
    lv_obj_set_style_text_color(t, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *s = lv_label_create(card);
    lv_label_set_text(s, sub);
    lv_obj_set_style_text_font(s, font_zh_14(), 0);
    lv_obj_set_style_text_color(s, lv_color_hex(UI_COLOR_MUTED), 0);
    if (out_sub_lbl) *out_sub_lbl = s;

    make_black_btn(card, "开始游戏", 180, 44, cb, NULL);
    return card;
}

/**
 * @brief  构建 2048 子页面布局（顶部操作栏、4x4 棋盘区与右侧触控方向键）
 * @param  parent  游戏中心根节点容器
 */
static void build_2048_pane(lv_obj_t *parent)
{
    g_2048_pane = lv_obj_create(parent);
    lv_obj_set_size(g_2048_pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_2048_pane, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_2048_pane, 0, 0);
    lv_obj_set_style_pad_all(g_2048_pane, 18, 0);
    lv_obj_set_flex_flow(g_2048_pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_2048_pane, 14, 0);
    lv_obj_set_scrollable(g_2048_pane, false);
    lv_obj_set_hidden(g_2048_pane, true);

    lv_obj_t *top = lv_obj_create(g_2048_pane);
    lv_obj_set_size(top, LV_PCT(100), 42);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_black_btn(top, "< 返回", 84, 36, on_back_lobby, NULL);
    g_2048_score_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(g_2048_score_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_2048_score_lbl, lv_color_hex(UI_COLOR_INK), 0);
    make_black_btn(top, "重开", 84, 36, on_2048_rst, NULL);

    lv_obj_t *body = lv_obj_create(g_2048_pane);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(body, false);

    /* 4x4 棋盘区（每格 80x80，间距 8px） */
    lv_obj_t *board = lv_obj_create(body);
    lv_obj_set_size(board, 372, 372);
    lv_obj_set_style_bg_color(board, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(board, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_border_width(board, 2, 0);
    lv_obj_set_style_radius(board, 14, 0);
    lv_obj_set_style_pad_all(board, 10, 0);
    lv_obj_set_flex_flow(board, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(board, 8, 0);
    lv_obj_set_style_pad_column(board, 8, 0);
    lv_obj_set_scrollable(board, false);

    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 4; c++) {
            lv_obj_t *cell = lv_obj_create(board);
            lv_obj_set_size(cell, 80, 80);
            lv_obj_set_style_radius(cell, 10, 0);
            lv_obj_set_style_border_width(cell, 0, 0);
            lv_obj_set_scrollable(cell, false);
            lv_obj_t *l = lv_label_create(cell);
            lv_obj_set_style_text_font(l, font_zh_20(), 0);
            lv_obj_center(l);
            g_2048_cells[r][c] = cell;
        }
    }

    /* 右侧十字触控方向键 */
    lv_obj_t *dpad = lv_obj_create(body);
    lv_obj_set_size(dpad, 240, 220);
    lv_obj_set_style_bg_opa(dpad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(dpad, 0, 0);
    lv_obj_set_scrollable(dpad, false);

    lv_obj_t *bu = make_black_btn(dpad, "上", 68, 56, on_2048_dir, (void *)2);
    lv_obj_align(bu, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_t *bd = make_black_btn(dpad, "下", 68, 56, on_2048_dir, (void *)3);
    lv_obj_align(bd, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_t *bl = make_black_btn(dpad, "左", 68, 56, on_2048_dir, (void *)0);
    lv_obj_align(bl, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_t *br = make_black_btn(dpad, "右", 68, 56, on_2048_dir, (void *)1);
    lv_obj_align(br, LV_ALIGN_RIGHT_MID, -6, 0);
}

/**
 * @brief  构建贪吃蛇子页面布局（顶部状态栏、14x10 网格画布与右侧触控方向键）
 * @param  parent  游戏中心根节点容器
 */
static void build_snake_pane(lv_obj_t *parent)
{
    g_snake_pane = lv_obj_create(parent);
    lv_obj_set_size(g_snake_pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_snake_pane, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_snake_pane, 0, 0);
    lv_obj_set_style_pad_all(g_snake_pane, 18, 0);
    lv_obj_set_flex_flow(g_snake_pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_snake_pane, 14, 0);
    lv_obj_set_scrollable(g_snake_pane, false);
    lv_obj_set_hidden(g_snake_pane, true);

    lv_obj_t *top = lv_obj_create(g_snake_pane);
    lv_obj_set_size(top, LV_PCT(100), 42);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_black_btn(top, "< 返回", 84, 36, on_back_lobby, NULL);
    g_snake_score_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(g_snake_score_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_snake_score_lbl, lv_color_hex(UI_COLOR_INK), 0);
    make_black_btn(top, "重开", 84, 36, on_snake_rst, NULL);

    lv_obj_t *body = lv_obj_create(g_snake_pane);
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(body, false);

    /* 14x10 蛇体活动网格区（每格 29x29，行列间距 2px） */
    lv_obj_t *grid = lv_obj_create(body);
    lv_obj_set_size(grid, 464, 336);
    lv_obj_set_style_bg_color(grid, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(grid, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_border_width(grid, 2, 0);
    lv_obj_set_style_radius(grid, 12, 0);
    lv_obj_set_style_pad_all(grid, 8, 0);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(grid, 2, 0);
    lv_obj_set_style_pad_column(grid, 2, 0);
    lv_obj_set_scrollable(grid, false);

    for (int y = 0; y < SNAKE_H; y++) {
        for (int x = 0; x < SNAKE_W; x++) {
            lv_obj_t *c = lv_obj_create(grid);
            lv_obj_set_size(c, 29, 29);
            lv_obj_set_style_radius(c, 5, 0);
            lv_obj_set_style_border_width(c, 0, 0);
            lv_obj_set_style_bg_color(c, lv_color_hex(UI_COLOR_SURFACE), 0);
            lv_obj_set_scrollable(c, false);
            g_snake_cells[y][x] = c;
        }
    }

    lv_obj_t *dpad = lv_obj_create(body);
    lv_obj_set_size(dpad, 240, 220);
    lv_obj_set_style_bg_opa(dpad, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(dpad, 0, 0);
    lv_obj_set_scrollable(dpad, false);

    lv_obj_t *bu = make_black_btn(dpad, "上", 68, 56, on_snake_dir, (void *)2);
    lv_obj_align(bu, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_t *bd = make_black_btn(dpad, "下", 68, 56, on_snake_dir, (void *)3);
    lv_obj_align(bd, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_t *bl = make_black_btn(dpad, "左", 68, 56, on_snake_dir, (void *)0);
    lv_obj_align(bl, LV_ALIGN_LEFT_MID, 6, 0);
    lv_obj_t *br = make_black_btn(dpad, "右", 68, 56, on_snake_dir, (void *)1);
    lv_obj_align(br, LV_ALIGN_RIGHT_MID, -6, 0);
}

/**
 * @brief  构建五子棋子页面布局（顶部操作/状态栏与居中 11x11 触控棋盘）
 * @param  parent  游戏中心根节点容器
 */
static void build_gomoku_pane(lv_obj_t *parent)
{
    g_gomoku_pane = lv_obj_create(parent);
    lv_obj_set_size(g_gomoku_pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_gomoku_pane, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_gomoku_pane, 0, 0);
    lv_obj_set_style_pad_all(g_gomoku_pane, 14, 0);
    lv_obj_set_flex_flow(g_gomoku_pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(g_gomoku_pane, 10, 0);
    lv_obj_set_scrollable(g_gomoku_pane, false);
    lv_obj_set_hidden(g_gomoku_pane, true);

    lv_obj_t *top = lv_obj_create(g_gomoku_pane);
    lv_obj_set_size(top, LV_PCT(100), 40);
    lv_obj_set_style_bg_opa(top, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top, 0, 0);
    lv_obj_set_style_pad_all(top, 0, 0);
    lv_obj_set_flex_flow(top, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    make_black_btn(top, "< 返回", 80, 34, on_back_lobby, NULL);
    g_gmk_status_lbl = lv_label_create(top);
    lv_obj_set_style_text_font(g_gmk_status_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_gmk_status_lbl, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *rbtns = lv_obj_create(top);
    lv_obj_set_size(rbtns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(rbtns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(rbtns, 0, 0);
    lv_obj_set_style_pad_all(rbtns, 0, 0);
    lv_obj_set_flex_flow(rbtns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(rbtns, 8, 0);
    make_black_btn(rbtns, "大厅联网邀战", 112, 34, on_gmk_broadcast_invite, NULL);
    make_black_btn(rbtns, "重开", 64, 34, on_gmk_restart, NULL);

    /* 11x11 居中棋盘容器（每格 38x38，内嵌 28x28 圆形棋子对象） */
    lv_obj_t *wrap = lv_obj_create(g_gomoku_pane);
    lv_obj_set_width(wrap, LV_PCT(100));
    lv_obj_set_flex_grow(wrap, 1);
    lv_obj_set_style_bg_opa(wrap, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(wrap, 0, 0);
    lv_obj_set_style_pad_all(wrap, 0, 0);
    lv_obj_set_flex_flow(wrap, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(wrap, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(wrap, false);

    lv_obj_t *board = lv_obj_create(wrap);
    lv_obj_set_size(board, 434, 434);
    lv_obj_set_style_bg_color(board, lv_color_hex(0xF3F4F6), 0);
    lv_obj_set_style_border_color(board, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_border_width(board, 2, 0);
    lv_obj_set_style_radius(board, 10, 0);
    lv_obj_set_style_pad_all(board, 5, 0);
    lv_obj_set_flex_flow(board, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_row(board, 0, 0);
    lv_obj_set_style_pad_column(board, 0, 0);
    lv_obj_set_scrollable(board, false);

    for (int r = 0; r < GMK_N; r++) {
        for (int c = 0; c < GMK_N; c++) {
            lv_obj_t *cell = lv_obj_create(board);
            lv_obj_set_size(cell, 38, 38);
            lv_obj_set_style_bg_color(cell, lv_color_hex(0xF9FAFB), 0);
            lv_obj_set_style_bg_color(cell, lv_color_hex(0xE5E7EB), LV_STATE_PRESSED);
            lv_obj_set_style_border_color(cell, lv_color_hex(0xD1D5DB), 0);
            lv_obj_set_style_border_width(cell, 1, 0);
            lv_obj_set_style_radius(cell, 0, 0);
            lv_obj_set_style_pad_all(cell, 0, 0);
            lv_obj_set_scrollable(cell, false);
            lv_obj_set_clickable(cell, true);
            lv_obj_add_event_cb(cell, on_gmk_cell_clicked, LV_EVENT_CLICKED,
                                (void *)(intptr_t)(r * GMK_N + c));

            lv_obj_t *dot = lv_obj_create(cell);
            lv_obj_set_size(dot, 28, 28);
            lv_obj_center(dot);
            lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_border_width(dot, 2, 0);
            lv_obj_set_clickable(dot, false);
            lv_obj_set_scrollable(dot, false);
            lv_obj_set_hidden(dot, true);

            g_gmk_cells[r][c] = cell;
        }
    }
}

/**
 * @brief  构建挂载于 lv_layer_top() 的全局浮动联机对战邀请横幅
 * @details 通过顶层图层承载，保证用户在任意标签页停留时均能即时接收并响应五子棋邀战。
 */
static void build_invite_banner(void)
{
    g_invite_banner = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_invite_banner, 540, 58);
    lv_obj_align(g_invite_banner, LV_ALIGN_TOP_MID, 0, 46);
    lv_obj_set_style_bg_color(g_invite_banner, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(g_invite_banner, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_border_width(g_invite_banner, 2, 0);
    lv_obj_set_style_radius(g_invite_banner, 14, 0);
    lv_obj_set_style_pad_hor(g_invite_banner, 16, 0);
    lv_obj_set_flex_flow(g_invite_banner, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_invite_banner, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(g_invite_banner, false);
    lv_obj_set_hidden(g_invite_banner, true);

    g_invite_lbl = lv_label_create(g_invite_banner);
    lv_label_set_text(g_invite_lbl, "收到五子棋联网对战邀请");
    lv_obj_set_style_text_font(g_invite_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_invite_lbl, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *btns = lv_obj_create(g_invite_banner);
    lv_obj_set_size(btns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(btns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btns, 0, 0);
    lv_obj_set_style_pad_all(btns, 0, 0);
    lv_obj_set_flex_flow(btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(btns, 8, 0);

    make_black_btn(btns, "接受", 68, 34, on_accept_invite, NULL);

    lv_obj_t *dec = lv_button_create(btns);
    lv_obj_set_size(dec, 64, 34);
    lv_obj_set_style_bg_color(dec, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(dec, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(dec, 1, 0);
    lv_obj_set_style_radius(dec, 8, 0);
    lv_obj_set_style_shadow_width(dec, 0, 0);
    lv_obj_add_event_cb(dec, on_decline_invite, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ld = lv_label_create(dec);
    lv_label_set_text(ld, "忽略");
    lv_obj_set_style_text_font(ld, font_zh_14(), 0);
    lv_obj_set_style_text_color(ld, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(ld);
}

/**
 * @brief  创建游戏中心视图，初始化本地战绩、大厅卡片、三个子游戏面板及顶层邀战横幅
 * @param  parent  父容器 LVGL 对象
 * @param  cbs     外部业务回调结构体指针，可为 NULL
 * @return 创建成功的游戏中心根容器对象
 */
lv_obj_t *view_games_create(lv_obj_t *parent, const view_games_callbacks_t *cbs)
{
    if (cbs) g_cbs = *cbs;
    srand((unsigned int)time(NULL));
    load_scores();

    g_root = lv_obj_create(parent);
    lv_obj_set_size(g_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_root, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_root, 0, 0);
    lv_obj_set_style_pad_all(g_root, 0, 0);
    lv_obj_set_scrollable(g_root, false);

    /* 大厅面板：顶部标题与三张并排悬浮游戏入口卡片 */
    g_lobby_pane = lv_obj_create(g_root);
    g_active_pane = g_lobby_pane;
    lv_obj_set_size(g_lobby_pane, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_lobby_pane, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_lobby_pane, 0, 0);
    lv_obj_set_style_pad_all(g_lobby_pane, 24, 0);
    lv_obj_set_style_pad_row(g_lobby_pane, 18, 0);
    lv_obj_set_flex_flow(g_lobby_pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(g_lobby_pane, false);

    lv_obj_t *title = lv_label_create(g_lobby_pane);
    lv_label_set_text(title, "游戏中心");
    lv_obj_set_style_text_font(title, font_zh_28(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *row = lv_obj_create(g_lobby_pane);
    lv_obj_set_width(row, LV_PCT(100));
    lv_obj_set_flex_grow(row, 1);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 0, 0);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row, 20, 0);
    lv_obj_set_scrollable(row, false);

    char s1[32], s2[32], s3[32]; /* s1/s2/s3: 2048、贪吃蛇、五子棋初始战绩副标题格式化缓冲 */
    snprintf(s1, sizeof(s1), "最高分：%d", g_scores.best_2048);
    snprintf(s2, sizeof(s2), "最高分：%d", g_scores.best_snake);
    snprintf(s3, sizeof(s3), "胜场：%d · 支持联网", g_scores.gomoku_wins);

    create_game_card(row, 0, "2048", s1, &g_lbl_best_2048, on_open_2048);
    create_game_card(row, 1, "贪吃蛇", s2, &g_lbl_best_snake, on_open_snake);
    create_game_card(row, 2, "五子棋", s3, &g_lbl_best_gomoku, on_open_gomoku);

    build_2048_pane(g_root);
    build_snake_pane(g_root);
    build_gomoku_pane(g_root);
    build_invite_banner();

    ui_theme_register_listener(apply_games_theme);
    apply_games_theme();
    show_sub_pane(g_lobby_pane);
    return g_root;
}

/**
 * @brief  向指定账号或公共大厅发起联网五子棋邀战，切入棋盘并进入等待应战状态
 * @param  target_account  目标对手账号，为空时回退至 "chatroom"
 * @param  target_name     目标对手显示名称，为空时回退至 target_account
 */
void view_games_start_online_invite(const char *target_account, const char *target_name)
{
    g_gmk_online   = true;
    g_gmk_waiting  = true;
    g_gmk_my_stone = 1; /* 发起方执黑先手 */
    snprintf(g_gmk_peer_acc, sizeof(g_gmk_peer_acc), "%s",
             (target_account && target_account[0]) ? target_account : "chatroom");
    snprintf(g_gmk_peer_nick, sizeof(g_gmk_peer_nick), "%s",
             (target_name && target_name[0]) ? target_name : g_gmk_peer_acc);

    gmk_clear_board();
    gmk_update_status(NULL);
    show_sub_pane(g_gomoku_pane);

    if (g_cbs.on_switch_to_games_tab) g_cbs.on_switch_to_games_tab();
    if (g_cbs.on_game_send) g_cbs.on_game_send("invite", g_gmk_peer_acc, -1, -1, 1);
    ui_show_toast("已发送五子棋联网邀战！等待对手接受...", false);
}

/**
 * @brief  分发并处理服务端下发的五子棋联机信令事件（invite / accept / move / restart）
 * @param  ev  统一 UI 事件对象指针
 */
void view_games_on_net_event(const ui_event_t *ev)
{
    if (!ev) return;
    const char *act = ev->channel; /* act: 联机信令动作名 */

    if (strcmp(act, "invite") == 0) {
        snprintf(g_inviter_acc, sizeof(g_inviter_acc), "%s", ev->from);
        snprintf(g_inviter_nick, sizeof(g_inviter_nick), "%s", ev->nickname[0] ? ev->nickname : ev->from);
        if (g_invite_lbl) {
            lv_label_set_text_fmt(g_invite_lbl, "%s 邀请你进行联网五子棋对战！", g_inviter_nick);
        }
        if (g_invite_banner) ui_anim_enter(g_invite_banner, 0, -24, 200);
    } else if (strcmp(act, "accept") == 0) {
        g_gmk_online   = true;
        g_gmk_waiting  = false;
        g_gmk_my_stone = 1;
        snprintf(g_gmk_peer_acc, sizeof(g_gmk_peer_acc), "%s", ev->from);
        snprintf(g_gmk_peer_nick, sizeof(g_gmk_peer_nick), "%s", ev->nickname[0] ? ev->nickname : ev->from);
        gmk_clear_board();
        gmk_update_status(NULL);
        show_sub_pane(g_gomoku_pane);
        if (g_cbs.on_switch_to_games_tab) g_cbs.on_switch_to_games_tab();
        ui_show_toast("对手已应战！你执黑先手，请落子！", false);
    } else if (strcmp(act, "move") == 0) {
        int c = ev->game_x, r = ev->game_y; /* c/r: 对手落子的列索引与行索引 */
        uint8_t s = (uint8_t)ev->game_stone;/* s: 对手落子颜色（1=黑，2=白） */
        if (r >= 0 && r < GMK_N && c >= 0 && c < GMK_N && (s == 1 || s == 2)) {
            g_gmk_board[r][c] = s;
            gmk_render_cell(r, c);
            if (gmk_check_win(r, c, s)) {
                g_gmk_finished = true;
                gmk_update_status("对手五子连珠获胜！点击「重开」再来一局");
                ui_show_toast("对手获胜！", false);
            } else {
                g_gmk_turn = g_gmk_my_stone;
                gmk_update_status(NULL);
            }
        }
    } else if (strcmp(act, "restart") == 0) {
        gmk_clear_board();
        gmk_update_status(NULL);
        ui_show_toast("对手发起了新一局五子棋！", false);
    }
}

/**
 * @brief  离开游戏中心标签页时暂停贪吃蛇步进定时器，避免后台继续演进状态
 */
void view_games_on_leave(void)
{
    if (g_snake_tmr) {
        lv_timer_pause(g_snake_tmr);
    }
}
