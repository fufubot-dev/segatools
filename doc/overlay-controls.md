# Overlay Controls

`overlay_controls_ipc.h` 现在可以声明这些控件：

- `OVERLAY_CONTROL_KIND_BUTTON`
- `OVERLAY_CONTROL_KIND_TOGGLE`
- `OVERLAY_CONTROL_KIND_SLIDER`
- `OVERLAY_CONTROL_KIND_TEXT`
- `OVERLAY_CONTROL_KIND_RADIO`

这些声明会同时被：

- 游戏内 overlay 读取
- Brokenithm `/remote` 和 `/reader` 网页读取
- `chuniio-mux` 透传到下游 DLL

## 最小发布流程

```c
#include "util/overlay_controls_ipc.h"

static HANDLE g_mapping;
static struct overlay_controls_ipc_shared *g_shared;
static LONG g_last_command_seq;

static void my_controls_publish(void)
{
    struct overlay_control_item *item;

    if (g_shared == NULL) {
        return;
    }

    memset(g_shared, 0, sizeof(*g_shared));
    g_shared->api_version = OVERLAY_CONTROLS_API_VERSION;
    strncpy(g_shared->provider, "my-io", sizeof(g_shared->provider) - 1);
    strncpy(g_shared->title, "My IO Controls", sizeof(g_shared->title) - 1);

    g_shared->item_count = 4;

    item = &g_shared->items[0];
    item->id = 1;
    item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
    item->value = 1;
    strncpy(item->group, "Basic", sizeof(item->group) - 1);
    strncpy(item->label, "Enable Reader", sizeof(item->label) - 1);

    item = &g_shared->items[1];
    item->id = 2;
    item->kind = OVERLAY_CONTROL_KIND_SLIDER;
    item->value = 60;
    item->min_value = 0;
    item->max_value = 100;
    item->step_value = 1;
    strncpy(item->group, "Basic", sizeof(item->group) - 1);
    strncpy(item->label, "Sensitivity", sizeof(item->label) - 1);

    item = &g_shared->items[2];
    item->id = 3;
    item->kind = OVERLAY_CONTROL_KIND_TEXT;
    item->flags = OVERLAY_CONTROL_FLAG_HEX;
    strncpy(item->group, "Cards", sizeof(item->group) - 1);
    strncpy(item->label, "Manual Card", sizeof(item->label) - 1);
    strncpy(item->text, "0123456789ABCDEF", sizeof(item->text) - 1);

    item = &g_shared->items[3];
    item->id = 4;
    item->kind = OVERLAY_CONTROL_KIND_BUTTON;
    strncpy(item->group, "Cards", sizeof(item->group) - 1);
    strncpy(item->label, "Apply Card", sizeof(item->label) - 1);

    strncpy(g_shared->status, "Ready", sizeof(g_shared->status) - 1);
    InterlockedIncrement(&g_shared->publish_seq);
}
```

## 命令处理

`button` / `toggle` / `slider` 都看：

- `command_id`
- `command_value`

`text` 另外看：

- `command_text`

```c
static void my_controls_handle_command(void)
{
    LONG seq;

    if (g_shared == NULL) {
        return;
    }

    seq = g_shared->command_seq;

    if (seq == g_last_command_seq) {
        return;
    }

    switch (g_shared->command_id) {
    case 1:
        my_reader_enabled = g_shared->command_value != 0;
        break;

    case 2:
        my_sensitivity = g_shared->command_value;
        break;

    case 3:
        strncpy(my_manual_card_hex, g_shared->command_text, sizeof(my_manual_card_hex) - 1);
        my_manual_card_hex[sizeof(my_manual_card_hex) - 1] = '\0';
        break;

    case 4:
        my_apply_card(my_manual_card_hex);
        break;
    }

    g_last_command_seq = seq;
    InterlockedExchange(&g_shared->command_ack, seq);

    my_controls_publish();
}
```

## 复选框

复选框就是 `TOGGLE`：

```c
item->id = 10;
item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
item->value = my_enabled ? 1 : 0;
strncpy(item->label, "Enabled", sizeof(item->label) - 1);
```

