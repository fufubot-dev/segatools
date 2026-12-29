const I18N_PACKAGE = {
    ui: Object.fromEntries(Object.keys(UI_DICT.zh).map(key => [key, dictEntry(UI_DICT, key)])),
    wizard: localeTreeFromDict(WIZARD_DICT),
    schema: localeTreeFromDict(SCHEMA_DICT)
};

// 字段工厂：BASE_SCHEMA 中新增配置项时，尽量通过这里创建，便于统一维护。
const localeLabel = (zh, en) => makeLocaleEntry({
    zh,
    en,
    ja: zh ?? en ?? '',
    ko: zh ?? en ?? '',
    zhTw: zh ?? en ?? '',
    zhHk: zh ?? en ?? ''
});
const field = (section, key, zh, en, extra = {}) => ({
    section,
    key,
    label: localeLabel(zh, en),
    type: 'text',
    default: '',
    group: 'main',
    advanced: false,
    placeholder: EMPTY_LOCALE,
    description: EMPTY_LOCALE,
    options: [],
    compareAs: '',
    multipleKeys: false,
    ...extra
});

function isLocaleEntry(node) {
    if (!node || typeof node !== 'object' || Array.isArray(node)) return false;
    const keys = Object.keys(node);
    return keys.length > 0 && keys.every(key => LOCALE_IDS.includes(key));
}

function extractLocaleNode(node, lang) {
    if (Array.isArray(node)) {
        return node.map(item => extractLocaleNode(item, lang));
    }
    if (isLocaleEntry(node)) {
        return getLocalizedText(node, lang);
    }
    if (node && typeof node === 'object') {
        return Object.fromEntries(Object.entries(node).map(([key, value]) => [key, extractLocaleNode(value, lang)]));
    }
    return node;
}

// 运行时统一转换成“按语言分包”的结构，后续读取都从这个视角出发，
// 让维护方式更接近 zh-hk.json / ja.json 这种语言包。
const I18N_LOCALES = Object.fromEntries(LOCALE_IDS.map(lang => [lang, extractLocaleNode(I18N_PACKAGE, lang)]));
const INITIAL_LANG = detectInitialLanguage();
const INITIAL_URL_TEMPLATE = parseUrlTemplate();

function getLocaleBundle(lang = getCurrentLang()) {
    return I18N_LOCALES[lang] || I18N_LOCALES.en || {};
}

const RAW_FORMAT_DICT = {
    zh: [{value: 'ini', label: 'INI'}, {value: 'json', label: 'JSON'}],
    en: [{value: 'ini', label: 'INI'}, {value: 'json', label: 'JSON'}],
    ja: [{value: 'ini', label: 'INI'}, {value: 'json', label: 'JSON'}],
    ko: [{value: 'ini', label: 'INI'}, {value: 'json', label: 'JSON'}],
    zhTw: [{value: 'ini', label: 'INI'}, {value: 'json', label: 'JSON'}],
    zhHk: [{value: 'ini', label: 'INI'}, {value: 'json', label: 'JSON'}]
};
const COMMON_OPTION_DICT = {
    bool: {
        zh: [{value: '1', label: '1:启用'}, {value: '0', label: '0:禁用'}],
        en: [{value: '1', label: '1:Enabled'}, {value: '0', label: '0:Disabled'}],
        ja: [{value: '1', label: '1:有効'}, {value: '0', label: '0:無効'}],
        ko: [{value: '1', label: '1:사용'}, {value: '0', label: '0:비활성화'}],
        zhTw: [{value: '1', label: '1:啟用'}, {value: '0', label: '0:停用'}],
        zhHk: [{value: '1', label: '1:啟用'}, {value: '0', label: '0:停用'}]
    },
    yesNo: {
        zh: [{value: '1', label: '1:是'}, {value: '0', label: '0:否'}],
        en: [{value: '1', label: '1:Yes'}, {value: '0', label: '0:No'}],
        ja: [{value: '1', label: '1:はい'}, {value: '0', label: '0:いいえ'}],
        ko: [{value: '1', label: '1:예'}, {value: '0', label: '0:아니오'}],
        zhTw: [{value: '1', label: '1:是'}, {value: '0', label: '0:否'}],
        zhHk: [{value: '1', label: '1:係'}, {value: '0', label: '0:唔係'}]
    },
    region: {
        zh: [{value: '1', label: 'JPN'}, {value: '2', label: 'USA'}, {value: '4', label: 'Export'}, {value: '8', label: 'CHS'}],
        en: [{value: '1', label: 'JPN'}, {value: '2', label: 'USA'}, {value: '4', label: 'Export'}, {value: '8', label: 'China'}],
        ja: [{value: '1', label: 'JPN'}, {value: '2', label: 'USA'}, {value: '4', label: 'Export'}, {value: '8', label: 'China'}],
        ko: [{value: '1', label: 'JPN'}, {value: '2', label: 'USA'}, {value: '4', label: 'Export'}, {value: '8', label: 'China'}],
        zhTw: [{value: '1', label: 'JPN'}, {value: '2', label: 'USA'}, {value: '4', label: 'Export'}, {value: '8', label: 'CHS'}],
        zhHk: [{value: '1', label: 'JPN'}, {value: '2', label: 'USA'}, {value: '4', label: 'Export'}, {value: '8', label: 'CHS'}]
    }
};
const RAW_FORMAT_OPTIONS = () => localizedOptionsFromDict(RAW_FORMAT_DICT);

