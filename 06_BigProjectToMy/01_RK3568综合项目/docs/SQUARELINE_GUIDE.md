# SquareLine Studio 接入实战教程（双 UI 后端自由切换）

本项目在架构上实现了 **「业务逻辑 (`main.c` + `net/` + `storage/` + `media/` + `hal/`)」与「UI 视图层」的完全解耦**，统一通过 `client/ui/app_ui.h` 抽象接口通信！

因此你可以用同一份工程代码，通过 CMake 参数 **`-DUI_BACKEND`** 一键切换两套完全独立的界面：

| 编译开关 | 说明 | 构建命令示例 |
| :--- | :--- | :--- |
| **`-DUI_BACKEND=NATIVE`**（默认） | 运行 1:1 复刻 `LVGLTemp.png` 的极简黑白纸感 7 页面完整 UI | `cmake -B build -DUI_BACKEND=NATIVE && cmake --build build -j` |
| **`-DUI_BACKEND=SQUARELINE`** | 运行你在 SquareLine Studio 中亲手拖拽设计并导出的 UI | `cmake -B build_sl -DUI_BACKEND=SQUARELINE && cmake --build build_sl -j` |

*(注：同样完全支持交叉编译到 RK3568：加上 `-DCMAKE_TOOLCHAIN_FILE=cmake/rk3568_toolchain.cmake -DBUILD_TARGET=RK3568` 即可！)*

---

## 一、在 SquareLine Studio 中创建工程的标准配置

打开 SquareLine Studio，新建项目时按以下参数配置，确保和 RK3568 7 寸屏 100% 匹配：
1. **Board / Platform**：选择 `Desktop / Eclipse / CMake`（任意通用 C 导出模板）
2. **LVGL Version**：选择你当前安装的最高 **LVGL 9.x** 版本
3. **Resolution**：Width = **`1024`**，Height = **`600`**
4. **Color Depth**：**`32 bit`**（匹配 RK3568 `/dev/fb0` 的 XRGB8888）
5. **Project Export Path**：
   - 将 **UI Files Export Path** 设置为本项目的：
     ```text
     <项目根目录>/client/ui_squareline/generated
     ```

---

## 二、控件命名规范（强烈建议！）

在 SquareLine Studio 里拖拽控件时，给需要跟 C 代码交互的控件起有意义的英文名字（导出后会自动变成 `ui_<名字>` 全局指针，在 `ui.h` 中声明）：

| 页面 | 推荐控件名 | 导出后的 C 变量名 | 绑定用途 |
| :--- | :--- | :--- | :--- |
| 登录页 | `InputAccount` / `InputPassword` | `ui_InputAccount` / `ui_InputPassword` | 获取登录/注册账号密码 |
| 登录页 | `BtnLogin` / `BtnRegister` | `ui_BtnLogin` / `ui_BtnRegister` | 触发 `g_cbs.on_login / on_register` |
| 首页 | `LblWeatherTemp` / `LblWeatherDesc` | `ui_LblWeatherTemp` / `ui_LblWeatherDesc` | 在 `app_ui_update_weather()` 中刷新天气 |
| 首页 | `LblCpuTemp` / `LblIpAddr` | `ui_LblCpuTemp` / `ui_LblIpAddr` | 在 `app_ui_update_hw()` 中刷新板卡状态 |
| 聊天页 | `PanelMsgList` / `InputChat` / `BtnSend` | `ui_PanelMsgList` / `ui_InputChat` / `ui_BtnSend` | 动态追加中文聊天气泡与发送消息 |
| 设置页 | `SwitchLed` | `ui_SwitchLed` | 触发 `g_cbs.on_toggle_led(en)` 控制板载 LED |

---

## 三、3 步把导出的 UI 绑定到你的真实后端业务

导出到 `client/ui_squareline/generated/` 后（里面会出现 `ui.h` 和 `ui.c`），**不要直接修改 `generated/` 里的文件**（因为下次重新导出会被覆盖！），所有绑定代码统一写在适配器文件 **`client/ui_squareline/app_ui_squareline.c`** 中！

### 第 1 步：在 `app_ui_init()` 中绑定按钮事件 + 挂载动态汉仪文黑中文字体
> ⚠️ **避坑关键**：SquareLine 默认字体不支持任意动态中文（如聊天内容和 DeepSeek 回复）。在 `ui_init()` 后，用我们现成的 `font_zh_16()` / `font_zh_20()` 覆盖需要显示动态中文的 Label 即可！

```c
static void on_sl_login_btn(lv_event_t *e)
{
    (void)e;
    const char *acc = lv_textarea_get_text(ui_InputAccount);
    const char *pwd = lv_textarea_get_text(ui_InputPassword);
    if (g_cbs.on_login) {
        g_cbs.on_login(acc, pwd); // 直接调用真实的 TCP 登录鉴权！
    }
}

void app_ui_init(...)
{
    ui_init(); // 启动 SquareLine 导出的全部页面

    /* 1. 绑定交互事件 */
    lv_obj_add_event_cb(ui_BtnLogin, on_sl_login_btn, LV_EVENT_CLICKED, NULL);

    /* 2. 给动态中文控件换上汉仪文黑动态字库 */
    lv_obj_set_style_text_font(ui_LblWeatherDesc, font_zh_16(), 0);
}
```

### 第 2 步：在数据刷新回调中更新你拖出来的控件
```c
void app_ui_show_shell(void)
{
    lv_screen_load(ui_ScreenHome); // 登录 ACK=1 后切换到你的首页！
}

void app_ui_update_weather(const weather_info_t *info)
{
    if (info->ok) {
        lv_label_set_text_fmt(ui_LblWeatherTemp, "%.1f°C", info->temperature_c);
        lv_label_set_text_fmt(ui_LblWeatherDesc, "%s · %s", info->city, info->desc);
    }
}
```

### 第 3 步：一键编译运行（PC 模拟器 & RK3568 真机双支持！）
```bash
# 1. PC 桌面预览你自己的 SquareLine 界面：
cmake -B build_sl -DUI_BACKEND=SQUARELINE
cmake --build build_sl --target im_client -j
./build_sl/im_client

# 2. 交叉编译你的 SquareLine 界面上板 RK3568（全静态零依赖）：
cmake -B build_rk3568_sl \
      -DCMAKE_TOOLCHAIN_FILE=cmake/rk3568_toolchain.cmake \
      -DBUILD_TARGET=RK3568 \
      -DUI_BACKEND=SQUARELINE
cmake --build build_rk3568_sl --target im_client -j
cp build_rk3568_sl/im_client /srv/rk3568-share/rk3568_smart_im/im_client_squareline
```

这样你既拥有一套随时可展示/答辩的高颜值极简纸感 **NATIVE** 成品，又能随时放手在 **SquareLine Studio** 里实验自己的设计，两套界面互不污染、一键切换！