回调时读 `command_value != 0`。

## 单选框

单选框现在可以直接用 `RADIO`。

建议同一组单选项共用同一个 `group`，这样 overlay 和网页都会把它们当作一组来显示。

```c
item = &g_shared->items[0];
item->id = 20;
item->kind = OVERLAY_CONTROL_KIND_RADIO;
item->value = my_mode == 0;
strncpy(item->group, "Mode", sizeof(item->group) - 1);
strncpy(item->label, "Mode A", sizeof(item->label) - 1);

item = &g_shared->items[1];
item->id = 21;
item->kind = OVERLAY_CONTROL_KIND_RADIO;
item->value = my_mode == 1;
strncpy(item->group, "Mode", sizeof(item->group) - 1);
strncpy(item->label, "Mode B", sizeof(item->label) - 1);
```

处理时：

```c
case 20:
    my_mode = 0;
    break;

case 21:
    my_mode = 1;
    break;
```

收到命令后仍然要靠你自己重新设置哪一项 `value=1`、哪几项 `value=0`，然后再 `publish`。

## 文本框

文本框用 `TEXT`：

```c
item->id = 30;
item->kind = OVERLAY_CONTROL_KIND_TEXT;
item->flags = OVERLAY_CONTROL_FLAG_HEX;
strncpy(item->label, "Hex Input", sizeof(item->label) - 1);
strncpy(item->text, my_hex, sizeof(item->text) - 1);
```

可选 flag：

- `OVERLAY_CONTROL_FLAG_HEX`: 提示按十六进制输入
- `OVERLAY_CONTROL_FLAG_READ_ONLY`: 只读显示

只读文本示例：

```c
item->id = 31;
item->kind = OVERLAY_CONTROL_KIND_TEXT;
item->flags = OVERLAY_CONTROL_FLAG_READ_ONLY;
strncpy(item->label, "Last Swipe", sizeof(item->label) - 1);
strncpy(item->text, my_last_swipe, sizeof(item->text) - 1);
```

## 滑条

```c
item->id = 40;
item->kind = OVERLAY_CONTROL_KIND_SLIDER;
item->value = my_gain;
item->min_value = 0;
item->max_value = 255;
item->step_value = 5;
strncpy(item->label, "Gain", sizeof(item->label) - 1);
```

网页和 overlay 都会按 `min/max/step` 渲染。

## 建议

- `button`: 适合一次性动作，比如 `Apply` / `Reset` / `Scan`
- `toggle`: 适合开关状态
- `radio`: 适合互斥模式选择
- `slider`: 适合连续整数值
- `text`: 适合字符串、HEX、状态显示

## 完整示例

下面这个例子把你刚才提到的几种控件都放一起了：

- 复选框：`Reader Enabled`
- 单选框：`Keyboard` / `UDP` / `USB`
- 文本框：`Card HEX`
- 滑条：`Slider Sensitivity`
- 按钮：`Apply Card`