function getWizardOptions(kind, lang = getCurrentLang()) {
    const values = WIZARD_OPTION_VALUES[kind] || [];
    const bundle = (I18N_LOCALES[lang] || I18N_LOCALES.en || {}).wizard || {};
    const labels = bundle[kind] || {};
    return values.map(value => ({
        value,
        label: labels[value]?.label || value
    }));
}

const getSchemaSectionI18n = section => (((I18N_PACKAGE.schema || {}).sections || {})[section] || {});
const getSchemaFieldI18n = (section, key) => ((((I18N_PACKAGE.schema || {}).fields || {})[section] || {})[key] || {});
const sectionNote = section => getSchemaSectionI18n(section).note || null;

const fieldI18n = (section, key, zh, en, extra = {}) => {
    const meta = getSchemaFieldI18n(section, key);
    return field(section, key, zh, en, {
        ...extra,
        label: extra.label ?? meta.label ?? localeLabel(zh, en),
        placeholder: extra.placeholder ?? meta.placeholder ?? EMPTY_LOCALE,
        description: extra.description ?? meta.description ?? EMPTY_LOCALE,
        disabledReason: extra.disabledReason ?? meta.disabledReason,
        profiles: extra.profiles ?? meta.profiles,
        options: extra.options ?? meta.options ?? []
    });
};

const boolOptions = () => localizedOptionsFromDict(COMMON_OPTION_DICT.bool);
const yesNoOptions = () => localizedOptionsFromDict(COMMON_OPTION_DICT.yesNo);
const regionOptions = () => localizedOptionsFromDict(COMMON_OPTION_DICT.region);
// 折叠状态统一使用符号，避免额外维护展开/收起文案。
const COLLAPSED_SYMBOL = '▶';
const EXPANDED_SYMBOL = '▼';

// section 元数据：
// - order 控制显示顺序
// - note 统一从顶部 SCHEMA_I18N 读取，避免散落在 schema 内部。
const SECTION_META = {
    log: {order: 0.5, note: sectionNote('log')},
    vfs: {order: 1, note: sectionNote('vfs')},
    epay: {order: 2, note: sectionNote('epay'), advancedOnly: true},
    dns: {order: 3, note: sectionNote('dns')},
    netenv: {order: 4, note: sectionNote('netenv')},
    keychip: {order: 5, note: sectionNote('keychip')},
    gpio: {order: 6, note: null},
    system: {order: 6.5, note: null, advancedOnly: true},
    gfx: {order: 7, note: sectionNote('gfx')},
    overlay: {order: 8, note: sectionNote('overlay')},
    vfd: {order: 9, note: sectionNote('vfd'), advancedOnly: true},
    screenresize: {order: 10, note: sectionNote('screenresize')},
    brokenithm: {order: 10.5, note: sectionNote('brokenithm')},
    chuniio: {order: 11, note: null},
    'chuniio-mux': {order: 12, note: sectionNote('chuniio-mux')},
    chunicontroller: {order: 13, note: sectionNote('chunicontroller')},
    nativepassthrough: {order: 14, note: null},
    aimeio: {order: 15, note: null},
    aime: {order: 16, note: null},
    zhousensor: {order: 17, note: null},
    led: {order: 18, note: sectionNote('led')},
    io3: {order: 19, note: null},
    io4: {order: 20, note: null},
    ir: {order: 21, note: sectionNote('ir')},
    slider: {order: 22, note: sectionNote('slider')},
    ewf: {order: 23, note: sectionNote('ewf'), advancedOnly: true},
};

// section 内分组元数据：用于把同一 section 的字段拆成多个小栏目。
const GROUP_META = {
    main: {order: 1, labelKey: 'groupMain'},
    identity: {order: 2, labelKey: 'groupIdentity'},
    display: {order: 3, labelKey: 'groupDisplay'},
    experimental: {order: 4, labelKey: 'groupExperimental'},
    dns: {order: 5, labelKey: 'groupDns'},
    network: {order: 6, labelKey: 'groupNetwork'},
    path: {order: 7, labelKey: 'groupPath'},
    input: {order: 8, labelKey: 'groupInput'},
    switches: {order: 8, labelKey: 'groupSwitches'},
    ports: {order: 9, labelKey: 'groupPorts'},
    certificates: {order: 10, labelKey: 'groupCertificates'},
    card: {order: 11, labelKey: 'groupCard'},
    lighting: {order: 12, labelKey: 'groupLighting'},
    slider: {order: 13, labelKey: 'groupSlider'},
    list: {order: 14, labelKey: 'groupList'},
    hinata: {order: 15, labelKey: 'groupHinata'},
};

