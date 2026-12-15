    const SCHEMA_DICT = {
    "zh": {
        "sections": {
            "log": {
                "note": "日志输出"
            },
            "vfs": {
                "note": "配置游戏数据目录"
            },
            "epay": {
                "note": "电子支付兼容"
            },
            "dns": {
                "note": "配置游戏连接的网络服务"
            },
            "netenv": {
                "note": "模拟网络环境(部分游戏依赖特定的网段，建议打开该选项）"
            },
            "keychip": {
                "note": "加密狗配置"
            },
            "gfx": {
                "note": "图形配置"
            },
            "overlay": {
                "note": "游戏内覆盖(依赖gfx)"
            },
            "nativepassthrough": {
                "enable": {
                    "label": "启用原生透传",
                    "description": "启用 nativepassthrough.dll，从真实原生控制器读取输入。"
                },
                "sliderPort": {
                    "label": "真实触摸滑条串口",
                    "description": "可选真实触摸滑条 COM 口。必须写成 COM1、COM5 这种格式，不要只写数字；留空则不启用触摸滑条透传。"
                }
            },            "vfd": {
                "note": "VFD 副屏与转发"
            },
            "screenresize": {
                "note": "画面缩放(依赖gfx)"
            },
            "chuniio-mux": {
                "note": "chuniio-mux 多 DLL 挂载列表"
            },
            "brokenithm": {
                "note": "Brokenithm Android / iOS USB / 内置网页面板"
            },
            "ewf": {
                "note": "写盘虚拟化"
            },
            "chunicontroller": {
                "note": "chunicontroller.dll 控制器附加设置"
            },
            "led": {
                "note": "原生 LED 板开关"
            },
            "ir": {
                "note": "独立 AIR 光束按键"
            },
            "slider": {
                "note": "触摸条按键映射"
            }
        },
        "fields": {
            "log": {
                "file": {
                    "label": "写入文件日志",
                    "description": "默认开启。设为 0 可关闭 log_inject_*.txt 和崩溃日志文件输出。"
                },
                "dir": {
                    "label": "日志目录",
                    "description": "可选日志输出目录。可以填其他盘或其他目录，留空则写到默认位置。"
                }
            },
            "vfs": {
                "enable": {
                    "label": "启用"
                },
                "amfs": {
                    "description": "包含ICF1 and ICF2的路径"
                },
                "option": {
                    "description": "包含游戏更新包(Axxx目录)的路径"
                },
                "appdata": {
                    "description": "游戏临时数据的目录，任意空白目录即可。(和Windows的 %APPDATA% 无关)"
                }
            },
            "epay": {
                "enable": {
                    "label": "启用电子支付兼容",
                    "description": "模拟 Thinca / E-Money 环境，默认关闭。"
                },
                "hook": {
                    "label": "Hook 支付 DLL",
                    "description": "拦截 ThincaPayment.dll 并返回最小兼容实现。"
                }
            },
            "dns": {
                "default": {
                    "label": "默认服务的地址",
                    "description": "设置网络服务的地址。默认的127.0.0.1是不可用的"
                },
                "startup": {
                    "label": "startup服务器地址",
                    "description": "部分网络服务有单独的startup地址"
                },
                "billing": {
                    "label": "billing服务器地址"
                },
                "aimedb": {
                    "label": "aimedb服务器地址"
                },
                "replaceHost": {
                    "label": "替换HTTP Host",
                    "description": "部分网络服务要求打开这个选项才能连接"
                }
            },
            "netenv": {
                "enable": {
                    "label": "启用"
                },
                "addrSuffix": {
                    "label": "本机IP后缀",
                    "description": "本机IP地址的最后一段。需要结合keychip的subnet来使用。比如keychip的subnet是192.168.32.0，那么这里设置11就代表完整IP是192.168.32.11"
                },
                "routerSuffix": {
                    "label": "路由IP后缀",
                    "description": "路由IP的最后一段"
                }
            },
            "keychip": {
                "enable": {
                    "label": "启用"
                },
                "id": {
                    "label": "狗号",
                    "description": "部分网络会验证加密狗ID，请在这里填写正确的KeychipID"
                },
                "gameId": {
                    "label": "游戏ID"
                },
                "platformId": {
                    "label": "平台ID"
                },
                "region": {
                    "label": "加密狗地区"
                },
                "subnet": {
                    "label": "网段",
                    "description": "加密狗设置的允许网段。如果你关闭了netenv，则必须设置为你当前局域网IP的实际网段，否则游戏可能无法通过检测。"
                },
                "billingCa": {
                    "label": "billing证书目录"
                },
                "billingPub": {
                    "label": "billing公钥目录"
                }
            },
            "gfx": {
                "enable": {
                    "label": "启用",
                    "description": "下方功能依赖 gfx hook 启用"
                },
                "windowed": {
                    "label": "窗口化",
                    "description": "强制游戏运行在窗口模式",
                    "disabledReason": "borderless_windowed 启用时，此项无效"
                },
                "framed": {
                    "label": "添加边框",
                    "description": "在窗口化模式下添加边框",
                    "disabledReason": "borderless_windowed 启用时，此项无效"
                },
                "monitor": {
                    "label": "指定显示器",
                    "description": "选择运行游戏的显示器。(全屏模式下生效，0=主显示器)"
                },
                "resizable": {
                    "label": "窗口可调整大小",
                    "description": "强制游戏窗口可调整大小。开启后根据显示器分辨率不同，可能会消耗更多的显存。"
                },
                "borderless_windowed": {
                    "label": "全屏窗口无边框",
                    "description": "全屏窗口无边框模式运行。开启后游戏依然会以1080P模式渲染，但缩放到全屏。可配合[screenresize]模块使用"
                },
                "force_d3d9ex": {
                    "label": "强制使用 d3d9ex",
                    "description": "以 d3d9ex 模式初始化"
                },
                "force_d3d9ex_flipex": {
                    "description": "通过 Flipex，在全屏窗口无边框模式时绕过 DWM 合成，会降低一定的延迟。需要打开 force_d3d9ex"
                },
                "dxvk": {
                    "description": "加载 dxvk，如果你想用 vulkan 运行。"
                },
                "dxvk_d3d9": {
                    "description": "指定 dxvk 的 dll 路径，如 d3d9_dxvk.dll"
                }
            },
            "overlay": {
                "enable": {
                    "label": "启用",
                    "description": "是否启用 ImGui Overlay",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "toggleKey": {
                    "label": "切换快捷键",
                    "description": "切换开启的快捷键，默认 0x7B = F12",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "showFps": {
                    "label": "显示 FPS",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "showStatus": {
                    "label": "显示状态",
                    "disabledReason": "gfx.enable=0 时不可用"
                }
            },
            "screenresize": {
                "enable": {
                    "label": "启用",
                    "description": "是否启用画面缩放功能。支持缩放、平移等。适合在手台大小和屏幕不一致时使用",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "toggleKey": {
                    "label": "切换快捷键",
                    "description": "游戏中切换开启的快捷键，默认 0 = 禁用 / 未设置",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "keepAspect": {
                    "label": "保持比例",
                    "description": "等比例缩放。scaleX和scaleY将保持一致",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "scaleX": {
                    "label": "横向缩放",
                    "description": "缩放率: > 1.0 : 放大   < 1.0 : 缩小",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "scaleY": {
                    "label": "纵向缩放",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "offsetX": {
                    "label": "横向偏移",
                    "description": "画面平移(按像素平移)",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "offsetY": {
                    "label": "纵向偏移",
                    "disabledReason": "gfx.enable=0 时不可用"
                },
                "linearFilter": {
                    "label": "平滑过滤",
                    "description": "平滑缩放",
                    "disabledReason": "gfx.enable=0 时不可用"
                }
            },
            "gpio": {
                "enable": {
                    "label": "启用"
                },
                "displayModeProfile": {
                    "label": "显示模式预设",
                    "description": "一键应用常用组合设置，会同时修改 dipsw2 和 dipsw3。dipsw2和dipsw3配错了游戏会直接退出。如果 120Hz 下有问题，请先调成 60Hz 打开游戏再慢慢排查。"
                },
                "dipsw1": {
                    "label": "dipsw1",
                    "description": "NetInstall类型：0=客户端，1=服务器"
                },
                "dipsw2": {
                    "label": "dipsw2",
                    "description": "显示器类型：0=120fps，1=60fps。dipsw2和dipsw3配错了游戏会直接退出。如果 120Hz 下有问题，请先调成 60Hz 打开游戏再慢慢排查。"
                },
                "dipsw3": {
                    "label": "dipsw3",
                    "description": "Aime读卡器硬件类型：0=sp(新框)，1=cvt(旧框)。dipsw2和dipsw3配错了游戏会直接退出。如果 120Hz 下有问题，请先调成 60Hz 打开游戏再慢慢排查。"
                },
                "systemCompat": {
                    "label": "同步输出到 [system]",
                    "description": "导出时把 gpio 里的 dipsw 也写一份到 [system]，兼容其他人制作的 segatools。"
                }
            },
            "io3": {
                "enable": {
                    "label": "启用"
                },
                "irModeProfile": {
                    "label": "AIR 输入模式",
                    "description": "默认为一体式 AIR（空格）。如果你的控制器需要使用键盘输出 AIR，请在这里切换模式。"
                },
                "ir": {
                    "description": "一体式 AIR 感应键，示例配置默认是 Space(0x20)。如果使用独立 AIR 光束，必须把这里设为 0。",
                    "disabledReason": "独立 AIR 光束模式已启用，请将 [io3] ir 保持为 0。"
                }
            },
            "aimeio": {
                "path": {
                    "label": "路径",
                    "description": "在这里指定你要使用的自定义 aimeio.dll，记得勾选 [aime] 的 [enable]"
                },
                "dllMux": {
                    "label": "额外挂载 DLL",
                    "description": "可以额外挂载更多的 aimeio [ path1|path2|path3 ]"
                },
                "serverUrl": {
                    "label": "服务器地址"
                },
                "reportUrl": {
                    "label": "上报地址"
                },
                "brightness": {
                    "label": "亮度"
                },
                "logLevel": {
                    "label": "日志级别"
                }
            },
            "aime": {
                "enable": {
                    "label": "启用",
                    "description": "指定是否开启 Aime 模拟。1=使用 Aime 模拟，包括键盘刷卡和自定义 Aime ID（YubiDeck / DASI、HINATA Aimeio 等） 0=使用串口读卡器（包括实机读卡器和 HINATA Native 模式等）"
                },
                "aimePath": {
                    "label": "虚拟 Aime 卡路径"
                },
                "aimeGen": {
                    "label": "自动生成 Aime",
                    "description": "当 aimePath、felicaPath、mifarePath 都不存在时，优先自动生成一张随机 Aime 卡。开启后会先于 felicaGen 生效。"
                },
                "felicaPath": {
                    "label": "虚拟 Felica 卡路径"
                },
                "felicaGen": {
                    "label": "是否自动生成 Felica",
                    "description": "当没有任何可用卡文件且 aimeGen 关闭时，自动生成一张随机 Felica 卡作为后备。"
                },
                "ledBroadcast": {
                    "label": "读卡器灯光局域网广播",
                    "description": "默认开启（1）。通过局域网 UDP 40121 广播读卡器 LED 颜色，供 AM Card Toolbox / Brokenithm-iOS 同步灯光；设为 0 可关闭广播。"
                },
                "scan": {
                    "label": "模拟刷卡按键",
                    "description": "按住时模拟刷卡"
                },
                "fwVersion": {
                    "label": "读卡器固件版本",
                    "description": "可选覆盖返回给游戏的读卡器固件版本字节。留空时优先沿用 aimeio 提供的值，否则回退到内置默认值；支持十进制或 0x 前缀十六进制。"
                },
                "hwVersion": {
                    "label": "读卡器硬件版本",
                    "description": "可选覆盖返回给游戏的读卡器硬件版本字符串。留空时优先沿用 aimeio 提供的值，否则回退到内置默认值。"
                }
            },
            "io4": {
                "enable": {
                    "label": "启用",
                    "description": "如果你使用原生 IO4 / 官方控制器模式，请设为 0 以关闭软件 IO4 模拟"
                },
                "foreground": {
                    "label": "仅前台输入",
                    "description": "只在游戏窗口位于前台时启用 IO4 输入，切到后台后会保持当前输入状态。"
                },
                "foregroundKeyboardOnly": {
                    "label": "后台仅屏蔽键盘按键",
                    "description": "配合仅前台输入使用。开启后切到后台时不会冻结设备输入，只会屏蔽键盘按键（包括 test/service/coin 和键盘 slider）。"
                }
            },
            "nativepassthrough": {
                "enable": {
                    "label": "Enable native passthrough",
                    "description": "Enable nativepassthrough.dll to read input from a real native controller."
                },
                "sliderPort": {
                    "label": "Real touch slider COM port",
                    "description": "Optional real touch slider COM port. Use the COM1 / COM5 format, not a bare number; leave blank to disable touch slider passthrough."
                }
            },            "vfd": {
                "enable": {
                    "label": "启用 VFD",
                    "description": "启用机台 VFD 副屏协议模拟与日志转发。"
                },
                "redirect": {
                    "label": "转发到串口",
                    "description": "0 表示不转发。填 COM 号可把 VFD 数据转发到真实设备。"
                },
                "utfConversion": {
                    "label": "文字转 UTF-8 显示",
                    "description": "按当前编码把 VFD 文本转成可读字符，便于 overlay 和日志查看。"
                }
            },
            "chuniio": {
                "path": {
                    "label": "路径",
                    "description": "可以在这里指定你要用的自定义 dll。默认的 chuniio-mux.dll 支持自动挂载所有 dll，可以同时使用键盘和各种手台。选用 chuniio-mux.dll 后，请在下面的 [chuniio-mux] 区块填写要挂载的子 DLL。"
                }
            },
            "chunicontroller": {
                "side_random": {
                    "description": "检测到 AIR 动作时，随机侧灯颜色。1=左右独立随机，2=左右同色随机"
                },
                "real_led": {
                    "description": "允许游戏直接控制控制器侧灯。与 [zhousensor] 的静态 RGB 设置互斥"
                }
            },
            "brokenithm": {
                "webServer": {
                    "label": "启用内置网页面板",
                    "description": "让 brokenithm.dll 自己提供一个可在浏览器打开的输入页面，默认关闭，不再需要另外找网页服务器。"
                },
                "udp": {
                    "label": "启用 UDP 输入",
                    "description": "给 Brokenithm Android 以及其他兼容这套 UDP 协议的程序使用，默认开启。"
                },
                "udpPort": {
                    "label": "UDP 端口",
                    "description": "UDP 输入桥监听端口，默认 52468。"
                },
                "ios": {
                    "label": "启用 iOS USB 输入",
                    "description": "给 Brokenithm Panel 的 iOS USB 模式使用。需要带 libimobiledevice 支持的 brokenithm.dll。"
                },
                "port": {
                    "label": "网页端口",
                    "description": "内置网页面板监听的 TCP 端口，默认 4420。"
                },
                "bindLocalOnly": {
                    "label": "仅绑定本机地址",
                    "description": "可选安全加固开关。默认关闭（0，监听局域网接口以便手机访问）；设为 1 时仅绑定 127.0.0.1，只允许本机访问。"
                }
            },
            "led": {
                "enable": {
                    "label": "启用",
                    "description": "如果你使用串口连接的原生 LED 板，请设为 0"
                }
            },
            "ir": {
                "enable": {
                    "label": "启用",
                    "description": "启用独立 AIR 光束输入。根据示例配置，启用后通常需要把 [io3] ir 设为 0。"
                },
                "ir6": {
                    "description": "独立 AIR 6 号光束按键"
                },
                "ir5": {
                    "description": "独立 AIR 5 号光束按键"
                },
                "ir4": {
                    "description": "独立 AIR 4 号光束按键"
                },
                "ir3": {
                    "description": "独立 AIR 3 号光束按键"
                },
                "ir2": {
                    "description": "独立 AIR 2 号光束按键"
                },
                "ir1": {
                    "description": "独立 AIR 1 号光束按键"
                }
            },
            "zhousensor": {
                "sideColorProfile": {
                    "label": "侧灯颜色",
                    "description": "直接选颜色即可同步 side_red / side_green / side_blue。"
                },
                "side_red": {
                    "label": "红"
                },
                "side_green": {
                    "label": "绿"
                },
                "side_blue": {
                    "label": "蓝"
                },
                "real_aime": {
                    "label": "读取真实 Aime 卡号",
                    "description": "仅 YubiDeck (DASI) 内建读卡器使用"
                }
            },
            "slider": {
                "enable": {
                    "label": "启用",
                    "description": "使用原生控制器模式时，可设为 0 以关闭软件滑条模拟"
                }
            },
            "ewf": {
                "enable": {
                    "label": "启用写盘虚拟化",
                    "description": "把部分写盘行为虚拟化到内存中，默认关闭。"
                },
                "full": {
                    "label": "虚拟化整个 C 盘",
                    "description": "仅在明确需要时开启，风险和副作用都更高。"
                }
            }
        }
    },
    "en": {
        "sections": {
            "log": {
                "note": "Log output"
            },
            "vfs": {
                "note": "Game data paths"
            },
            "epay": {
                "note": "E-Money compatibility"
            },
            "dns": {
                "note": "Network service targets"
            },
            "netenv": {
                "note": "Virtual LAN environment for network-sensitive games"
            },
            "keychip": {
                "note": "Keychip settings"
            },
            "gfx": {
                "note": "Graphics settings"
            },
            "overlay": {
                "note": "In-game overlay (requires gfx)"
            },
            "nativepassthrough": {
                "enable": {
                    "label": "ネイティブパススルーを有効化",
                    "description": "nativepassthrough.dll を有効にし、実機ネイティブコントローラーから入力を読み取ります。"
                },
                "sliderPort": {
                    "label": "実タッチスライダー COM ポート",
                    "description": "任意の実タッチスライダー COM ポートです。数字だけではなく COM1、COM5 の形式で入力してください。空欄の場合はタッチスライダーのパススルーを無効にします。"
                }
            },            "vfd": {
                "note": "VFD sub-display and forwarding"
            },
            "screenresize": {
                "note": "Screen resize plugin (requires gfx)"
            },
            "chuniio-mux": {
                "note": "Multi-DLL list for chuniio-mux"
            },
            "brokenithm": {
                "note": "Brokenithm Android / iOS USB / built-in web panel"
            },
            "ewf": {
                "note": "Write virtualization"
            },
            "chunicontroller": {
                "note": "Extra settings for chunicontroller.dll"
            },
            "led": {
                "note": "Native LED board toggle"
            },
            "ir": {
                "note": "Individual AIR ray bindings"
            },
            "slider": {
                "note": "Touch slider bindings"
            }
        },
        "fields": {
            "log": {
                "file": {
                    "label": "Write log files",
                    "description": "Enabled by default. Set this to 0 to disable log_inject_*.txt and crash log file output."
                },
                "dir": {
                    "label": "Log directory",
                    "description": "Optional log output directory. You can point this at another drive or folder; leave blank to use the default location."
                }
            },
            "vfs": {
                "enable": {
                    "label": "Enable"
                },
                "amfs": {
                    "description": "AMFS path(contains ICF1 and ICF2)"
                },
                "option": {
                    "description": "APPDATA path"
                },
                "appdata": {
                    "description": "Temp data directory, Create an empty directory somewhere and insert the path here. (This has nothing to do with Windows %APPDATA%.)"
                }
            },
            "epay": {
                "enable": {
                    "label": "Enable e-money compatibility",
                    "description": "Emulate the Thinca / E-Money environment. Disabled by default."
                },
                "hook": {
                    "label": "Hook payment DLL",
                    "description": "Hook ThincaPayment.dll and return a minimal compatible stub."
                }
            },
            "dns": {
                "default": {
                    "label": "default",
                    "description": "Insert the hostname or IP address of the server you wish to use here. Note that 127.0.0.1, localhost etc are specifically rejected"
                },
                "startup": {
                    "label": "startup",
                    "description": "Some online server require separate startup server"
                },
                "billing": {
                    "label": "billing"
                },
                "aimedb": {
                    "label": "aimedb"
                },
                "replaceHost": {
                    "label": "replaceHost",
                    "description": "Some online server require this option to be on"
                }
            },
            "netenv": {
                "enable": {
                    "label": "enable"
                },
                "addrSuffix": {
                    "label": "addrSuffix",
                    "description": "The final octet of the local host's IP address on the virtualized subnet (so, if the keychip subnet is 192.168.32.0 and this value is set to 11, then the local host's virtualized LAN IP is 192.168.32.11)."
                },
                "routerSuffix": {
                    "label": "routerSuffix",
                    "description": "The final octet of the default gateway's IP address on the virtualized subnet."
                }
            },
            "keychip": {
                "enable": {
                    "label": "enable"
                },
                "id": {
                    "label": "keychip ID",
                    "description": "Some online server will check the KeychipID"
                },
                "gameId": {
                    "label": "gameId"
                },
                "platformId": {
                    "label": "platformId"
                },
                "region": {
                    "label": "region"
                },
                "subnet": {
                    "label": "subnet",
                    "description": "The /24 LAN subnet that the emulated keychip will tell the game to expect.\nIf you disable netenv then you must set this to your LAN's IP subnet"
                },
                "billingCa": {
                    "label": "billingCa"
                },
                "billingPub": {
                    "label": "billingPub"
                }
            },
            "gfx": {
                "enable": {
                    "label": "enable",
                    "description": ""
                },
                "windowed": {
                    "label": "windowed",
                    "description": "Force the game to run windowed",
                    "disabledReason": "Disabled when borderless_windowed is enabled"
                },
                "framed": {
                    "label": "framed",
                    "description": "Add a frame to the game window if running windowed",
                    "disabledReason": "Disabled when borderless_windowed is enabled"
                },
                "monitor": {
                    "label": "monitor",
                    "description": "Select the monitor to run the game on. (Fullscreen only, 0 =primary screen)"
                },
                "resizable": {
                    "label": "resizable",
                    "description": "Allow resizing the framed window. Warning: this feature will consume much more VRAM base on your monitor resolution"
                },
                "borderless_windowed": {
                    "label": "borderless_windowed",
                    "description": "Run as borderless windowed using the current monitor resolution"
                },
                "force_d3d9ex": {
                    "label": "force_d3d9ex",
                    "description": "Initialize at d3d9ex mode"
                },
                "force_d3d9ex_flipex": {
                    "description": "Bypass dwm composition when in borderless windowed, may reduce latency. Require force_d3d9ex"
                },
                "dxvk": {
                    "description": "Load a renamed DXVK D3D9 runtime instead of the system d3d9.dll. Keep this disabled unless you actually want to run through Vulkan."
                },
                "dxvk_d3d9": {
                    "description": "Path to the renamed DXVK D3D9 DLL. Example: d3d9_dxvk.dll"
                }
            },
            "overlay": {
                "enable": {
                    "label": "enable",
                    "description": "ImGui Overlay: Controls the debug/status overlay",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "toggleKey": {
                    "label": "toggleKey",
                    "description": "Hotkey to toggle overlay visibility: default 0x7B = F12",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "showFps": {
                    "label": "showFps",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "showStatus": {
                    "label": "showStatus",
                    "disabledReason": "Unavailable when gfx.enable=0"
                }
            },
            "screenresize": {
                "enable": {
                    "label": "enable",
                    "description": "Enable Screen Resize plugin",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "toggleKey": {
                    "label": "toggleKey",
                    "description": "Optional hotkey to toggle screen resize at runtime. Default 0 = disabled / unset.",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "keepAspect": {
                    "label": "keepAspect",
                    "description": "Lock aspect ratio, scaleX and scaleY will be same.",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "scaleX": {
                    "label": "scaleX",
                    "description": "scale factor: > 1.0 : Zoom In   < 1.0 : Zoom Out",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "scaleY": {
                    "label": "scaleY",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "offsetX": {
                    "label": "offsetX",
                    "description": "pan offset (in pixels)",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "offsetY": {
                    "label": "offsetY",
                    "disabledReason": "Unavailable when gfx.enable=0"
                },
                "linearFilter": {
                    "label": "linearFilter",
                    "description": "Smooth scaling",
                    "disabledReason": "Unavailable when gfx.enable=0"
                }
            },
            "gpio": {
                "enable": {
                    "label": "enable"
                },
                "displayModeProfile": {
                    "label": "Display mode profile",
                    "description": "Apply grouped settings to dipsw2 and dipsw3 together. If dipsw2 and dipsw3 do not match, the game exits immediately. If 120Hz causes problems, try launching the game at 60Hz first and troubleshoot from there."
                },
                "dipsw1": {
                    "label": "dipsw1",
                    "description": "NetInstall type: 0 = client, 1 = server"
                },
                "dipsw2": {
                    "label": "dipsw2",
                    "description": "Monitor type: 0 = 120fps, 1 = 60fps. If dipsw2 and dipsw3 do not match, the game exits immediately. If 120Hz causes problems, try launching the game at 60Hz first and troubleshoot from there."
                },
                "dipsw3": {
                    "label": "dipsw3",
                    "description": "Aime reader hardware type: 0 = sp, 1 = cvt. If dipsw2 and dipsw3 do not match, the game exits immediately. If 120Hz causes problems, try launching the game at 60Hz first and troubleshoot from there."
                },
                "systemCompat": {
                    "label": "Mirror to [system]",
                    "description": "Writes gpio dipsw values to the [system] section during export for compatibility with other segatools builds."
                }
            },
            "io3": {
                "enable": {
                    "label": "enable"
                },
                "irModeProfile": {
                    "label": "AIR input mode",
                    "description": "Default is all-in-one AIR (Space). If your controller needs keyboard-output AIR, switch modes here."
                },
                "ir": {
                    "description": "All-in-one AIR sensor key. The example config uses Space (0x20) by default. If you use individual AIR rays, this value must be 0.",
                    "disabledReason": "Individual AIR ray mode is enabled. Keep [io3] ir set to 0."
                }
            },
            "aimeio": {
                "path": {
                    "label": "path",
                    "description": "Specify the DLL path if you wish to sideload a different aimeio. When using any aimeio.dll, ensure `enable=1` is set in the [aime] section."
                },
                "dllMux": {
                    "label": "dllMux",
                    "description": "Third-party aimeio mounting [ path1|path2|path3 ]"
                },
                "serverUrl": {
                    "label": "serverUrl"
                },
                "reportUrl": {
                    "label": "reportUrl"
                },
                "brightness": {
                    "label": "brightness"
                },
                "logLevel": {
                    "label": "logLevel"
                }
            },
            "aime": {
                "enable": {
                    "label": "enable",
                    "description": "This entry is used to control the Aime reader (virtual or real)."
                },
                "aimePath": {
                    "label": "aimePath"
                },
                "aimeGen": {
                    "label": "Auto-generate Aime",
                    "description": "When no Aime, FeliCa, or Mifare card file is available, generate a random Aime card first. This takes priority over felicaGen."
                },
                "felicaPath": {
                    "label": "felicaPath"
                },
                "felicaGen": {
                    "label": "felicaGen",
                    "description": "When no card file is available and aimeGen is disabled, generate a random FeliCa card as the fallback."
                },
                "ledBroadcast": {
                    "label": "LAN LED UDP broadcast",
                    "description": "Enabled by default (1). Broadcasts reader LED colors over LAN UDP port 40121 for AM Card Toolbox / Brokenithm-iOS LED sync. Set to 0 to disable."
                },
                "scan": {
                    "label": "scan",
                    "description": "Hold to simulate card scan"
                },
                "fwVersion": {
                    "label": "Reader firmware version",
                    "description": "Optionally override the reader firmware version byte returned to the game. When left blank, aimeio is used first and the built-in default is used as the fallback. Decimal and 0x-prefixed hex are supported."
                },
                "hwVersion": {
                    "label": "Reader hardware version",
                    "description": "Optionally override the reader hardware version string returned to the game. When left blank, aimeio is used first and the built-in default is used as the fallback."
                }
            },
            "io4": {
                "enable": {
                    "label": "enable",
                    "description": "Set to 0 when using native IO4 / official controller mode to avoid software IO4 emulation"
                },
                "foreground": {
                    "label": "foreground only",
                    "description": "Only enable IO4 input while the game window is focused. When unfocused, the current input state is held."
                },
                "foregroundKeyboardOnly": {
                    "label": "Keyboard-only block in background",
                    "description": "Use together with foreground only. When enabled, background mode keeps device input active and blocks keyboard keys only (including test/service/coin and keyboard slider)."
                }
            },
            "nativepassthrough": {
                "enable": {
                    "label": "네이티브 패스스루 사용",
                    "description": "nativepassthrough.dll 을 사용해 실제 네이티브 컨트롤러 입력을 읽습니다."
                },
                "sliderPort": {
                    "label": "실제 터치 슬라이더 COM 포트",
                    "description": "선택 사항인 실제 터치 슬라이더 COM 포트입니다. 숫자만 쓰지 말고 COM1, COM5 같은 형식으로 입력하세요. 비워 두면 터치 슬라이더 패스스루를 사용하지 않습니다."
                }
            },            "vfd": {
                "enable": {
                    "label": "Enable VFD",
                    "description": "Enable the cabinet VFD protocol emulation and forwarding."
                },
                "redirect": {
                    "label": "Redirect to COM port",
                    "description": "0 disables redirection. Set a COM number to forward VFD data to real hardware."
                },
                "utfConversion": {
                    "label": "Convert text for display",
                    "description": "Convert VFD text using the active code page for overlay and log readability."
                }
            },
            "chuniio": {
                "path": {
                    "label": "path",
                    "description": "If you wish to sideload a different chuniio, specify the DLL path here. chuniio-mux.dll is a multiplexer for IO DLLs. It loads multiple IO plugins simultaneously without additional configuration. When chuniio-mux.dll is selected, use the [chuniio-mux] section below to choose which sub-DLLs to load."
                }
            },
            "chunicontroller": {
                "side_random": {
                    "description": "Randomize side-air LED colors when IR is triggered. 1 = left/right independently, 2 = both sides together"
                },
                "real_led": {
                    "description": "Allow the game to drive side LEDs directly. Mutually exclusive with static RGB colors in [zhousensor]"
                }
            },
            "brokenithm": {
                "udp": {
                    "label": "Enable UDP input",
                    "description": "Used for Brokenithm Android and other programs compatible with the same UDP protocol. Enabled by default."
                },
                "udpPort": {
                    "label": "UDP port",
                    "description": "Listen port for the UDP input bridge. Default: 52468."
                },
                "ios": {
                    "label": "Enable iOS USB input",
                    "description": "Used by Brokenithm Panel over iOS USB. Requires a brokenithm.dll built with libimobiledevice support."
                },
                "webServer": {
                    "label": "Enable built-in web panel",
                    "description": "Let brokenithm.dll host its own browser input panel. Disabled by default, with no separate web server required."
                },
                "port": {
                    "label": "Web panel port",
                    "description": "TCP port used by the built-in web panel. Default: 4420."
                },
                "bindLocalOnly": {
                    "label": "Bind localhost only",
                    "description": "Optional hardening toggle. Disabled by default (0, listens on LAN interfaces for companion phone access); set to 1 to bind 127.0.0.1 only."
                }
            },
            "led": {
                "enable": {
                    "label": "enable",
                    "description": "Set to 0 if you are using a native LED board connected through a COM port"
                }
            },
            "ir": {
                "enable": {
                    "label": "enable",
                    "description": "Enable individual AIR ray bindings. Per the example config, [io3] ir usually needs to be set to 0 when this is enabled."
                },
                "ir6": {
                    "description": "Key binding for AIR ray 6"
                },
                "ir5": {
                    "description": "Key binding for AIR ray 5"
                },
                "ir4": {
                    "description": "Key binding for AIR ray 4"
                },
                "ir3": {
                    "description": "Key binding for AIR ray 3"
                },
                "ir2": {
                    "description": "Key binding for AIR ray 2"
                },
                "ir1": {
                    "description": "Key binding for AIR ray 1"
                }
            },
            "zhousensor": {
                "sideColorProfile": {
                    "label": "Side light color",
                    "description": "Choose a color here to sync side_red / side_green / side_blue."
                },
                "side_red": {
                    "label": "Red"
                },
                "side_green": {
                    "label": "Green"
                },
                "side_blue": {
                    "label": "Blue"
                },
                "real_aime": {
                    "label": "real_aime",
                    "description": "Only used by the built-in YubiDeck (DASI) card reader"
                }
            },
            "slider": {
                "enable": {
                    "label": "enable",
                    "description": "Set to 0 when using native controller mode to disable software slider emulation"
                }
            },
            "ewf": {
                "enable": {
                    "label": "Enable write virtualization",
                    "description": "Virtualize selected disk writes in memory. Disabled by default."
                },
                "full": {
                    "label": "Virtualize whole C drive",
                    "description": "Enable only when you explicitly need it; this is more invasive."
                }
            }
        }
    },
    "ja": {
        "sections": {
            "log": {
                "note": "ログ出力"
            },
            "vfs": {
                "note": "ゲームデータのディレクトリを設定します"
            },
            "epay": {
                "note": "電子決済互換"
            },
            "dns": {
                "note": "ゲームが接続するネットワークサービスを設定します"
            },
            "netenv": {
                "note": "ネットワーク環境を仮想化します（一部のゲームは特定のサブネットに依存するため、有効化を推奨）"
            },
            "keychip": {
                "note": "キーチップ設定"
            },
            "gfx": {
                "note": "グラフィック設定"
            },
            "overlay": {
                "note": "ゲーム内オーバーレイ（gfx が必要）"
            },
            "nativepassthrough": {
                "enable": {
                    "label": "啟用原生透傳",
                    "description": "啟用 nativepassthrough.dll，從真實原生控制器讀取輸入。"
                },
                "sliderPort": {
                    "label": "真實觸控滑條 COM 埠",
                    "description": "可選的真實觸控滑條 COM 埠。必須寫成 COM1、COM5 這種格式，不要只寫數字；留空則不啟用觸控滑條透傳。"
                }
            },            "vfd": {
                "note": "VFD サブディスプレイと転送"
            },
            "screenresize": {
                "note": "画面リサイズ（gfx が必要）"
            },
            "chuniio-mux": {
                "note": "chuniio-mux の複数 DLL 一覧"
            },
            "brokenithm": {
                "note": "Brokenithm Android / iOS USB / 内蔵 Web パネル"
            },
            "ewf": {
                "note": "書き込み仮想化"
            },
            "chunicontroller": {
                "note": "chunicontroller.dll の追加設定"
            },
            "led": {
                "note": "ネイティブ LED ボード切替"
            },
            "ir": {
                "note": "個別 AIR レイのキー割り当て"
            },
            "slider": {
                "note": "タッチスライダーのキー割り当て"
            }
        },
        "fields": {
            "log": {
                "file": {
                    "label": "ログファイルを書き出す",
                    "description": "既定では有効です。0 にすると log_inject_*.txt とクラッシュログのファイル出力を無効にします。"
                },
                "dir": {
                    "label": "ログディレクトリ",
                    "description": "任意のログ出力先です。別ドライブや別フォルダを指定できます。空欄の場合は既定の場所に出力します。"
                }
            },
            "vfs": {
                "enable": {
                    "label": "有効"
                },
                "amfs": {
                    "description": "ICF1 と ICF2 を含むパスです"
                },
                "option": {
                    "description": "ゲーム更新データ（Axxx ディレクトリ）を含むパスです"
                },
                "appdata": {
                    "description": "ゲームの一時データ用ディレクトリです。空のディレクトリを任意の場所に作成して指定してください（Windows の %APPDATA% とは無関係です）。"
                }
            },
            "epay": {
                "enable": {
                    "label": "電子決済互換を有効化",
                    "description": "Thinca / E-Money 環境をエミュレートします。既定では無効です。"
                },
                "hook": {
                    "label": "決済 DLL を Hook",
                    "description": "ThincaPayment.dll をフックして最小限の互換スタブを返します。"
                }
            },
            "dns": {
                "default": {
                    "label": "デフォルトサービスのアドレス",
                    "description": "接続先サーバーのホスト名または IP アドレスを設定します。127.0.0.1 や localhost などは使用できません。"
                },
                "startup": {
                    "label": "startup サーバーアドレス",
                    "description": "一部のサーバーでは startup 用の別アドレスが必要です"
                },
                "billing": {
                    "label": "billing サーバーアドレス"
                },
                "aimedb": {
                    "label": "aimedb サーバーアドレス"
                },
                "replaceHost": {
                    "label": "HTTP Host を置換",
                    "description": "一部のサーバーでは接続のためにこの項目を有効にする必要があります"
                }
            },
            "netenv": {
                "enable": {
                    "label": "有効"
                },
                "addrSuffix": {
                    "label": "ローカル IP の末尾",
                    "description": "仮想サブネット上で使用するローカル IP アドレスの最後の数値です。たとえば keychip の subnet が 192.168.32.0 で、ここを 11 にすると、IP は 192.168.32.11 になります。"
                },
                "routerSuffix": {
                    "label": "ルーター IP の末尾",
                    "description": "仮想サブネット上のデフォルトゲートウェイ IP アドレスの最後の数値です"
                }
            },
            "keychip": {
                "enable": {
                    "label": "有効"
                },
                "id": {
                    "label": "キーチップ ID",
                    "description": "一部のサーバーではキーチップ ID を検証します。正しい Keychip ID を入力してください。"
                },
                "gameId": {
                    "label": "ゲーム ID"
                },
                "platformId": {
                    "label": "プラットフォーム ID"
                },
                "region": {
                    "label": "キーチップ地域"
                },
                "subnet": {
                    "label": "サブネット",
                    "description": "エミュレートしたキーチップがゲームへ通知する /24 の LAN サブネットです。netenv を無効にする場合は、実際の LAN サブネットへ合わせないとゲームのチェックを通らない可能性があります。"
                },
                "billingCa": {
                    "label": "billing 証明書パス"
                },
                "billingPub": {
                    "label": "billing 公開鍵パス"
                }
            },
            "gfx": {
                "enable": {
                    "label": "有効",
                    "description": "以下の機能は gfx hook を有効にした場合のみ使用できます。"
                },
                "windowed": {
                    "label": "ウィンドウ化",
                    "description": "ゲームを強制的にウィンドウモードで起動します。",
                    "disabledReason": "borderless_windowed が有効なときは使えません。"
                },
                "framed": {
                    "label": "枠を付ける",
                    "description": "ウィンドウモード時にゲームウィンドウへ枠を付けます。",
                    "disabledReason": "borderless_windowed が有効なときは使えません。"
                },
                "monitor": {
                    "label": "モニター指定",
                    "description": "ゲームを表示するモニターを選びます（フルスクリーン時のみ有効、0 はメインモニター）。"
                },
                "resizable": {
                    "label": "ウィンドウサイズ変更可",
                    "description": "ゲームウィンドウのサイズ変更を許可します。モニター解像度によっては VRAM 使用量が増える場合があります。"
                },
                "borderless_windowed": {
                    "label": "ボーダーレスウィンドウ",
                    "description": "現在のモニター解像度でボーダーレスウィンドウとして動作します。描画自体は 1080p のままで、画面全体へ拡大されます。[screenresize] と併用できます。"
                },
                "force_d3d9ex": {
                    "label": "d3d9ex を強制使用",
                    "description": "d3d9ex モードで初期化します。"
                },
                "force_d3d9ex_flipex": {
                    "description": "ボーダーレスウィンドウ時に Flipex で DWM 合成を回避し、遅延を少し下げる可能性があります。force_d3d9ex が必要です。"
                },
                "dxvk": {
                    "description": "Vulkan 経由で動かしたい場合に、システムの d3d9.dll の代わりに名前を変えた DXVK D3D9 ランタイムを読み込みます。Vulkan を使うつもりがないなら無効のままにしてください。"
                },
                "dxvk_d3d9": {
                    "description": "名前を変更した DXVK D3D9 DLL のパスです。例: d3d9_dxvk.dll"
                }
            },
            "overlay": {
                "enable": {
                    "label": "有効",
                    "description": "ImGui Overlay を有効にするかどうかです。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "toggleKey": {
                    "label": "切替キー",
                    "description": "オーバーレイ表示を切り替えるホットキーです。既定値は 0x7B = F12 です。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "showFps": {
                    "label": "FPS を表示",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "showStatus": {
                    "label": "状態を表示",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                }
            },
            "screenresize": {
                "enable": {
                    "label": "有効",
                    "description": "画面リサイズ機能を有効にします。拡大縮小や平行移動に対応しており、筐体サイズと画面サイズが合わない場合に便利です。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "toggleKey": {
                    "label": "切替キー",
                    "description": "ゲーム中に画面リサイズを切り替えるホットキーです。既定値の 0 は無効 / 未設定です。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "keepAspect": {
                    "label": "縦横比を固定",
                    "description": "縦横比を固定し、scaleX と scaleY を同じ値に保ちます。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "scaleX": {
                    "label": "横方向拡大率",
                    "description": "拡大率です。1.0 より大きいと拡大、小さいと縮小します。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "scaleY": {
                    "label": "縦方向拡大率",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "offsetX": {
                    "label": "横方向オフセット",
                    "description": "画面の平行移動量（ピクセル単位）です。",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "offsetY": {
                    "label": "縦方向オフセット",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                },
                "linearFilter": {
                    "label": "リニアフィルター",
                    "description": "スムーズスケーリング",
                    "disabledReason": "gfx.enable=0 のときは使えません。"
                }
            },
            "gpio": {
                "enable": {
                    "label": "有効"
                },
                "displayModeProfile": {
                    "label": "表示モードプリセット",
                    "description": "よく使う組み合わせを一括適用し、dipsw2 と dipsw3 を同時に変更します。dipsw2 と dipsw3 が一致しないとゲームは即終了します。120Hz で問題がある場合は、先に 60Hz で起動してから切り分けてください。"
                },
                "dipsw1": {
                    "label": "dipsw1",
                    "description": "NetInstall の種類です。0=クライアント、1=サーバー。"
                },
                "dipsw2": {
                    "label": "dipsw2",
                    "description": "モニター種別です。0=120fps、1=60fps。dipsw2 と dipsw3 が一致しないとゲームは即終了します。120Hz で問題がある場合は、まず 60Hz で起動して切り分けてください。"
                },
                "dipsw3": {
                    "label": "dipsw3",
                    "description": "Aime リーダーのハードウェア種別です。0=sp（新筐体）、1=cvt（旧筐体）。dipsw2 と dipsw3 が一致しないとゲームは即終了します。120Hz で問題がある場合は、まず 60Hz で起動して切り分けてください。"
                },
                "systemCompat": {
                    "label": "[system] への同期出力",
                    "description": "エクスポート時に gpio の dipsw 値を [system] セクションにも書き出し、他者が作成した segatools との互換性を確保します。"
                }
            },
            "io3": {
                "enable": {
                    "label": "有効"
                },
                "irModeProfile": {
                    "label": "AIR 入力モード",
                    "description": "既定では一体型 AIR（Space）です。コントローラーがキーボード出力の AIR を使う場合は、ここでモードを切り替えてください。"
                },
                "ir": {
                    "description": "一体型 AIR センサー用のキーです。サンプル設定では Space (0x20) が既定です。個別 AIR レイを使う場合は、ここを 0 にする必要があります。",
                    "disabledReason": "個別 AIR レイモードが有効です。[io3] ir は 0 のままにしてください。"
                }
            },
            "aimeio": {
                "path": {
                    "label": "パス",
                    "description": "別の aimeio.dll を使いたい場合はここでパスを指定します。aimeio.dll を使うときは [aime] の [enable]=1 も忘れずに設定してください。"
                },
                "dllMux": {
                    "label": "追加 DLL",
                    "description": "追加で複数の aimeio をマウントできます [ path1|path2|path3 ]。"
                },
                "serverUrl": {
                    "label": "サーバー URL"
                },
                "reportUrl": {
                    "label": "レポート URL"
                },
                "brightness": {
                    "label": "明るさ"
                },
                "logLevel": {
                    "label": "ログレベル"
                }
            },
            "aime": {
                "enable": {
                    "label": "有効",
                    "description": "Aime エミュレーションを使うかどうかを指定します。1 は仮想 Aime（キーボードスキャンやカスタム Aime ID、YubiDeck / DASI、HINATA Aimeio など）、0 はシリアルカードリーダー（実機リーダーや HINATA Native など）です。"
                },
                "aimePath": {
                    "label": "仮想 Aime カードパス"
                },
                "aimeGen": {
                    "label": "Aime を自動生成",
                    "description": "Aime / FeliCa / Mifare のカードファイルが見つからない場合、まずランダムな Aime カードを自動生成します。felicaGen より優先されます。"
                },
                "felicaPath": {
                    "label": "仮想 Felica カードパス"
                },
                "felicaGen": {
                    "label": "Felica を自動生成",
                    "description": "利用可能なカードファイルがなく、aimeGen も無効な場合に、予備としてランダムな Felica カードを自動生成します。"
                },
                "ledBroadcast": {
                    "label": "リーダー LED の LAN ブロードキャスト",
                    "description": "既定では有効（1）です。AM Card Toolbox / Brokenithm-iOS との LED 同期のため、LAN の UDP 40121 へリーダー LED 色をブロードキャストします。0 で無効化できます。"
                },
                "scan": {
                    "label": "カードスキャンキー",
                    "description": "押している間、カードスキャンをシミュレートします。"
                },
                "fwVersion": {
                    "label": "リーダーのファームウェア版",
                    "description": "ゲームに返すリーダーのファームウェア版バイトを任意で上書きします。空欄の場合はまず aimeio の値を使い、なければ内蔵の既定値に戻ります。10 進数または 0x 付き 16 進数に対応します。"
                },
                "hwVersion": {
                    "label": "リーダーのハードウェア版",
                    "description": "ゲームに返すリーダーのハードウェア版文字列を任意で上書きします。空欄の場合はまず aimeio の値を使い、なければ内蔵の既定値に戻ります。"
                }
            },
            "io4": {
                "enable": {
                    "label": "有効",
                    "description": "ネイティブ IO4 / 純正コントローラーモードを使う場合は、ソフトウェア IO4 エミュレーションを無効にするため 0 にしてください。"
                },
                "foreground": {
                    "label": "前面時のみ入力",
                    "description": "ゲームウィンドウが前面にあるときだけ IO4 入力を有効にします。背面では現在の入力状態を維持します。"
                },
                "foregroundKeyboardOnly": {
                    "label": "背面時はキーボードのみ遮断",
                    "description": "前面時のみ入力と併用します。有効時は背面でもデバイス入力は継続し、キーボード入力のみ（test/service/coin とキーボード slider を含む）遮断します。"
                }
            },
            "nativepassthrough": {
                "enable": {
                    "label": "啟用原生透傳",
                    "description": "啟用 nativepassthrough.dll，由真實原生控制器讀取輸入。"
                },
                "sliderPort": {
                    "label": "真實觸控滑條 COM 埠",
                    "description": "可選真實觸控滑條 COM 埠。必須寫成 COM1、COM5 呢種格式，唔好只寫數字；留空就唔啟用觸控滑條透傳。"
                }
            },            "vfd": {
                "enable": {
                    "label": "VFD を有効化",
                    "description": "筐体 VFD プロトコルのエミュレーションと転送を有効にします。"
                },
                "redirect": {
                    "label": "COM ポートへ転送",
                    "description": "0 で無効です。COM 番号を指定すると VFD データを実機へ転送します。"
                },
                "utfConversion": {
                    "label": "表示用に文字変換",
                    "description": "現在のコードページで VFD テキストを変換し、オーバーレイやログで読みやすくします。"
                }
            },
            "chuniio": {
                "path": {
                    "label": "パス",
                    "description": "別の chuniio を使いたい場合はここで DLL パスを指定します。既定の chuniio-mux.dll は複数の IO DLL を自動でまとめて読み込み、キーボードや各種コントローラーを同時に使えます。chuniio-mux.dll を選んだ場合は、下の [chuniio-mux] セクションで読み込む子 DLL を指定してください。"
                }
            },
            "chunicontroller": {
                "side_random": {
                    "description": "AIR 動作を検出したとき、サイドライト色をランダム化します。1=左右別々、2=左右同色です。"
                },
                "real_led": {
                    "description": "ゲームがコントローラーのサイドライトを直接制御できるようにします。[zhousensor] の固定 RGB 設定とは排他です。"
                }
            },
            "brokenithm": {
                "udp": {
                    "label": "UDP 入力を有効化",
                    "description": "Brokenithm Android や、同じ UDP プロトコルに対応した他のプログラムで使えます。既定では有効です。"
                },
                "udpPort": {
                    "label": "UDP ポート",
                    "description": "UDP 入力ブリッジの待受ポートです。既定値は 52468 です。"
                },
                "ios": {
                    "label": "iOS USB 入力を有効化",
                    "description": "Brokenithm Panel の iOS USB モードで使います。libimobiledevice 対応の brokenithm.dll が必要です。"
                },
                "webServer": {
                    "label": "内蔵 Web パネルを有効化",
                    "description": "brokenithm.dll 自身がブラウザ用の入力ページを配信します。既定では無効で、別の Web サーバーは不要です。"
                },
                "port": {
                    "label": "Web パネルのポート",
                    "description": "内蔵 Web パネルが使う TCP ポートです。既定値は 4420 です。"
                },
                "bindLocalOnly": {
                    "label": "ローカルホストのみにバインド",
                    "description": "任意のセキュリティ強化設定です。既定は無効（0：スマホ接続向けに LAN 全体で待受）で、1 にすると 127.0.0.1 のみにバインドします。"
                }
            },
            "led": {
                "enable": {
                    "label": "有効",
                    "description": "COM ポート接続のネイティブ LED ボードを使っている場合は 0 にしてください。"
                }
            },
            "ir": {
                "enable": {
                    "label": "有効",
                    "description": "個別 AIR レイ入力を有効にします。サンプル設定どおり、これを有効にしたら通常は [io3] ir を 0 にする必要があります。"
                },
                "ir6": {
                    "description": "AIR レイ 6 のキー設定"
                },
                "ir5": {
                    "description": "AIR レイ 5 のキー設定"
                },
                "ir4": {
                    "description": "AIR レイ 4 のキー設定"
                },
                "ir3": {
                    "description": "AIR レイ 3 のキー設定"
                },
                "ir2": {
                    "description": "AIR レイ 2 のキー設定"
                },
                "ir1": {
                    "description": "AIR レイ 1 のキー設定"
                }
            },
            "zhousensor": {
                "sideColorProfile": {
                    "label": "サイドライト色",
                    "description": "ここで色を選ぶと side_red / side_green / side_blue に同期されます。"
                },
                "side_red": {
                    "label": "赤"
                },
                "side_green": {
                    "label": "緑"
                },
                "side_blue": {
                    "label": "青"
                },
                "real_aime": {
                    "label": "実カード Aime ID を読む",
                    "description": "YubiDeck (DASI) 内蔵カードリーダー専用です。"
                }
            },
            "slider": {
                "enable": {
                    "label": "有効",
                    "description": "ネイティブコントローラーモードを使うときは、ソフトウェアスライダーエミュレーションを無効にするため 0 にできます。"
                }
            },
            "ewf": {
                "enable": {
                    "label": "書き込み仮想化を有効化",
                    "description": "一部のディスク書き込みをメモリ上で仮想化します。既定では無効です。"
                },
                "full": {
                    "label": "C ドライブ全体を仮想化",
                    "description": "明確に必要な場合のみ有効にしてください。より侵襲的です。"
                }
            }
        }
    },
    "ko": {
        "sections": {
            "log": {
                "note": "로그 출력"
            },
            "vfs": {
                "note": "게임 데이터 디렉터리를 설정합니다"
            },
            "epay": {
                "note": "전자결제 호환"
            },
            "dns": {
                "note": "게임이 연결할 네트워크 서비스를 설정합니다"
            },
            "netenv": {
                "note": "네트워크 환경을 가상화합니다(일부 게임은 특정 대역에 의존하므로 켜 두는 것을 권장)"
            },
            "keychip": {
                "note": "키칩 설정"
            },
            "gfx": {
                "note": "그래픽 설정"
            },
            "overlay": {
                "note": "게임 내 오버레이(gfx 필요)"
            },
            "vfd": {
                "note": "VFD 보조 디스플레이 및 포워딩"
            },
            "screenresize": {
                "note": "화면 크기 조정(gfx 필요)"
            },
            "chuniio-mux": {
                "note": "chuniio-mux 다중 DLL 목록"
            },
            "brokenithm": {
                "note": "Brokenithm Android / iOS USB / 내장 웹 패널"
            },
            "ewf": {
                "note": "쓰기 가상화"
            },
            "chunicontroller": {
                "note": "chunicontroller.dll 추가 설정"
            },
            "led": {
                "note": "네이티브 LED 보드 설정"
            },
            "ir": {
                "note": "개별 AIR 레이 키 설정"
            },
            "slider": {
                "note": "터치 슬라이더 키 매핑"
            }
        },
        "fields": {
            "log": {
                "file": {
                    "label": "로그 파일 쓰기",
                    "description": "기본값은 켜짐입니다. 0으로 설정하면 log_inject_*.txt 및 크래시 로그 파일 출력을 끕니다."
                },
                "dir": {
                    "label": "로그 디렉터리",
                    "description": "선택 사항인 로그 출력 경로입니다. 다른 드라이브나 폴더를 지정할 수 있으며, 비워 두면 기본 위치를 사용합니다."
                }
            },
            "vfs": {
                "enable": {
                    "label": "사용"
                },
                "amfs": {
                    "description": "ICF1 과 ICF2 가 들어 있는 경로입니다"
                },
                "option": {
                    "description": "게임 업데이트 데이터(Axxx 디렉터리)가 들어 있는 경로입니다"
                },
                "appdata": {
                    "description": "게임 임시 데이터 디렉터리입니다. 아무 빈 폴더를 하나 만들어 여기에 지정하면 됩니다(Windows %APPDATA% 와는 무관합니다)."
                }
            },
            "epay": {
                "enable": {
                    "label": "전자결제 호환 활성화",
                    "description": "Thinca / E-Money 환경을 에뮬레이션합니다. 기본값은 비활성화입니다."
                },
                "hook": {
                    "label": "결제 DLL Hook",
                    "description": "ThincaPayment.dll 을 후킹하고 최소 호환 스텁을 반환합니다."
                }
            },
            "dns": {
                "default": {
                    "label": "기본 서버 주소",
                    "description": "연결할 서버의 호스트명 또는 IP 주소를 설정합니다. 127.0.0.1 이나 localhost 등은 사용할 수 없습니다."
                },
                "startup": {
                    "label": "startup 서버 주소",
                    "description": "일부 서버는 startup 용 별도 주소가 필요합니다"
                },
                "billing": {
                    "label": "billing 서버 주소"
                },
                "aimedb": {
                    "label": "aimedb 서버 주소"
                },
                "replaceHost": {
                    "label": "HTTP Host 바꾸기",
                    "description": "일부 서버는 연결하려면 이 옵션을 켜야 합니다"
                }
            },
            "netenv": {
                "enable": {
                    "label": "사용"
                },
                "addrSuffix": {
                    "label": "로컬 IP 끝자리",
                    "description": "가상 서브넷에서 사용할 로컬 IP 주소의 마지막 숫자입니다. 예를 들어 keychip subnet 이 192.168.32.0 이고 여기를 11 로 두면 전체 IP 는 192.168.32.11 이 됩니다."
                },
                "routerSuffix": {
                    "label": "라우터 IP 끝자리",
                    "description": "가상 서브넷에서 기본 게이트웨이 IP 주소의 마지막 숫자입니다"
                }
            },
            "keychip": {
                "enable": {
                    "label": "사용"
                },
                "id": {
                    "label": "키칩 ID",
                    "description": "일부 서버는 키칩 ID 를 검사합니다. 올바른 Keychip ID 를 입력하세요."
                },
                "gameId": {
                    "label": "게임 ID"
                },
                "platformId": {
                    "label": "플랫폼 ID"
                },
                "region": {
                    "label": "키칩 지역"
                },
                "subnet": {
                    "label": "서브넷",
                    "description": "에뮬레이트된 키칩이 게임에 알려 줄 /24 LAN 서브넷입니다. netenv 를 끄면 실제 LAN 서브넷에 맞춰야 게임 검사를 통과할 수 있습니다."
                },
                "billingCa": {
                    "label": "billing 인증서 경로"
                },
                "billingPub": {
                    "label": "billing 공개키 경로"
                }
            },
            "gfx": {
                "enable": {
                    "label": "사용",
                    "description": "아래 기능은 gfx hook 을 켰을 때만 사용할 수 있습니다."
                },
                "windowed": {
                    "label": "창 모드",
                    "description": "게임을 강제로 창 모드로 실행합니다.",
                    "disabledReason": "borderless_windowed 가 켜져 있으면 사용할 수 없습니다."
                },
                "framed": {
                    "label": "창 테두리 추가",
                    "description": "창 모드일 때 게임 창에 테두리를 추가합니다.",
                    "disabledReason": "borderless_windowed 가 켜져 있으면 사용할 수 없습니다."
                },
                "monitor": {
                    "label": "모니터 지정",
                    "description": "게임을 실행할 모니터를 선택합니다(전체 화면에서만 적용, 0 = 주 모니터)."
                },
                "resizable": {
                    "label": "창 크기 조절 가능",
                    "description": "게임 창 크기 조절을 허용합니다. 모니터 해상도에 따라 VRAM 사용량이 더 늘 수 있습니다."
                },
                "borderless_windowed": {
                    "label": "테두리 없는 전체 창",
                    "description": "현재 모니터 해상도로 테두리 없는 전체 창 모드로 실행합니다. 게임 자체는 여전히 1080p 로 렌더링한 뒤 전체 화면으로 확대되며 [screenresize] 와 함께 쓸 수 있습니다."
                },
                "force_d3d9ex": {
                    "label": "d3d9ex 강제 사용",
                    "description": "d3d9ex 모드로 초기화합니다."
                },
                "force_d3d9ex_flipex": {
                    "description": "테두리 없는 전체 창 모드에서 Flipex 로 DWM 합성을 우회해 지연을 조금 줄일 수 있습니다. force_d3d9ex 가 필요합니다."
                },
                "dxvk": {
                    "description": "Vulkan 으로 실행하고 싶을 때 시스템 d3d9.dll 대신 이름을 바꾼 DXVK D3D9 런타임을 불러옵니다. 실제로 Vulkan 을 쓸 생각이 없다면 끄는 편이 좋습니다."
                },
                "dxvk_d3d9": {
                    "description": "이름을 바꾼 DXVK D3D9 DLL 경로입니다. 예: d3d9_dxvk.dll"
                }
            },
            "overlay": {
                "enable": {
                    "label": "사용",
                    "description": "ImGui Overlay 를 켤지 여부입니다.",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "toggleKey": {
                    "label": "전환 키",
                    "description": "오버레이 표시를 전환하는 단축키입니다. 기본값은 0x7B = F12 입니다.",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "showFps": {
                    "label": "FPS 표시",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "showStatus": {
                    "label": "상태 표시",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                }
            },
            "screenresize": {
                "enable": {
                    "label": "사용",
                    "description": "화면 리사이즈 기능을 켭니다. 확대/축소와 이동을 지원하며 손대 크기와 화면 크기가 맞지 않을 때 유용합니다.",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "toggleKey": {
                    "label": "전환 키",
                    "description": "게임 중 화면 리사이즈를 전환하는 선택형 단축키입니다. 기본값 0 은 비활성화 / 미설정입니다.",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "keepAspect": {
                    "label": "비율 유지",
                    "description": "종횡비를 고정해 scaleX 와 scaleY 를 같은 값으로 유지합니다.",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "scaleX": {
                    "label": "가로 배율",
                    "description": "배율입니다. 1.0 보다 크면 확대, 작으면 축소합니다.",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "scaleY": {
                    "label": "세로 배율",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "offsetX": {
                    "label": "가로 오프셋",
                    "description": "화면 이동량입니다(픽셀 단위).",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "offsetY": {
                    "label": "세로 오프셋",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                },
                "linearFilter": {
                    "label": "선형 필터",
                    "description": "부드러운 스케일링",
                    "disabledReason": "gfx.enable=0 이면 사용할 수 없습니다."
                }
            },
            "gpio": {
                "enable": {
                    "label": "사용"
                },
                "displayModeProfile": {
                    "label": "디스플레이 모드 프리셋",
                    "description": "자주 쓰는 조합을 한 번에 적용해 dipsw2 와 dipsw3 를 함께 바꿉니다. dipsw2 와 dipsw3 가 맞지 않으면 게임이 즉시 종료됩니다. 120Hz 에 문제가 있으면 먼저 60Hz 로 실행한 뒤 천천히 원인을 확인하세요."
                },
                "dipsw1": {
                    "label": "dipsw1",
                    "description": "NetInstall 유형입니다. 0=클라이언트, 1=서버."
                },
                "dipsw2": {
                    "label": "dipsw2",
                    "description": "모니터 유형입니다. 0=120fps, 1=60fps. dipsw2 와 dipsw3 가 맞지 않으면 게임이 바로 종료됩니다. 120Hz 에 문제가 있으면 먼저 60Hz 로 실행해 보세요."
                },
                "dipsw3": {
                    "label": "dipsw3",
                    "description": "Aime 리더 하드웨어 유형입니다. 0=sp(신형), 1=cvt(구형). dipsw2 와 dipsw3 가 맞지 않으면 게임이 바로 종료됩니다. 120Hz 에 문제가 있으면 먼저 60Hz 로 실행해 보세요."
                },
                "systemCompat": {
                    "label": "[system] 동시 출력",
                    "description": "내보낼 때 gpio 의 dipsw 값을 [system] 에도 함께 써서 다른 사람이 만든 segatools 와 호환되게 합니다."
                }
            },
            "io3": {
                "enable": {
                    "label": "사용"
                },
                "irModeProfile": {
                    "label": "AIR 입력 모드",
                    "description": "기본값은 일체형 AIR(Space)입니다. 컨트롤러가 키보드 출력 AIR 를 써야 한다면 여기서 모드를 바꾸세요."
                },
                "ir": {
                    "description": "일체형 AIR 센서 키입니다. 예제 설정 기본값은 Space(0x20)입니다. 개별 AIR 레이를 쓰려면 여기를 0으로 설정해야 합니다.",
                    "disabledReason": "개별 AIR 레이 모드가 켜져 있습니다. [io3] ir 는 0으로 유지하세요."
                }
            },
            "aimeio": {
                "path": {
                    "label": "경로",
                    "description": "다른 aimeio.dll 을 쓰고 싶다면 여기서 경로를 지정하세요. aimeio.dll 을 사용할 때는 [aime] 의 [enable]=1 도 함께 설정해야 합니다."
                },
                "dllMux": {
                    "label": "추가 DLL",
                    "description": "추가 aimeio 를 여러 개 더 걸 수 있습니다 [ path1|path2|path3 ]."
                },
                "serverUrl": {
                    "label": "서버 URL"
                },
                "reportUrl": {
                    "label": "보고 URL"
                },
                "brightness": {
                    "label": "밝기"
                },
                "logLevel": {
                    "label": "로그 레벨"
                }
            },
            "aime": {
                "enable": {
                    "label": "사용",
                    "description": "Aime 에뮬레이션 사용 여부를 지정합니다. 1 은 가상 Aime(키보드 스캔, 사용자 정의 Aime ID, YubiDeck / DASI, HINATA Aimeio 등), 0 은 시리얼 카드 리더(실기 리더, HINATA Native 모드 등)입니다."
                },
                "aimePath": {
                    "label": "가상 Aime 카드 경로"
                },
                "aimeGen": {
                    "label": "Aime 자동 생성",
                    "description": "Aime, FeliCa, Mifare 카드 파일이 모두 없을 때 먼저 임의의 Aime 카드를 자동 생성합니다. felicaGen 보다 우선합니다."
                },
                "felicaPath": {
                    "label": "가상 Felica 카드 경로"
                },
                "felicaGen": {
                    "label": "Felica 자동 생성",
                    "description": "사용 가능한 카드 파일이 없고 aimeGen 이 꺼져 있을 때 예비용 임의 Felica 카드를 자동 생성합니다."
                },
                "ledBroadcast": {
                    "label": "리더 LED LAN 브로드캐스트",
                    "description": "기본값은 켜짐(1)입니다. AM Card Toolbox / Brokenithm-iOS 조명 동기화를 위해 LAN UDP 40121 로 리더 LED 색상을 브로드캐스트합니다. 0 으로 끄면 브로드캐스트를 중단합니다."
                },
                "scan": {
                    "label": "카드 스캔 키",
                    "description": "누르고 있는 동안 카드 스캔을 시뮬레이션합니다."
                },
                "fwVersion": {
                    "label": "리더 펌웨어 버전",
                    "description": "게임에 반환할 리더 펌웨어 버전 바이트를 선택적으로 덮어씁니다. 비워 두면 먼저 aimeio 값을 사용하고, 없으면 내장 기본값으로 돌아갑니다. 10진수와 0x 접두 16진수를 지원합니다."
                },
                "hwVersion": {
                    "label": "리더 하드웨어 버전",
                    "description": "게임에 반환할 리더 하드웨어 버전 문자열을 선택적으로 덮어씁니다. 비워 두면 먼저 aimeio 값을 사용하고, 없으면 내장 기본값으로 돌아갑니다."
                }
            },
            "io4": {
                "enable": {
                    "label": "사용",
                    "description": "네이티브 IO4 / 공식 컨트롤러 모드를 쓴다면 소프트웨어 IO4 에뮬레이션을 끄기 위해 0 으로 두세요."
                },
                "foreground": {
                    "label": "전경에서만 입력",
                    "description": "게임 창이 전경에 있을 때만 IO4 입력을 활성화합니다. 백그라운드로 가면 현재 입력 상태를 유지합니다."
                },
                "foregroundKeyboardOnly": {
                    "label": "백그라운드에서 키보드만 차단",
                    "description": "전경에서만 입력과 함께 사용합니다. 켜면 백그라운드에서도 장치 입력은 유지하고 키보드 입력만 차단합니다(test/service/coin 및 키보드 slider 포함)."
                }
            },
            "vfd": {
                "enable": {
                    "label": "VFD 활성화",
                    "description": "기체 VFD 프로토콜 에뮬레이션과 포워딩을 활성화합니다."
                },
                "redirect": {
                    "label": "COM 포트로 포워딩",
                    "description": "0 이면 비활성화됩니다. COM 번호를 지정하면 VFD 데이터를 실제 장치로 전달합니다."
                },
                "utfConversion": {
                    "label": "표시용 문자 변환",
                    "description": "현재 코드페이지로 VFD 텍스트를 변환해 오버레이와 로그에서 읽기 쉽게 만듭니다."
                }
            },
            "chuniio": {
                "path": {
                    "label": "경로",
                    "description": "다른 chuniio 를 쓰고 싶다면 여기서 DLL 경로를 지정하세요. 기본 chuniio-mux.dll 은 여러 IO DLL 을 자동으로 함께 불러와 키보드와 각종 컨트롤러를 동시에 쓸 수 있습니다. chuniio-mux.dll 을 선택했다면 아래의 [chuniio-mux] 섹션에서 불러올 하위 DLL 을 지정하세요."
                }
            },
            "chunicontroller": {
                "side_random": {
                    "description": "AIR 동작을 감지하면 측면 조명 색을 랜덤으로 바꿉니다. 1=좌우 각각, 2=좌우 같은 색입니다."
                },
                "real_led": {
                    "description": "게임이 컨트롤러 측면 조명을 직접 제어하도록 허용합니다. [zhousensor] 의 고정 RGB 설정과는 동시에 쓸 수 없습니다."
                }
            },
            "brokenithm": {
                "udp": {
                    "label": "UDP 입력 사용",
                    "description": "Brokenithm Android 와 같은 입력 브리지뿐 아니라 같은 UDP 프로토콜을 쓰는 다른 프로그램에도 사용할 수 있습니다. 기본값은 켜짐입니다."
                },
                "udpPort": {
                    "label": "UDP 포트",
                    "description": "UDP 입력 브리지 수신 포트입니다. 기본값은 52468 입니다."
                },
                "ios": {
                    "label": "iOS USB 입력 사용",
                    "description": "Brokenithm Panel 의 iOS USB 모드에 사용합니다. libimobiledevice 지원이 들어간 brokenithm.dll 이 필요합니다."
                },
                "webServer": {
                    "label": "내장 웹 패널 사용",
                    "description": "brokenithm.dll 이 브라우저용 입력 페이지를 직접 제공합니다. 기본값은 꺼짐이며 별도 웹 서버는 필요 없습니다."
                },
                "port": {
                    "label": "웹 패널 포트",
                    "description": "내장 웹 패널이 사용할 TCP 포트입니다. 기본값은 4420 입니다."
                },
                "bindLocalOnly": {
                    "label": "로컬호스트만 바인드",
                    "description": "선택적 보안 강화 옵션입니다. 기본값은 꺼짐(0, 모바일 연동을 위해 LAN 전체 수신)이며 1 로 설정하면 127.0.0.1 에만 바인드합니다."
                }
            },
            "led": {
                "enable": {
                    "label": "사용",
                    "description": "COM 포트로 연결된 네이티브 LED 보드를 쓴다면 0 으로 두세요."
                }
            },
            "ir": {
                "enable": {
                    "label": "사용",
                    "description": "개별 AIR 레이 입력을 켭니다. 예제 설정처럼 이걸 켜면 보통 [io3] ir 를 0 으로 설정해야 합니다."
                },
                "ir6": {
                    "description": "AIR 레이 6 키 설정"
                },
                "ir5": {
                    "description": "AIR 레이 5 키 설정"
                },
                "ir4": {
                    "description": "AIR 레이 4 키 설정"
                },
                "ir3": {
                    "description": "AIR 레이 3 키 설정"
                },
                "ir2": {
                    "description": "AIR 레이 2 키 설정"
                },
                "ir1": {
                    "description": "AIR 레이 1 키 설정"
                }
            },
            "zhousensor": {
                "sideColorProfile": {
                    "label": "측면 조명 색상",
                    "description": "여기서 색을 고르면 side_red / side_green / side_blue 가 함께 바뀝니다."
                },
                "side_red": {
                    "label": "빨강"
                },
                "side_green": {
                    "label": "초록"
                },
                "side_blue": {
                    "label": "파랑"
                },
                "real_aime": {
                    "label": "실제 Aime 카드 ID 읽기",
                    "description": "YubiDeck (DASI) 내장 카드 리더에서만 사용됩니다."
                }
            },
            "slider": {
                "enable": {
                    "label": "사용",
                    "description": "네이티브 컨트롤러 모드를 쓸 때는 소프트웨어 슬라이더 에뮬레이션을 끄기 위해 0 으로 둘 수 있습니다."
                }
            },
            "ewf": {
                "enable": {
                    "label": "쓰기 가상화 활성화",
                    "description": "일부 디스크 쓰기를 메모리에서 가상화합니다. 기본값은 비활성화입니다."
                },
                "full": {
                    "label": "C 드라이브 전체 가상화",
                    "description": "정말 필요할 때만 활성화하세요. 더 침습적입니다."
                }
            }
        }
    },
    "zhTw": {
        "sections": {
            "log": {
                "note": "日誌輸出"
            },
            "vfs": {
                "note": "設定遊戲資料目錄"
            },
            "epay": {
                "note": "電子支付相容"
            },
            "dns": {
                "note": "設定遊戲連線的網路服務"
            },
            "netenv": {
                "note": "模擬網路環境（部分遊戲依賴特定網段，建議開啟）"
            },
            "keychip": {
                "note": "Keychip 設定"
            },
            "gfx": {
                "note": "圖形設定"
            },
            "overlay": {
                "note": "遊戲內覆蓋層（依賴 gfx）"
            },
            "vfd": {
                "note": "VFD 副屏與轉發"
            },
            "screenresize": {
                "note": "畫面縮放（依賴 gfx）"
            },
            "chuniio-mux": {
                "note": "chuniio-mux 多 DLL 掛載清單"
            },
            "brokenithm": {
                "note": "Brokenithm Android / iOS USB / 內建 Web 面板"
            },
            "ewf": {
                "note": "寫盤虛擬化"
            },
            "chunicontroller": {
                "note": "chunicontroller.dll 控制器附加設定"
            },
            "led": {
                "note": "原生 LED 板開關"
            },
            "ir": {
                "note": "獨立 AIR 光束按鍵"
            },
            "slider": {
                "note": "觸控條按鍵映射"
            }
        },
        "fields": {
            "log": {
                "file": {
                    "label": "寫入檔案日誌",
                    "description": "預設開啟。設為 0 可關閉 log_inject_*.txt 與崩潰日誌檔案輸出。"
                },
                "dir": {
                    "label": "日誌目錄",
                    "description": "可選的日誌輸出目錄。可以填其他磁碟或其他資料夾，留空則寫到預設位置。"
                }
            },
            "vfs": {
                "enable": {
                    "label": "啟用"
                },
                "amfs": {
                    "description": "包含 ICF1 與 ICF2 的路徑"
                },
                "option": {
                    "description": "包含遊戲更新包（Axxx 目錄）的路徑"
                },
                "appdata": {
                    "description": "遊戲臨時資料目錄，任意空白目錄即可（和 Windows 的 %APPDATA% 無關）。"
                }
            },
            "epay": {
                "enable": {
                    "label": "啟用電子支付相容",
                    "description": "模擬 Thinca / E-Money 環境，預設關閉。"
                },
                "hook": {
                    "label": "Hook 支付 DLL",
                    "description": "攔截 ThincaPayment.dll 並回傳最小相容實作。"
                }
            },
            "dns": {
                "default": {
                    "label": "預設服務地址",
                    "description": "設定網路服務地址。預設的 127.0.0.1 不可用。"
                },
                "startup": {
                    "label": "startup 伺服器地址",
                    "description": "部分網路服務有獨立的 startup 地址"
                },
                "billing": {
                    "label": "billing 伺服器地址"
                },
                "aimedb": {
                    "label": "aimedb 伺服器地址"
                },
                "replaceHost": {
                    "label": "替換 HTTP Host",
                    "description": "部分網路服務要求開啟這個選項才能連線"
                }
            },
            "netenv": {
                "enable": {
                    "label": "啟用"
                },
                "addrSuffix": {
                    "label": "本機 IP 後綴",
                    "description": "本機 IP 位址最後一段。需要配合 keychip 的 subnet 使用，例如 keychip 的 subnet 是 192.168.32.0，這裡填 11 就代表完整 IP 是 192.168.32.11。"
                },
                "routerSuffix": {
                    "label": "路由 IP 後綴",
                    "description": "路由 IP 的最後一段"
                }
            },
            "keychip": {
                "enable": {
                    "label": "啟用"
                },
                "id": {
                    "label": "狗號",
                    "description": "部分網路會驗證 Keychip ID，請在這裡填寫正確的 Keychip ID。"
                },
                "gameId": {
                    "label": "遊戲 ID"
                },
                "platformId": {
                    "label": "平台 ID"
                },
                "region": {
                    "label": "加密狗地區"
                },
                "subnet": {
                    "label": "網段",
                    "description": "加密狗設定的允許網段。如果你關閉 netenv，則必須改成你目前區域網路 IP 的實際網段，否則遊戲可能無法通過檢查。"
                },
                "billingCa": {
                    "label": "billing 憑證路徑"
                },
                "billingPub": {
                    "label": "billing 公鑰路徑"
                }
            },
            "gfx": {
                "enable": {
                    "label": "啟用",
                    "description": "下方功能依賴 gfx hook 啟用。"
                },
                "windowed": {
                    "label": "視窗化",
                    "description": "強制讓遊戲以視窗模式運行。",
                    "disabledReason": "啟用 borderless_windowed 時此項無效。"
                },
                "framed": {
                    "label": "加入邊框",
                    "description": "在視窗模式下加入邊框。",
                    "disabledReason": "啟用 borderless_windowed 時此項無效。"
                },
                "monitor": {
                    "label": "指定顯示器",
                    "description": "選擇遊戲運行的顯示器（僅在全螢幕下生效，0=主顯示器）。"
                },
                "resizable": {
                    "label": "視窗可調整大小",
                    "description": "強制讓遊戲視窗可調整大小。開啟後會依顯示器解析度不同，可能消耗更多顯示記憶體。"
                },
                "borderless_windowed": {
                    "label": "全螢幕無邊框視窗",
                    "description": "以全螢幕無邊框視窗模式運行。開啟後遊戲仍以 1080p 渲染，再縮放到全螢幕，可搭配 [screenresize] 模組使用。"
                },
                "force_d3d9ex": {
                    "label": "強制使用 d3d9ex",
                    "description": "以 d3d9ex 模式初始化。"
                },
                "force_d3d9ex_flipex": {
                    "description": "透過 Flipex 在全螢幕無邊框模式下繞過 DWM 合成，可略微降低延遲。需要啟用 force_d3d9ex。"
                },
                "dxvk": {
                    "description": "如果你想用 Vulkan 運行，這裡會載入重新命名的 DXVK D3D9 執行庫，而不是系統 d3d9.dll。除非你真的要走 Vulkan，否則建議保持停用。"
                },
                "dxvk_d3d9": {
                    "description": "指定重新命名後的 DXVK D3D9 DLL 路徑，例如 d3d9_dxvk.dll。"
                }
            },
            "overlay": {
                "enable": {
                    "label": "啟用",
                    "description": "是否啟用 ImGui Overlay。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "toggleKey": {
                    "label": "切換快捷鍵",
                    "description": "切換顯示 Overlay 的快捷鍵，預設 0x7B = F12。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "showFps": {
                    "label": "顯示 FPS",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "showStatus": {
                    "label": "顯示狀態",
                    "disabledReason": "gfx.enable=0 時不可用。"
                }
            },
            "screenresize": {
                "enable": {
                    "label": "啟用",
                    "description": "是否啟用畫面縮放功能，支援縮放、平移等，適合在手台大小和螢幕不一致時使用。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "toggleKey": {
                    "label": "切換快捷鍵",
                    "description": "遊戲中切換畫面縮放的快捷鍵，預設 0 = 停用 / 未設定。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "keepAspect": {
                    "label": "保持比例",
                    "description": "等比例縮放，scaleX 與 scaleY 會保持一致。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "scaleX": {
                    "label": "水平縮放",
                    "description": "縮放率：> 1.0 為放大，< 1.0 為縮小。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "scaleY": {
                    "label": "垂直縮放",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "offsetX": {
                    "label": "水平偏移",
                    "description": "畫面平移量（以像素為單位）。",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "offsetY": {
                    "label": "垂直偏移",
                    "disabledReason": "gfx.enable=0 時不可用。"
                },
                "linearFilter": {
                    "label": "平滑過濾",
                    "description": "平滑縮放",
                    "disabledReason": "gfx.enable=0 時不可用。"
                }
            },
            "gpio": {
                "enable": {
                    "label": "啟用"
                },
                "displayModeProfile": {
                    "label": "顯示模式預設",
                    "description": "一鍵套用常用組合設定，會同時修改 dipsw2 與 dipsw3。dipsw2 和 dipsw3 配錯時遊戲會直接退出。如果 120Hz 有問題，請先改成 60Hz 啟動後再慢慢排查。"
                },
                "dipsw1": {
                    "label": "dipsw1",
                    "description": "NetInstall 類型：0=客戶端，1=伺服器。"
                },
                "dipsw2": {
                    "label": "dipsw2",
                    "description": "顯示器類型：0=120fps，1=60fps。dipsw2 和 dipsw3 配錯了遊戲會直接退出。如果 120Hz 有問題，請先改成 60Hz 啟動再慢慢排查。"
                },
                "dipsw3": {
                    "label": "dipsw3",
                    "description": "Aime 讀卡器硬體類型：0=sp（新框），1=cvt（舊框）。dipsw2 和 dipsw3 配錯了遊戲會直接退出。如果 120Hz 有問題，請先改成 60Hz 啟動再慢慢排查。"
                },
                "systemCompat": {
                    "label": "同步輸出到 [system]",
                    "description": "匯出時把 gpio 裡的 dipsw 也寫一份到 [system]，相容其他人製作的 segatools。"
                }
            },
            "io3": {
                "enable": {
                    "label": "啟用"
                },
                "irModeProfile": {
                    "label": "AIR 輸入模式",
                    "description": "預設為一體式 AIR（空白鍵）。如果你的控制器需要使用鍵盤輸出 AIR，請在這裡切換模式。"
                },
                "ir": {
                    "description": "一體式 AIR 感應鍵，範例設定預設為 Space(0x20)。若使用獨立 AIR 光束，這裡必須設為 0。",
                    "disabledReason": "獨立 AIR 光束模式已啟用，請讓 [io3] ir 保持為 0。"
                }
            },
            "aimeio": {
                "path": {
                    "label": "路徑",
                    "description": "若你要指定自訂 aimeio.dll，請在這裡填路徑，並記得把 [aime] 的 [enable] 打開。"
                },
                "dllMux": {
                    "label": "額外掛載 DLL",
                    "description": "可額外掛載更多 aimeio [ path1|path2|path3 ]。"
                },
                "serverUrl": {
                    "label": "伺服器 URL"
                },
                "reportUrl": {
                    "label": "回報 URL"
                },
                "brightness": {
                    "label": "亮度"
                },
                "logLevel": {
                    "label": "日誌等級"
                }
            },
            "aime": {
                "enable": {
                    "label": "啟用",
                    "description": "指定是否啟用 Aime 模擬。1=使用 Aime 模擬，包括鍵盤刷卡與自訂 Aime ID（YubiDeck / DASI、HINATA Aimeio 等）；0=使用串口讀卡器（包含實機讀卡器與 HINATA Native 模式等）。"
                },
                "aimePath": {
                    "label": "虛擬 Aime 卡路徑"
                },
                "aimeGen": {
                    "label": "自動產生 Aime",
                    "description": "當 Aime、Felica、Mifare 卡檔都不存在時，優先自動產生一張隨機 Aime 卡，且會先於 felicaGen 生效。"
                },
                "felicaPath": {
                    "label": "虛擬 Felica 卡路徑"
                },
                "felicaGen": {
                    "label": "是否自動產生 Felica",
                    "description": "當沒有任何可用卡檔且 aimeGen 關閉時，自動產生一張隨機 Felica 卡作為後備。"
                },
                "ledBroadcast": {
                    "label": "讀卡器燈光區域網路廣播",
                    "description": "預設啟用（1）。透過區域網路 UDP 40121 廣播讀卡器 LED 顏色，供 AM Card Toolbox / Brokenithm-iOS 同步燈光；設為 0 可關閉廣播。"
                },
                "scan": {
                    "label": "模擬刷卡按鍵",
                    "description": "按住時模擬刷卡。"
                },
                "fwVersion": {
                    "label": "讀卡器韌體版本",
                    "description": "可選覆蓋回傳給遊戲的讀卡器韌體版本位元組。留空時會先沿用 aimeio 提供的值，沒有的話再回退到內建預設值；支援十進位或帶 0x 前綴的十六進位。"
                },
                "hwVersion": {
                    "label": "讀卡器硬體版本",
                    "description": "可選覆蓋回傳給遊戲的讀卡器硬體版本字串。留空時會先沿用 aimeio 提供的值，沒有的話再回退到內建預設值。"
                }
            },
            "io4": {
                "enable": {
                    "label": "啟用",
                    "description": "如果你使用原生 IO4 / 官方控制器模式，請設為 0 以關閉軟體 IO4 模擬。"
                },
                "foreground": {
                    "label": "僅前景輸入",
                    "description": "只在遊戲視窗位於前景時啟用 IO4 輸入，切到背景後會保持當前輸入狀態。"
                },
                "foregroundKeyboardOnly": {
                    "label": "背景僅屏蔽鍵盤按鍵",
                    "description": "需搭配僅前景輸入使用。開啟後切到背景時不會凍結設備輸入，只會屏蔽鍵盤按鍵（包含 test/service/coin 與鍵盤 slider）。"
                }
            },
            "vfd": {
                "enable": {
                    "label": "啟用 VFD",
                    "description": "啟用機台 VFD 副屏協議模擬與轉發。"
                },
                "redirect": {
                    "label": "轉發到串口",
                    "description": "0 表示不轉發。填 COM 號可把 VFD 資料轉發到真實設備。"
                },
                "utfConversion": {
                    "label": "文字轉 UTF-8 顯示",
                    "description": "按目前編碼把 VFD 文字轉成可讀字元，方便 overlay 與日誌查看。"
                }
            },
            "chuniio": {
                "path": {
                    "label": "路徑",
                    "description": "可在這裡指定你要用的自訂 DLL。預設的 chuniio-mux.dll 會自動掛載所有 DLL，可同時使用鍵盤與各種手台。選用 chuniio-mux.dll 後，請在下面的 [chuniio-mux] 區塊填入要掛載的子 DLL。"
                }
            },
            "chunicontroller": {
                "side_random": {
                    "description": "偵測到 AIR 動作時隨機側燈顏色。1=左右各自隨機，2=左右同色隨機。"
                },
                "real_led": {
                    "description": "允許遊戲直接控制控制器側燈，與 [zhousensor] 的固定 RGB 設定互斥。"
                }
            },
            "brokenithm": {
                "udp": {
                    "label": "啟用 UDP 輸入",
                    "description": "給 Brokenithm Android 與其他相容這套 UDP 協議的程式使用，預設啟用。"
                },
                "udpPort": {
                    "label": "UDP 埠",
                    "description": "UDP 輸入橋監聽埠，預設為 52468。"
                },
                "ios": {
                    "label": "啟用 iOS USB 輸入",
                    "description": "給 Brokenithm Panel 的 iOS USB 模式使用。需要帶 libimobiledevice 支援的 brokenithm.dll。"
                },
                "webServer": {
                    "label": "啟用內建 Web 面板",
                    "description": "讓 brokenithm.dll 自己提供瀏覽器用的輸入頁面，預設關閉，不再需要另外找網頁伺服器。"
                },
                "port": {
                    "label": "Web 面板埠",
                    "description": "內建 Web 面板監聽的 TCP 埠，預設為 4420。"
                },
                "bindLocalOnly": {
                    "label": "僅綁定本機位址",
                    "description": "可選安全加固開關。預設關閉（0，監聽區域網路介面方便手機存取）；設為 1 時僅綁定 127.0.0.1，只允許本機存取。"
                }
            },
            "led": {
                "enable": {
                    "label": "啟用",
                    "description": "如果你使用串口連接的原生 LED 板，請設為 0。"
                }
            },
            "ir": {
                "enable": {
                    "label": "啟用",
                    "description": "啟用獨立 AIR 光束輸入。依範例設定，啟用後通常需要把 [io3] ir 設為 0。"
                },
                "ir6": {
                    "description": "獨立 AIR 6 號光束按鍵"
                },
                "ir5": {
                    "description": "獨立 AIR 5 號光束按鍵"
                },
                "ir4": {
                    "description": "獨立 AIR 4 號光束按鍵"
                },
                "ir3": {
                    "description": "獨立 AIR 3 號光束按鍵"
                },
                "ir2": {
                    "description": "獨立 AIR 2 號光束按鍵"
                },
                "ir1": {
                    "description": "獨立 AIR 1 號光束按鍵"
                }
            },
            "zhousensor": {
                "sideColorProfile": {
                    "label": "側燈顏色",
                    "description": "在這裡選顏色即可同步 side_red / side_green / side_blue。"
                },
                "side_red": {
                    "label": "紅"
                },
                "side_green": {
                    "label": "綠"
                },
                "side_blue": {
                    "label": "藍"
                },
                "real_aime": {
                    "label": "讀取真實 Aime 卡號",
                    "description": "僅限 YubiDeck (DASI) 內建讀卡器使用。"
                }
            },
            "slider": {
                "enable": {
                    "label": "啟用",
                    "description": "使用原生控制器模式時，可設為 0 以關閉軟體滑條模擬。"
                }
            },
            "ewf": {
                "enable": {
                    "label": "啟用寫盤虛擬化",
                    "description": "把部分寫盤行為虛擬化到記憶體中，預設關閉。"
                },
                "full": {
                    "label": "虛擬化整個 C 碟",
                    "description": "僅在明確需要時開啟，風險和副作用都更高。"
                }
            }
        }
    },
    "zhHk": {
        "sections": {
            "log": {
                "note": "日誌輸出"
            },
            "vfs": {
                "note": "設定遊戲資料目錄"
            },
            "epay": {
                "note": "電子支付兼容"
            },
            "dns": {
                "note": "設定遊戲連線嘅網絡服務"
            },
            "netenv": {
                "note": "模擬網絡環境（部分遊戲依賴特定網段，建議開啟）"
            },
            "keychip": {
                "note": "Keychip 設定"
            },
            "gfx": {
                "note": "圖形設定"
            },
            "overlay": {
                "note": "遊戲內覆蓋層（依賴 gfx）"
            },
            "vfd": {
                "note": "VFD 副屏與轉發"
            },
            "screenresize": {
                "note": "畫面縮放（依賴 gfx）"
            },
            "chuniio-mux": {
                "note": "chuniio-mux 多 DLL 掛載清單"
            },
            "brokenithm": {
                "note": "Brokenithm Android / iOS USB / 內置 Web 面板"
            },
            "ewf": {
                "note": "寫盤虛擬化"
            },
            "chunicontroller": {
                "note": "chunicontroller.dll 控制器附加設定"
            },
            "led": {
                "note": "原生 LED 板開關"
            },
            "ir": {
                "note": "獨立 AIR 光束按鍵"
            },
            "slider": {
                "note": "觸摸條按鍵映射"
            }
        },
        "fields": {
            "log": {
                "file": {
                    "label": "寫入檔案日誌",
                    "description": "預設開啟。設為 0 可以關閉 log_inject_*.txt 同崩潰日誌檔案輸出。"
                },
                "dir": {
                    "label": "日誌目錄",
                    "description": "可選日誌輸出目錄。可以填其他磁碟或其他資料夾，留空就會寫到預設位置。"
                }
            },
            "vfs": {
                "enable": {
                    "label": "啟用"
                },
                "amfs": {
                    "description": "包含 ICF1 同 ICF2 嘅路徑"
                },
                "option": {
                    "description": "包含遊戲更新包（Axxx 目錄）嘅路徑"
                },
                "appdata": {
                    "description": "遊戲臨時資料目錄，任何空白資料夾都可以（同 Windows 嘅 %APPDATA% 無關）。"
                }
            },
            "epay": {
                "enable": {
                    "label": "啟用電子支付兼容",
                    "description": "模擬 Thinca / E-Money 環境，預設關閉。"
                },
                "hook": {
                    "label": "Hook 支付 DLL",
                    "description": "攔截 ThincaPayment.dll 並回傳最小兼容實作。"
                }
            },
            "dns": {
                "default": {
                    "label": "預設服務地址",
                    "description": "設定網絡服務地址。預設嘅 127.0.0.1 唔可以用。"
                },
                "startup": {
                    "label": "startup 伺服器地址",
                    "description": "部分網絡服務有獨立嘅 startup 地址"
                },
                "billing": {
                    "label": "billing 伺服器地址"
                },
                "aimedb": {
                    "label": "aimedb 伺服器地址"
                },
                "replaceHost": {
                    "label": "替換 HTTP Host",
                    "description": "部分網絡服務要開呢個選項先連到。"
                }
            },
            "netenv": {
                "enable": {
                    "label": "啟用"
                },
                "addrSuffix": {
                    "label": "本機 IP 後綴",
                    "description": "本機 IP 位址最後一段，要配合 keychip 嘅 subnet 一齊用。例如 keychip 嘅 subnet 係 192.168.32.0，呢度填 11 就代表完整 IP 係 192.168.32.11。"
                },
                "routerSuffix": {
                    "label": "路由 IP 後綴",
                    "description": "路由 IP 嘅最後一段"
                }
            },
            "keychip": {
                "enable": {
                    "label": "啟用"
                },
                "id": {
                    "label": "狗號",
                    "description": "部分網絡會驗證 Keychip ID，請喺呢度填返正確嘅 Keychip ID。"
                },
                "gameId": {
                    "label": "遊戲 ID"
                },
                "platformId": {
                    "label": "平台 ID"
                },
                "region": {
                    "label": "加密狗地區"
                },
                "subnet": {
                    "label": "網段",
                    "description": "加密狗設定嘅允許網段。如果你關閉 netenv，就一定要改成你而家區域網路 IP 嘅實際網段，否則遊戲可能過唔到檢查。"
                },
                "billingCa": {
                    "label": "billing 證書路徑"
                },
                "billingPub": {
                    "label": "billing 公鑰路徑"
                }
            },
            "gfx": {
                "enable": {
                    "label": "啟用",
                    "description": "下面功能要開咗 gfx hook 先用到。"
                },
                "windowed": {
                    "label": "視窗化",
                    "description": "強制令遊戲用視窗模式運行。",
                    "disabledReason": "開咗 borderless_windowed 呢項就無效。"
                },
                "framed": {
                    "label": "加邊框",
                    "description": "喺視窗模式下加邊框。",
                    "disabledReason": "開咗 borderless_windowed 呢項就無效。"
                },
                "monitor": {
                    "label": "指定顯示器",
                    "description": "選擇遊戲運行嘅顯示器（只喺全螢幕模式生效，0=主顯示器）。"
                },
                "resizable": {
                    "label": "視窗可調整大小",
                    "description": "強制令遊戲視窗可以調整大小。開咗之後會按顯示器解像度唔同，可能食更多顯示記憶體。"
                },
                "borderless_windowed": {
                    "label": "全螢幕無邊框視窗",
                    "description": "以全螢幕無邊框視窗模式運行。開咗之後遊戲仍然會用 1080p 渲染，再放到全螢幕，可以配合 [screenresize] 模組用。"
                },
                "force_d3d9ex": {
                    "label": "強制使用 d3d9ex",
                    "description": "以 d3d9ex 模式初始化。"
                },
                "force_d3d9ex_flipex": {
                    "description": "透過 Flipex 喺全螢幕無邊框模式底下繞過 DWM 合成，可以稍為減低延遲。要先開 force_d3d9ex。"
                },
                "dxvk": {
                    "description": "如果你想用 Vulkan 運行，呢度會載入改咗名嘅 DXVK D3D9 執行庫，唔會用系統 d3d9.dll。除非你真係要走 Vulkan，否則建議保持停用。"
                },
                "dxvk_d3d9": {
                    "description": "指定改名後 DXVK D3D9 DLL 嘅路徑，例如 d3d9_dxvk.dll。"
                }
            },
            "overlay": {
                "enable": {
                    "label": "啟用",
                    "description": "係咪啟用 ImGui Overlay。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "toggleKey": {
                    "label": "切換快捷鍵",
                    "description": "切換 Overlay 顯示嘅快捷鍵，預設 0x7B = F12。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "showFps": {
                    "label": "顯示 FPS",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "showStatus": {
                    "label": "顯示狀態",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                }
            },
            "screenresize": {
                "enable": {
                    "label": "啟用",
                    "description": "係咪啟用畫面縮放功能，支援縮放、平移等等，適合手台大小同螢幕唔一致嗰陣用。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "toggleKey": {
                    "label": "切換快捷鍵",
                    "description": "遊戲入面切換畫面縮放嘅快捷鍵，預設 0 = 停用 / 未設定。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "keepAspect": {
                    "label": "保持比例",
                    "description": "等比例縮放，scaleX 同 scaleY 會保持一致。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "scaleX": {
                    "label": "水平縮放",
                    "description": "縮放率：> 1.0 係放大，< 1.0 係縮細。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "scaleY": {
                    "label": "垂直縮放",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "offsetX": {
                    "label": "水平偏移",
                    "description": "畫面平移量（以像素計）。",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "offsetY": {
                    "label": "垂直偏移",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                },
                "linearFilter": {
                    "label": "平滑過濾",
                    "description": "平滑縮放",
                    "disabledReason": "gfx.enable=0 時唔可用。"
                }
            },
            "gpio": {
                "enable": {
                    "label": "啟用"
                },
                "displayModeProfile": {
                    "label": "顯示模式預設",
                    "description": "一鍵套用常用組合設定，會同時修改 dipsw2 同 dipsw3。dipsw2 同 dipsw3 配錯咗遊戲會直接退出。如果 120Hz 有問題，請先改做 60Hz 開遊戲，再慢慢排查。"
                },
                "dipsw1": {
                    "label": "dipsw1",
                    "description": "NetInstall 類型：0=客戶端，1=伺服器。"
                },
                "dipsw2": {
                    "label": "dipsw2",
                    "description": "顯示器類型：0=120fps，1=60fps。dipsw2 同 dipsw3 配錯咗遊戲會直接退出。如果 120Hz 有問題，請先改做 60Hz 開遊戲再慢慢排查。"
                },
                "dipsw3": {
                    "label": "dipsw3",
                    "description": "Aime 讀卡器硬件類型：0=sp（新框），1=cvt（舊框）。dipsw2 同 dipsw3 配錯咗遊戲會直接退出。如果 120Hz 有問題，請先改做 60Hz 開遊戲再慢慢排查。"
                },
                "systemCompat": {
                    "label": "同步輸出到 [system]",
                    "description": "匯出時將 gpio 入面嘅 dipsw 都寫一份去 [system]，兼容其他人整嘅 segatools。"
                }
            },
            "io3": {
                "enable": {
                    "label": "啟用"
                },
                "irModeProfile": {
                    "label": "AIR 輸入模式",
                    "description": "預設係一體式 AIR（空白鍵）。如果你個控制器要用鍵盤輸出 AIR，就喺呢度切換模式。"
                },
                "ir": {
                    "description": "一體式 AIR 感應鍵，範例設定預設係 Space(0x20)。如果用獨立 AIR 光束，呢度一定要設做 0。",
                    "disabledReason": "獨立 AIR 光束模式已啟用，請保持 [io3] ir 為 0。"
                }
            },
            "aimeio": {
                "path": {
                    "label": "路徑",
                    "description": "如果你要指定自訂 aimeio.dll，就喺呢度填路徑，記得同時開返 [aime] 嘅 [enable]。"
                },
                "dllMux": {
                    "label": "額外掛載 DLL",
                    "description": "可以另外掛多幾個 aimeio [ path1|path2|path3 ]。"
                },
                "serverUrl": {
                    "label": "伺服器 URL"
                },
                "reportUrl": {
                    "label": "上報 URL"
                },
                "brightness": {
                    "label": "亮度"
                },
                "logLevel": {
                    "label": "日誌級別"
                }
            },
            "aime": {
                "enable": {
                    "label": "啟用",
                    "description": "指定係咪啟用 Aime 模擬。1=用 Aime 模擬，包括鍵盤刷卡同自訂 Aime ID（YubiDeck / DASI、HINATA Aimeio 等）；0=用串口讀卡器（包括實機讀卡器同 HINATA Native 模式等等）。"
                },
                "aimePath": {
                    "label": "虛擬 Aime 卡路徑"
                },
                "aimeGen": {
                    "label": "自動產生 Aime",
                    "description": "當 Aime、Felica、Mifare 卡檔都唔存在時，會優先自動產生一張隨機 Aime 卡，而且會先過 felicaGen 生效。"
                },
                "felicaPath": {
                    "label": "虛擬 Felica 卡路徑"
                },
                "felicaGen": {
                    "label": "係咪自動產生 Felica",
                    "description": "當冇任何可用卡檔而且 aimeGen 關咗時，會自動產生一張隨機 Felica 卡做後備。"
                },
                "ledBroadcast": {
                    "label": "讀卡器燈光區域網廣播",
                    "description": "預設開啟（1）。透過區域網 UDP 40121 廣播讀卡器 LED 顏色，畀 AM Card Toolbox / Brokenithm-iOS 同步燈光；設做 0 可以關掉廣播。"
                },
                "scan": {
                    "label": "模擬刷卡按鍵",
                    "description": "撳住嗰陣會模擬刷卡。"
                },
                "fwVersion": {
                    "label": "讀卡器韌體版本",
                    "description": "可選覆蓋回傳畀遊戲嘅讀卡器韌體版本位元組。留空時會先沿用 aimeio 提供嘅值，冇嘅話再回退到內建預設值；支援十進位或者帶 0x 前綴嘅十六進位。"
                },
                "hwVersion": {
                    "label": "讀卡器硬件版本",
                    "description": "可選覆蓋回傳畀遊戲嘅讀卡器硬件版本字串。留空時會先沿用 aimeio 提供嘅值，冇嘅話再回退到內建預設值。"
                }
            },
            "io4": {
                "enable": {
                    "label": "啟用",
                    "description": "如果你用原生 IO4 / 官方控制器模式，請設做 0 去關掉軟件 IO4 模擬。"
                },
                "foreground": {
                    "label": "只限前景輸入",
                    "description": "只會喺遊戲視窗處於前景時啟用 IO4 輸入，切去背景之後會保持當前輸入狀態。"
                },
                "foregroundKeyboardOnly": {
                    "label": "背景只屏蔽鍵盤按鍵",
                    "description": "要配合只限前景輸入使用。開啟後切去背景時唔會凍結設備輸入，只會屏蔽鍵盤按鍵（包括 test/service/coin 同鍵盤 slider）。"
                }
            },
            "vfd": {
                "enable": {
                    "label": "啟用 VFD",
                    "description": "啟用機台 VFD 副屏協議模擬同轉發。"
                },
                "redirect": {
                    "label": "轉發到串口",
                    "description": "0 代表唔轉發。填 COM 號可以將 VFD 資料轉發去真實設備。"
                },
                "utfConversion": {
                    "label": "文字轉 UTF-8 顯示",
                    "description": "按目前編碼將 VFD 文字轉做可讀字元，方便 overlay 同日誌查看。"
                }
            },
            "chuniio": {
                "path": {
                    "label": "路徑",
                    "description": "可以喺呢度指定你要用嘅自訂 DLL。預設嘅 chuniio-mux.dll 會自動掛載所有 DLL，可以同時用鍵盤同各種手台。揀咗 chuniio-mux.dll 之後，請喺下面嘅 [chuniio-mux] 區塊填要掛載嘅子 DLL。"
                }
            },
            "chunicontroller": {
                "side_random": {
                    "description": "偵測到 AIR 動作時會隨機側燈顏色。1=左右各自隨機，2=左右同色隨機。"
                },
                "real_led": {
                    "description": "允許遊戲直接控制控制器側燈，會同 [zhousensor] 嘅固定 RGB 設定互斥。"
                }
            },
            "brokenithm": {
                "udp": {
                    "label": "啟用 UDP 輸入",
                    "description": "畀 Brokenithm Android 同其他兼容呢套 UDP 協議嘅程式使用，預設開啟。"
                },
                "udpPort": {
                    "label": "UDP 端口",
                    "description": "UDP 輸入橋監聽端口，預設係 52468。"
                },
                "ios": {
                    "label": "啟用 iOS USB 輸入",
                    "description": "畀 Brokenithm Panel 嘅 iOS USB 模式使用。需要帶 libimobiledevice 支援嘅 brokenithm.dll。"
                },
                "webServer": {
                    "label": "啟用內置 Web 面板",
                    "description": "等 brokenithm.dll 自己提供瀏覽器用嘅輸入頁面，預設關閉，唔需要另外搵 Web 伺服器。"
                },
                "port": {
                    "label": "Web 面板端口",
                    "description": "內置 Web 面板監聽嘅 TCP 端口，預設係 4420。"
                },
                "bindLocalOnly": {
                    "label": "只限綁定本機地址",
                    "description": "可選安全加固開關。預設關閉（0，監聽區域網介面方便手機連線）；設做 1 時只會綁定 127.0.0.1，淨係容許本機存取。"
                }
            },
            "led": {
                "enable": {
                    "label": "啟用",
                    "description": "如果你用串口連接嘅原生 LED 板，請設做 0。"
                }
            },
            "ir": {
                "enable": {
                    "label": "啟用",
                    "description": "啟用獨立 AIR 光束輸入。按範例設定，開咗之後通常要將 [io3] ir 設做 0。"
                },
                "ir6": {
                    "description": "獨立 AIR 6 號光束按鍵"
                },
                "ir5": {
                    "description": "獨立 AIR 5 號光束按鍵"
                },
                "ir4": {
                    "description": "獨立 AIR 4 號光束按鍵"
                },
                "ir3": {
                    "description": "獨立 AIR 3 號光束按鍵"
                },
                "ir2": {
                    "description": "獨立 AIR 2 號光束按鍵"
                },
                "ir1": {
                    "description": "獨立 AIR 1 號光束按鍵"
                }
            },
            "zhousensor": {
                "sideColorProfile": {
                    "label": "側燈顏色",
                    "description": "喺呢度揀顏色就會同步 side_red / side_green / side_blue。"
                },
                "side_red": {
                    "label": "紅"
                },
                "side_green": {
                    "label": "綠"
                },
                "side_blue": {
                    "label": "藍"
                },
                "real_aime": {
                    "label": "讀取真實 Aime 卡號",
                    "description": "只限 YubiDeck (DASI) 內建讀卡器使用。"
                }
            },
            "slider": {
                "enable": {
                    "label": "啟用",
                    "description": "使用原生控制器模式時，可以設做 0 去關閉軟件滑條模擬。"
                }
            },
            "ewf": {
                "enable": {
                    "label": "啟用寫盤虛擬化",
                    "description": "將部分寫盤行為虛擬化到記憶體入面，預設關閉。"
                },
                "full": {
                    "label": "虛擬化成個 C 盤",
                    "description": "只喺你明確需要時先開，風險同副作用都更高。"
                }
            }
        }
    }
};