```c
#include "util/overlay_controls_ipc.h"

static struct overlay_controls_ipc_shared *g_shared;
static LONG g_last_command_seq;

static bool g_reader_enabled = true;
static int g_input_mode = 1; /* 0=Keyboard 1=UDP 2=USB */
static int g_slider_sensitivity = 70;
static char g_card_hex[OVERLAY_CONTROLS_TEXT_LEN] = "0123456789ABCDEF";

static void demo_publish_controls(void)
{
    struct overlay_control_item *item;

    if (g_shared == NULL) {
        return;
    }

    memset(g_shared, 0, sizeof(*g_shared));
    g_shared->api_version = OVERLAY_CONTROLS_API_VERSION;
    strncpy(g_shared->provider, "demo-io", sizeof(g_shared->provider) - 1);
    strncpy(g_shared->title, "Demo Controls", sizeof(g_shared->title) - 1);
    g_shared->item_count = 6;

    item = &g_shared->items[0];
    item->id = 1;
    item->kind = OVERLAY_CONTROL_KIND_TOGGLE;
    item->value = g_reader_enabled ? 1 : 0;
    strncpy(item->group, "Reader", sizeof(item->group) - 1);
    strncpy(item->label, "Reader Enabled", sizeof(item->label) - 1);

    item = &g_shared->items[1];
    item->id = 10;
    item->kind = OVERLAY_CONTROL_KIND_RADIO;
    item->value = g_input_mode == 0;
    strncpy(item->group, "Input Mode", sizeof(item->group) - 1);
    strncpy(item->label, "Keyboard", sizeof(item->label) - 1);

    item = &g_shared->items[2];
    item->id = 11;
    item->kind = OVERLAY_CONTROL_KIND_RADIO;
    item->value = g_input_mode == 1;
    strncpy(item->group, "Input Mode", sizeof(item->group) - 1);
    strncpy(item->label, "UDP", sizeof(item->label) - 1);

    item = &g_shared->items[3];
    item->id = 12;
    item->kind = OVERLAY_CONTROL_KIND_RADIO;
    item->value = g_input_mode == 2;
    strncpy(item->group, "Input Mode", sizeof(item->group) - 1);
    strncpy(item->label, "USB", sizeof(item->label) - 1);

    item = &g_shared->items[4];
    item->id = 20;
    item->kind = OVERLAY_CONTROL_KIND_TEXT;
    item->flags = OVERLAY_CONTROL_FLAG_HEX;
    strncpy(item->group, "Cards", sizeof(item->group) - 1);
    strncpy(item->label, "Card HEX", sizeof(item->label) - 1);
    strncpy(item->text, g_card_hex, sizeof(item->text) - 1);

    item = &g_shared->items[5];
    item->id = 30;
    item->kind = OVERLAY_CONTROL_KIND_SLIDER;
    item->value = g_slider_sensitivity;
    item->min_value = 0;
    item->max_value = 100;
    item->step_value = 1;
    strncpy(item->group, "Slider", sizeof(item->group) - 1);
    strncpy(item->label, "Slider Sensitivity", sizeof(item->label) - 1);

    strncpy(g_shared->status, "Ready", sizeof(g_shared->status) - 1);
    InterlockedIncrement(&g_shared->publish_seq);
}

static void demo_handle_command(void)
{
    LONG seq;

    if (g_shared == NULL) {
        return;
    }

    seq = g_shared->command_seq;

    if (seq == g_last_command_seq) {
        return;
    }

    switch (g_shared->command_id) {
    case 1:
        g_reader_enabled = g_shared->command_value != 0;
        break;

    case 10:
        g_input_mode = 0;
        break;

    case 11:
        g_input_mode = 1;
        break;

    case 12:
        g_input_mode = 2;
        break;

    case 20:
        strncpy(g_card_hex, g_shared->command_text, sizeof(g_card_hex) - 1);
        g_card_hex[sizeof(g_card_hex) - 1] = '\0';
        break;

    case 30:
        g_slider_sensitivity = g_shared->command_value;
        break;
    }

    g_last_command_seq = seq;
    InterlockedExchange(&g_shared->command_ack, seq);
    demo_publish_controls();
}
```

如果你想要“文本框旁边再放一个按钮”，就再加一个：

```c
item = &g_shared->items[6];
item->id = 21;
item->kind = OVERLAY_CONTROL_KIND_BUTTON;
strncpy(item->group, "Cards", sizeof(item->group) - 1);
strncpy(item->label, "Apply Card", sizeof(item->label) - 1);
```

然后处理：

```c
case 21:
    demo_apply_card(g_card_hex);
    break;
```

## SELECT

Use `OVERLAY_CONTROL_KIND_SELECT` for dropdown-style enumerations.
`value` stores the selected option index, and `text` stores the option list
joined by `|`.

```c
item = &g_shared->items[7];
item->id = 25;
item->kind = OVERLAY_CONTROL_KIND_SELECT;
item->value = my_mode;
strncpy(item->group, "Mode", sizeof(item->group) - 1);
strncpy(item->label, "Tasoller Plus Mode", sizeof(item->label) - 1);
strncpy(item->text, "Standard|Sensitivity Tune|LED Test", sizeof(item->text) - 1);
```

Handle it with `command_value`:

```c
case 25:
    my_mode = g_shared->command_value;
    break;
```