// 主配置模型：绝大多数普通配置项都在这里维护。
// 手动编辑时建议按 section / group 聚拢，避免同类配置散落。
const BASE_SCHEMA = [
    fieldI18n('log', 'file', 'file', 'file', {
        group: 'main',
        type: 'select',
        default: '1',
        options: yesNoOptions(),
        advanced: true
    }),
    fieldI18n('log', 'dir', 'dir', 'dir', {
        group: 'path',
        type: 'path',
        default: '',
        advanced: true,
        disabledWhen: values => !isEnabledValue(readValue(values, 'log', 'file'))
    }),

    fieldI18n('vfs', 'enable', '启用', 'Enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('vfs', 'amfs', 'amfs', 'amfs', {group: 'path', type: 'path', default: 'amfs'}),
    fieldI18n('vfs', 'option', 'option', 'option', {group: 'path', type: 'path', default: 'option'}),
    fieldI18n('vfs', 'appdata', 'appdata', 'appdata', {group: 'path', type: 'path', default: 'appdata'}),

    fieldI18n('epay', 'enable', '启用电子支付兼容', 'Enable e-money compatibility', {
        group: 'main',
        type: 'select',
        default: '0',
        options: boolOptions(),
    }),
    fieldI18n('epay', 'hook', 'Hook 支付 DLL', 'Hook payment DLL', {
        group: 'main',
        type: 'select',
        default: '1',
        options: yesNoOptions(),
        disabledWhen: values => !isEnabledValue(readValue(values, 'epay', 'enable'))
    }),

    fieldI18n('dns', 'default', '默认服务的地址', 'default', {group: 'dns', type: 'text', default: '127.0.0.1'}),
    fieldI18n('dns', 'startup', 'startup服务器地址', 'startup', {group: 'dns', type: 'text', default: ''}),
    fieldI18n('dns', 'router', 'router', 'router', {group: 'dns', type: 'text', default: '', advanced: true}),
    fieldI18n('dns', 'billing', 'billing服务器地址', 'billing', {group: 'dns', type: 'text', default: '', advanced: true}),
    fieldI18n('dns', 'aimedb', 'aimedb服务器地址', 'aimedb', {group: 'dns', type: 'text', default: '', advanced: true}),
    fieldI18n('dns', 'replaceHost', '替换HTTP Host', 'replaceHost', {group: 'network', type: 'select', default: '0', options: yesNoOptions()}),

    fieldI18n('netenv', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('netenv', 'addrSuffix', '本机IP后缀', 'addrSuffix', {group: 'network', type: 'number', default: '11', compareAs: 'number', step: '1'}),
    fieldI18n('netenv', 'routerSuffix', '路由IP后缀', 'routerSuffix', {group: 'network', type: 'number', default: '254', compareAs: 'number', step: '1'}),
    fieldI18n('netenv', 'macAddr', 'macAddr', 'macAddr', {group: 'network', type: 'text', default: '01:02:03:04:05:06', advanced: true}),

    fieldI18n('keychip', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('keychip', 'id', '狗号', 'keychip ID', {group: 'identity', type: 'text', default: 'A69E-01A88888888'}),
    fieldI18n('keychip', 'gameId', '游戏ID', 'gameId', {group: 'identity', type: 'text', default: '', advanced: true}),
    fieldI18n('keychip', 'platformId', '平台ID', 'platformId', {group: 'identity', type: 'text', default: '', advanced: true}),
    fieldI18n('keychip', 'region', '加密狗地区', 'region', {group: 'identity', type: 'select', default: '1', options: regionOptions(), advanced: true}),
    fieldI18n('keychip', 'systemFlag', 'systemFlag', 'systemFlag', {group: 'identity', type: 'text', default: '0x64', advanced: true}),
    fieldI18n('keychip', 'subnet', '网段', 'subnet', {group: 'network', type: 'text', default: '192.168.100.0'}),
    fieldI18n('keychip', 'billingCa', 'billing证书目录', 'billingCa', {group: 'certificates', type: 'path', default: 'DEVICE\\ca.crt', advanced: true}),
    fieldI18n('keychip', 'billingPub', 'billing公钥目录', 'billingPub', {group: 'certificates', type: 'path', default: 'DEVICE\\billing.pub', advanced: true}),

    fieldI18n('gfx', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('gfx', 'windowed', '窗口化', 'windowed', {group: 'display', type: 'select', default: '1', options: yesNoOptions(), disabledWhen: values => isEnabledValue(readValue(values, 'gfx', 'borderless_windowed'))}),
    fieldI18n('gfx', 'framed', '添加边框', 'framed', {group: 'display', type: 'select', default: '1', options: yesNoOptions(), disabledWhen: values => isEnabledValue(readValue(values, 'gfx', 'borderless_windowed'))}),
    fieldI18n('gfx', 'monitor', '指定显示器', 'monitor', {group: 'display', type: 'number', default: '0', compareAs: 'number', step: '1'}),
    fieldI18n('gfx', 'resizable', '窗口可调整大小', 'resizable', {group: 'display', type: 'select', default: '0', options: yesNoOptions()}),
    fieldI18n('gfx', 'borderless_windowed', '全屏窗口无边框', 'borderless_windowed', {group: 'display', type: 'select', default: '0', options: yesNoOptions()}),
    fieldI18n('gfx', 'force_d3d9ex', '强制使用d3d9ex', 'force_d3d9ex', {group: 'experimental', type: 'select', default: '0', options: yesNoOptions()}),
    fieldI18n('gfx', 'force_d3d9ex_flipex', 'force_d3d9ex_flipex', 'force_d3d9ex_flipex', {group: 'experimental', type: 'select', default: '0', options: yesNoOptions()}),
    fieldI18n('gfx', 'dxvk', 'dxvk', 'dxvk', {group: 'experimental', type: 'select', default: '0', options: yesNoOptions(), advanced: true}),
    fieldI18n('gfx', 'dxvk_d3d9', 'dxvk_d3d9', 'dxvk_d3d9', {group: 'experimental', type: 'path', default: 'd3d9_dxvk.dll', advanced: true}),


    fieldI18n('overlay', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '0', options: boolOptions(), disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('overlay', 'toggleKey', 'toggleKey', 'toggleKey', {group: 'input', type: 'key', default: '0x7B', disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('overlay', 'showFps', 'showFps', 'showFps', {group: 'display', type: 'select', default: '1', options: yesNoOptions(), disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('overlay', 'showStatus', 'showStatus', 'showStatus', {group: 'display', type: 'select', default: '1', options: yesNoOptions(), disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),

    fieldI18n('vfd', 'enable', '启用 VFD', 'Enable VFD', {
        group: 'main',
        type: 'select',
        default: '0',
        options: boolOptions(),
    }),
    fieldI18n('vfd', 'redirect', '转发到串口', 'Redirect to COM port', {
        group: 'ports',
        type: 'number',
        default: '0',
        compareAs: 'number',
        step: '1',
        disabledWhen: values => !isEnabledValue(readValue(values, 'vfd', 'enable'))
    }),
    fieldI18n('vfd', 'utfConversion', '文字转 UTF-8 显示', 'Convert text for display', {
        group: 'display',
        type: 'select',
        default: '0',
        options: yesNoOptions(),
        disabledWhen: values => !isEnabledValue(readValue(values, 'vfd', 'enable'))
    }),

    fieldI18n('screenresize', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '0', options: boolOptions(), disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'toggleKey', 'toggleKey', 'toggleKey', {group: 'input', type: 'key', default: '0', disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'keepAspect', 'keepAspect', 'keepAspect', {group: 'display', type: 'select', default: '1', options: yesNoOptions(), disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'scaleX', 'scaleX', 'scaleX', {group: 'display', type: 'number', default: '1', compareAs: 'number', step: '0.01', disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'scaleY', 'scaleY', 'scaleY', {group: 'display', type: 'number', default: '1', compareAs: 'number', step: '0.01', disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'offsetX', 'offsetX', 'offsetX', {group: 'display', type: 'number', default: '0', compareAs: 'number', step: '1', disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'offsetY', 'offsetY', 'offsetY', {group: 'display', type: 'number', default: '0', compareAs: 'number', step: '1', disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),
    fieldI18n('screenresize', 'linearFilter', 'linearFilter', 'linearFilter', {group: 'display', type: 'select', default: '1', options: yesNoOptions(), disabledWhen: values => !isEnabledValue(readValue(values, 'gfx', 'enable'))}),

    fieldI18n('brokenithm', 'udp', '启用 UDP 输入', 'Enable UDP input', {
        group: 'main',
        type: 'select',
        default: '1',
        options: boolOptions(),
    }),
    fieldI18n('brokenithm', 'udpPort', 'UDP 端口', 'UDP port', {
        group: 'ports',
        type: 'number',
        default: '52468',
        compareAs: 'number',
        step: '1',
        disabledWhen: values => !isEnabledValue(readValue(values, 'brokenithm', 'udp'))
    }),
    fieldI18n('brokenithm', 'ios', '启用 iOS USB 输入', 'Enable iOS USB input', {
        group: 'main',
        type: 'select',
        default: '1',
        options: boolOptions(),
    }),
    fieldI18n('brokenithm', 'webServer', '启用内置网页面板', 'Enable built-in web panel', {
        group: 'main',
        type: 'select',
        default: '0',
        options: boolOptions(),
    }),
    fieldI18n('brokenithm', 'port', '网页端口', 'Web panel port', {
        group: 'ports',
        type: 'number',
        default: '4420',
        compareAs: 'number',
        step: '1',
        disabledWhen: values => !isEnabledValue(readValue(values, 'brokenithm', 'webServer'))
    }),
    fieldI18n('brokenithm', 'bindLocalOnly', '仅绑定本机地址', 'Bind localhost only', {
        group: 'main',
        type: 'select',
        default: '0',
        options: yesNoOptions(),
        advanced: true,
    }),

    fieldI18n('gpio', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('gpio', 'dipsw1', 'dipsw1', 'dipsw1', {group: 'switches', type: 'select', default: '1', options: yesNoOptions()}),
    fieldI18n('gpio', 'dipsw2', 'dipsw2', 'dipsw2', {group: 'switches', type: 'select', default: '1', options: yesNoOptions()}),
    fieldI18n('gpio', 'dipsw3', 'dipsw3', 'dipsw3', {group: 'switches', type: 'select', default: '1', options: yesNoOptions()}),
    fieldI18n('gpio', 'displayModeProfile', '显示模式预设', 'Display mode profile', {
        group: 'switches',
        type: 'profile',
        fullRow: true,
        profiles: [
            {
                label: makeLocaleEntry({zh: '120Hz 模式', en: '120Hz mode', ja: '120Hz モード', ko: '120Hz 모드', zhTw: '120Hz 模式', zhHk: '120Hz 模式'}),
                values: {'gpio.dipsw2': '0', 'gpio.dipsw3': '0'}
            },
            {
                label: makeLocaleEntry({zh: '60Hz 模式', en: '60Hz mode', ja: '60Hz モード', ko: '60Hz 모드', zhTw: '60Hz 模式', zhHk: '60Hz 模式'}),
                values: {'gpio.dipsw2': '1', 'gpio.dipsw3': '1'}
            }
        ]
    }),
    fieldI18n('gpio', 'dipsw4', 'dipsw4', 'dipsw4', {group: 'switches', type: 'select', default: '0', options: yesNoOptions(), advanced: true}),
    fieldI18n('gpio', 'dipsw5', 'dipsw5', 'dipsw5', {group: 'switches', type: 'select', default: '0', options: yesNoOptions(), advanced: true}),
    fieldI18n('gpio', 'dipsw6', 'dipsw6', 'dipsw6', {group: 'switches', type: 'select', default: '0', options: yesNoOptions(), advanced: true}),
    fieldI18n('gpio', 'dipsw7', 'dipsw7', 'dipsw7', {group: 'switches', type: 'select', default: '0', options: yesNoOptions(), advanced: true}),
    fieldI18n('gpio', 'dipsw8', 'dipsw8', 'dipsw8', {group: 'switches', type: 'select', default: '0', options: yesNoOptions(), advanced: true}),
    fieldI18n('gpio', 'systemCompat', '兼容输出到 [system]', 'Mirror to [system]', {
        group: 'switches',
        type: 'select',
        default: '0',
        advanced: true,
        options: yesNoOptions(),
        exportSkip: true
    }),
    fieldI18n('aimeio', 'path', '路径', 'path', {
        group: 'main',
        type: 'path',
        default: 'aimeio-mux.dll',
        pathPresets: [
            {
                id: 'default',
                value: 'aimeio-mux.dll',
                label: makeLocaleEntry({zh: '默认 / 不额外挂 DLL', en: 'Default / no extra DLL', ja: '既定 / 追加 DLL なし', ko: '기본 / 추가 DLL 없음', zhTw: '預設 / 不額外掛 DLL', zhHk: '預設 / 唔額外掛 DLL'}),
                description: makeLocaleEntry({zh: '保持默认设置，不额外挂载 aimeio DLL。', en: 'Keep the default setup without an extra aimeio DLL.', ja: '既定設定のまま使い、追加の aimeio DLL は読み込みません。', ko: '기본 설정을 유지하고 추가 aimeio DLL 을 불러오지 않습니다.', zhTw: '保持預設設定，不額外掛載 aimeio DLL。', zhHk: '保持預設設定，唔額外掛載 aimeio DLL。'})
            },
            {
                id: 'aimeio',
                value: 'aimeio.dll',
                label: makeLocaleEntry({zh: 'aimeio.dll', en: 'aimeio.dll', ja: 'aimeio.dll', ko: 'aimeio.dll', zhTw: 'aimeio.dll', zhHk: 'aimeio.dll'}),
                description: makeLocaleEntry({zh: '使用通用 aimeio.dll，自行提供对应实现时可选。', en: 'Use the generic aimeio.dll when you want to provide your own aimeio implementation.', ja: '汎用 aimeio.dll を使います。独自の aimeio 実装を使いたい場合向けです。', ko: '범용 aimeio.dll 을 사용합니다. 직접 aimeio 구현을 넣을 때 선택하세요.', zhTw: '使用通用 aimeio.dll，想自行提供對應實作時可選。', zhHk: '使用通用 aimeio.dll，想自行提供對應實作時可揀。'})
            },
            {
                id: 'chunicontroller',
                value: 'chunicontroller.dll',
                label: makeLocaleEntry({zh: 'chunicontroller.dll', en: 'chunicontroller.dll', ja: 'chunicontroller.dll', ko: 'chunicontroller.dll', zhTw: 'chunicontroller.dll', zhHk: 'chunicontroller.dll'}),
                description: makeLocaleEntry({zh: '使用 chunicontroller.dll 提供的读卡器功能。YubiDeck / DASI 需要这项，其他控制器一般不需要。', en: 'Use the reader support provided by chunicontroller.dll. YubiDeck / DASI needs this; most other controllers do not.', ja: 'chunicontroller.dll のリーダー機能を使います。YubiDeck / DASI では必要ですが、他のコントローラーでは通常不要です。', ko: 'chunicontroller.dll 이 제공하는 리더 기능을 사용합니다. YubiDeck / DASI 에서는 필요하지만 다른 컨트롤러는 보통 필요 없습니다.', zhTw: '使用 chunicontroller.dll 提供的讀卡器功能。YubiDeck / DASI 需要這項，其他控制器通常不需要。', zhHk: '使用 chunicontroller.dll 提供嘅讀卡器功能。YubiDeck / DASI 需要呢項，其他控制器通常唔需要。'})
            },
            {
                id: 'hinata',
                value: 'aimeio_hinata.dll',
                label: makeLocaleEntry({zh: 'aimeio_hinata.dll', en: 'aimeio_hinata.dll', ja: 'aimeio_hinata.dll', ko: 'aimeio_hinata.dll', zhTw: 'aimeio_hinata.dll', zhHk: 'aimeio_hinata.dll'}),
                description: makeLocaleEntry({zh: '使用 Hinata IO 模式的 aimeio DLL。', en: 'Use the aimeio DLL for Hinata IO mode.', ja: 'Hinata IO モード用の aimeio DLL を使います。', ko: 'Hinata IO 모드용 aimeio DLL 을 사용합니다.', zhTw: '使用 Hinata IO 模式的 aimeio DLL。', zhHk: '使用 Hinata IO 模式嘅 aimeio DLL。'})
            }
        ]
    }),
    fieldI18n('aimeio', 'dllMux', 'dllMux', 'dllMux', {
        group: 'hinata',
        type: 'text',
        default: '',
        advanced: true,
        hiddenWhen: values => readValue(values, 'aimeio', 'path') !== 'aimeio_hinata.dll'
    }),

    fieldI18n('aimeio', 'serverUrl', 'serverUrl', 'serverUrl', {
        group: 'hinata',
        type: 'url',
        default: '',
        hiddenWhen: values => readValue(values, 'aimeio', 'path') !== 'aimeio_hinata.dll'
    }),
    fieldI18n('aimeio', 'reportUrl', 'reportUrl', 'reportUrl', {
        group: 'hinata',
        type: 'url',
        default: '',
        hiddenWhen: values => readValue(values, 'aimeio', 'path') !== 'aimeio_hinata.dll'
    }),
    fieldI18n('aimeio', 'brightness', 'brightness', 'brightness', {
        group: 'hinata',
        type: 'range',
        default: '255',
        compareAs: 'number',
        min: '0',
        max: '255',
        step: '1',
        hiddenWhen: values => readValue(values, 'aimeio', 'path') !== 'aimeio_hinata.dll'
    }),
    fieldI18n('aimeio', 'logLevel', 'logLevel', 'logLevel', {
        group: 'hinata',
        type: 'select',
        default: 'info',
        hiddenWhen: values => readValue(values, 'aimeio', 'path') !== 'aimeio_hinata.dll',
        options: [
            {value: 'info', label: localeLabel('info', 'info')},
            {value: 'debug', label: localeLabel('debug', 'debug')},
            {value: 'error', label: localeLabel('error', 'error')}
        ]
    }),

    fieldI18n('aime', 'enable', '读卡器模式', 'Reader mode', {
        group: 'main',
        type: 'select',
        default: '1',
        options: [
            {value: '1', label: localeLabel('1: 虚拟 / DLL', '1: Virtual / DLL')},
            {value: '2', label: localeLabel('2: 自动', '2: Auto')},
            {value: '0', label: localeLabel('0: 串口直通', '0: Native serial')},
        ],
        description: makeLocaleEntry({
            zh: '默认 1（虚拟 / DLL 读卡器）。可选模式 2 为自动检测：若 COM4 存在且可独占打开则直通真实串口，否则回退到虚拟 / DLL 读卡器；模式 0 为强制串口直通。',
            en: 'Default is 1 (virtual / DLL reader). Optional mode 2 auto-detects COM4: if COM4 exists and can be opened exclusively, passes through to native serial; otherwise falls back to the virtual / DLL reader path. Mode 0 forces native serial passthrough.'
        })
    }),
    fieldI18n('aime', 'aimePath', '虚拟Aime卡路径', 'aimePath', {group: 'path', type: 'path', default: 'DEVICE\\aime.txt', advanced: true}),
    fieldI18n('aime', 'felicaPath', '虚拟Felica卡路径', 'felicaPath', {group: 'path', type: 'path', default: 'DEVICE\\felica.txt', advanced: true}),
    fieldI18n('aime', 'aimeGen', '自动生成 Aime', 'Auto-generate Aime', {
        group: 'path',
        type: 'select',
        default: '0',
        options: yesNoOptions(),
        advanced: true,
    }),
    fieldI18n('aime', 'felicaGen', '是否自动生成Felica', 'felicaGen', {group: 'path', type: 'select', default: '1', options: yesNoOptions(), advanced: true}),
    fieldI18n('aime', 'ledBroadcast', '读卡器灯光局域网广播', 'LAN LED UDP broadcast', {
        group: 'main',
        type: 'select',
        default: '1',
        options: boolOptions(),
        advanced: true,
    }),
    fieldI18n('aime', 'scan', '模拟刷卡按键', 'scan', {group: 'input', type: 'key', default: '0x0D'}),
    fieldI18n('aime', 'fwVersion', 'fwVersion', 'fwVersion', {group: 'main', type: 'text', default: '', advanced: true}),
    fieldI18n('aime', 'hwVersion', 'hwVersion', 'hwVersion', {group: 'main', type: 'text', default: '', advanced: true}),

    fieldI18n('io4', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('io4', 'foreground', '仅前台输入', 'foreground only', {group: 'main', type: 'select', default: '0', options: yesNoOptions()}),
    fieldI18n('io4', 'foregroundKeyboardOnly', '后台仅屏蔽键盘按键', 'keyboard-only block in background', {
        group: 'main',
        type: 'select',
        default: '0',
        options: yesNoOptions(),
        disabledWhen: values => !isEnabledValue(readValue(values, 'io4', 'foreground'))
    }),
    fieldI18n('io4', 'passthrough', 'passthrough', 'passthrough', {
        group: 'main',
        type: 'select',
        default: '0',
        options: yesNoOptions(),
        advanced: true
    }),

    fieldI18n('nativepassthrough', 'enable', 'enable', 'enable', {
        group: 'main',
        type: 'select',
        default: '0',
        options: boolOptions(),
        advanced: true
    }),
    fieldI18n('nativepassthrough', 'sliderPort', 'sliderPort', 'sliderPort', {
        group: 'ports',
        type: 'text',
        default: '',
        advanced: true,
        disabledWhen: values => !isEnabledValue(readValue(values, 'nativepassthrough', 'enable'))
    }),

    fieldI18n('io3', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('io3', 'irModeProfile', 'AIR 输入模式', 'AIR input mode', {
        group: 'input',
        type: 'profile',
        fullRow: true,
        profiles: [
            {
                label: makeLocaleEntry({zh: '一体式 AIR', en: 'All-in-one AIR', ja: '一体型 AIR', ko: '일체형 AIR', zhTw: '一體式 AIR', zhHk: '一體式 AIR'}),
                values: {'io3.ir': '0x20', 'ir.enable': '0'}
            },
            {
                label: makeLocaleEntry({zh: '独立 AIR 光束', en: 'Individual AIR rays', ja: '個別 AIR レイ', ko: '개별 AIR 레이', zhTw: '獨立 AIR 光束', zhHk: '獨立 AIR 光束'}),
                values: {'io3.ir': '0', 'ir.enable': '1'}
            }
        ]
    }),
    fieldI18n('io3', 'test', 'test', 'test', {group: 'input', type: 'key', default: '0x31', multipleKeys: true}),
    fieldI18n('io3', 'service', 'service', 'service', {group: 'input', type: 'key', default: '0x32', multipleKeys: true}),
    fieldI18n('io3', 'coin', 'coin', 'coin', {group: 'input', type: 'key', default: '0x33|0x7D', multipleKeys: true}),
    fieldI18n('io3', 'ir', 'ir', 'ir', {group: 'input', type: 'key', default: '0x20', disabledWhen: values => isEnabledValue(readValue(values, 'ir', 'enable'))}),

    fieldI18n('chunicontroller', 'side_random', 'side_random', 'side_random', {
        group: 'lighting',
        type: 'select',
        default: '0',
        advanced: true,
        options: [
            {value: '0', label: makeLocaleEntry({zh: '0:关闭', en: '0:Disabled', ja: '0:無効', ko: '0:비활성화', zhTw: '0:關閉', zhHk: '0:關閉'})},
            {value: '1', label: makeLocaleEntry({zh: '1:左右随机', en: '1:Independent random', ja: '1:左右独立ランダム', ko: '1:좌우 독립 랜덤', zhTw: '1:左右隨機', zhHk: '1:左右隨機'})},
            {value: '2', label: makeLocaleEntry({zh: '2:同步随机', en: '2:Shared random', ja: '2:左右同色ランダム', ko: '2:동기 랜덤', zhTw: '2:同步隨機', zhHk: '2:同步隨機'})}
        ]
    }),
    fieldI18n('chunicontroller', 'real_led', 'real_led', 'real_led', {group: 'lighting', type: 'select', default: '1', options: yesNoOptions()}),

    fieldI18n('chuniio', 'path', '路径', 'path', {
        group: 'main',
        type: 'path',
        default: 'chuniio-mux.dll',
        pathPresets: [
            {
                id: 'mux',
                value: 'chuniio-mux.dll',
                label: makeLocaleEntry({zh: 'chuniio-mux.dll（默认）', en: 'chuniio-mux.dll (default)', ja: 'chuniio-mux.dll（既定）', ko: 'chuniio-mux.dll (기본)', zhTw: 'chuniio-mux.dll（預設）', zhHk: 'chuniio-mux.dll（預設）'}),
                description: makeLocaleEntry({zh: '默认的 chuniio-mux.dll 会自动挂载多个 IO DLL，可同时使用键盘和多种手台。', en: 'The default chuniio-mux.dll loads multiple IO DLLs automatically so keyboards and several controllers can work together.', ja: '既定の chuniio-mux.dll は複数の IO DLL を自動で読み込み、キーボードや複数コントローラーを同時に使えます。', ko: '기본 chuniio-mux.dll 은 여러 IO DLL 을 자동으로 불러와 키보드와 여러 컨트롤러를 함께 쓸 수 있습니다.', zhTw: '預設的 chuniio-mux.dll 會自動掛載多個 IO DLL，可同時使用鍵盤和多種手台。', zhHk: '預設嘅 chuniio-mux.dll 會自動掛載多個 IO DLL，可以同時用鍵盤同多種手台。'})
            },
            {
                id: 'chuniio',
                value: 'chuniio.dll',
                label: makeLocaleEntry({zh: 'chuniio.dll', en: 'chuniio.dll', ja: 'chuniio.dll', ko: 'chuniio.dll', zhTw: 'chuniio.dll', zhHk: 'chuniio.dll'}),
                description: makeLocaleEntry({zh: '使用单独的 chuniio.dll。只有明确知道自己要挂这个 DLL 时再选。', en: 'Use the standalone chuniio.dll. Pick this only when you explicitly want that DLL.', ja: '単体の chuniio.dll を使います。この DLL を明示的に使いたい場合のみ選んでください。', ko: '단독 chuniio.dll 을 사용합니다. 이 DLL 을 명확히 쓰고 싶을 때만 선택하세요.', zhTw: '使用單獨的 chuniio.dll，只有明確知道自己要掛這個 DLL 時再選。', zhHk: '使用單獨嘅 chuniio.dll，只有你明確知道自己要掛呢個 DLL 時先揀。'})
            },
            {
                id: 'chunicontroller',
                value: 'chunicontroller.dll',
                label: makeLocaleEntry({zh: 'chunicontroller.dll', en: 'chunicontroller.dll', ja: 'chunicontroller.dll', ko: 'chunicontroller.dll', zhTw: 'chunicontroller.dll', zhHk: 'chunicontroller.dll'}),
                description: makeLocaleEntry({zh: '直接使用 chunicontroller.dll。适合明确知道自己要走这条路线时使用。', en: 'Use chunicontroller.dll directly when you know this is the route you want.', ja: 'chunicontroller.dll を直接使います。この経路を明示的に使いたい場合向けです。', ko: 'chunicontroller.dll 을 직접 사용합니다. 이 경로를 명확히 쓸 때 선택하세요.', zhTw: '直接使用 chunicontroller.dll，適合明確知道自己要走這條路線時使用。', zhHk: '直接使用 chunicontroller.dll，適合你明確知道自己要走呢條路線時使用。'})
            },
            {
                id: 'brokenithm',
                value: 'brokenithm.dll',
                label: makeLocaleEntry({zh: 'brokenithm.dll', en: 'brokenithm.dll', ja: 'brokenithm.dll', ko: 'brokenithm.dll', zhTw: 'brokenithm.dll', zhHk: 'brokenithm.dll'}),
                description: makeLocaleEntry({zh: 'Brokenithm 走这条 DLL 路线时使用。', en: 'Use this when Brokenithm is running through its DLL route.', ja: 'Brokenithm を DLL 経由で使う場合に選びます。', ko: 'Brokenithm 을 DLL 경로로 사용할 때 선택합니다.', zhTw: 'Brokenithm 走這條 DLL 路線時使用。', zhHk: 'Brokenithm 走呢條 DLL 路線時使用。'})
            }
        ]
    }),

    fieldI18n('zhousensor', 'sideColorProfile', '侧灯颜色', 'Side light color', {
        group: 'lighting',
        type: 'profile',
        control: 'color',
        fullRow: true,
        advanced: true
    }),
    fieldI18n('zhousensor', 'side_red', 'side_red', 'side_red', {
        group: 'lighting',
        type: 'number',
        default: '0',
        compareAs: 'number',
        min: '0',
        max: '255',
        step: '1',
        advanced: true
    }),
    fieldI18n('zhousensor', 'side_green', 'side_green', 'side_green', {
        group: 'lighting',
        type: 'number',
        default: '255',
        compareAs: 'number',
        min: '0',
        max: '255',
        step: '1',
        advanced: true
    }),
    fieldI18n('zhousensor', 'side_blue', 'side_blue', 'side_blue', {
        group: 'lighting',
        type: 'number',
        default: '200',
        compareAs: 'number',
        min: '0',
        max: '255',
        step: '1',
        advanced: true
    }),
    fieldI18n('zhousensor', 'real_aime', 'real_aime', 'real_aime', {
        group: 'card',
        type: 'select',
        default: '1',
        options: boolOptions()
    }),

    fieldI18n('led', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions()}),
    fieldI18n('ir', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '0', options: boolOptions(), advanced: true}),
    fieldI18n('slider', 'enable', '启用', 'enable', {group: 'main', type: 'select', default: '1', options: boolOptions(), advanced: true}),

    fieldI18n('ewf', 'enable', '启用写盘虚拟化', 'Enable write virtualization', {
        group: 'main',
        type: 'select',
        default: '0',
        options: boolOptions(),
        advanced: true,
    }),
    fieldI18n('ewf', 'full', '虚拟化整个 C 盘', 'Virtualize whole C drive', {
        group: 'main',
        type: 'select',
        default: '0',
        options: yesNoOptions(),
        advanced: true,
        disabledWhen: values => !isEnabledValue(readValue(values, 'ewf', 'enable'))
    }),
];

// IR 重复字段：自动生成，避免手写 6 次。
const irFields = Array.from({length: 6}, (_, index) => {
    const ray = 6 - index;
    const defaults = {6: '0x39', 5: '0x38', 4: '0x37', 3: '0x36', 2: '0x35', 1: '0x34'};
    return field('ir', `ir${ray}`, `ir${ray}`, `ir${ray}`, {
        group: 'input',
        type: 'key',
        default: defaults[ray],
    });
});

// Slider 32 格字段：自动生成，编号与原始 ini 保持一致。
const sliderFields = Array.from({length: 32}, (_, index) => {
    const cell = 32 - index;
    return field('slider', `cell${cell}`, `cell${cell}`, `cell${cell}`, {
        group: 'slider',
        type: 'key',
        default: '',
    });
});

// 最终 schema：普通字段 + 自动生成字段。
const CONFIG_SCHEMA = [
    ...BASE_SCHEMA,
    ...irFields,
    ...sliderFields
];

// 列表型 section：适合“按需增加多行”的配置。
const DYNAMIC_LIST_SECTIONS = {
    'chuniio-mux': {
        prefix: 'dll',
        max: 16,
        defaultValues: ['chunicontroller.dll', 'nativepassthrough.dll', 'brokenithm.dll', 'chuniio.dll'],
        group: 'list'
    }
};

// 运行时状态：导入的数据、折叠状态、动态列表内容都集中放这里。
