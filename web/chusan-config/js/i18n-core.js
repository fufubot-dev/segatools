// 固定多语言包：所有通用界面文案统一维护在这里，仍然保留单文件可直接打开使用。
const LANGUAGE_META = [
    {id: 'zh', button: '中文', locale: 'zh-CN'},
    {id: 'en', button: 'English', locale: 'en'},
    {id: 'ja', button: '日本語', locale: 'ja'},
    {id: 'ko', button: '한국어', locale: 'ko'},
    {id: 'zhTw', button: '繁中', locale: 'zh-TW'},
    {id: 'zhHk', button: '粵語', locale: 'zh-HK'}
];

const makeLocaleEntry = values => ({
    zh: '',
    en: '',
    ja: '',
    ko: '',
    zhTw: '',
    zhHk: '',
    ...values
});

const LOCALE_IDS = ['zh', 'en', 'ja', 'ko', 'zhTw', 'zhHk'];
const EMPTY_LOCALE = makeLocaleEntry({});
const CONFIG_TOOL_VERSION = '1.0.6 by fufubot team';
const dictEntry = (dict, key) => makeLocaleEntry(Object.fromEntries(LOCALE_IDS.map(lang => [lang, (dict[lang] || {})[key] || ''])));
const getCurrentLang = () => {
    try {
        return appState?.lang || INITIAL_LANG;
    } catch (error) {
        return INITIAL_LANG;
    }
};
const localizedOptionsFromDict = (dict, lang) => (
    (dict[lang || getCurrentLang()] || dict.en || []).map(item => ({...item}))
);
const localeTreeFromDict = dict => {
    const combine = perLang => {
        const values = LOCALE_IDS.map(lang => perLang[lang]);
        if (values.some(Array.isArray)) {
            const maxLength = values.reduce((max, value) => Math.max(max, Array.isArray(value) ? value.length : 0), 0);
            return Array.from({length: maxLength}, (_, index) => combine(Object.fromEntries(
                LOCALE_IDS.map(lang => [lang, Array.isArray(perLang[lang]) ? perLang[lang][index] : undefined])
            )));
        }
        if (values.some(value => value && typeof value === 'object')) {
            const keys = new Set(values.flatMap(value => (
                value && typeof value === 'object' && !Array.isArray(value) ? Object.keys(value) : []
            )));
            return Object.fromEntries(Array.from(keys).map(key => [
                key,
                combine(Object.fromEntries(LOCALE_IDS.map(lang => [
                    lang,
                    perLang[lang] && typeof perLang[lang] === 'object' && !Array.isArray(perLang[lang])
                        ? perLang[lang][key]
                        : undefined
                ])))
            ]));
        }
        return makeLocaleEntry(Object.fromEntries(LOCALE_IDS.map(lang => [lang, perLang[lang] ?? ''])));
    };
    return combine(dict);
};
const SERVER_PRESET_LABEL = makeLocaleEntry({
    zh: '服务器预设',
    en: 'Server preset',
    ja: 'サーバープリセット',
    ko: '서버 프리셋',
    zhTw: '伺服器預設',
    zhHk: '伺服器預設'
});
const CUSTOM_SERVER_LABEL = makeLocaleEntry({
    zh: '自定义服务器地址',
    en: 'Custom server address',
    ja: 'カスタムサーバーアドレス',
    ko: '사용자 지정 서버 주소',
    zhTw: '自訂伺服器位址',
    zhHk: '自訂伺服器地址'
});
const EXTERNAL_SERVER_PRESETS = (
    typeof window !== 'undefined' && Array.isArray(window.__SEGATOOLS_SERVER_PRESETS__)
        ? window.__SEGATOOLS_SERVER_PRESETS__
        : []
).map(item => ({
    value: String(item.value || ''),
    server: String(item.server || ''),
    webui: String(item.webui || ''),
    replaceHost: item.replaceHost === null || item.replaceHost === undefined ? null : String(item.replaceHost),
    label: makeLocaleEntry(item.label || {zh: String(item.value || ''), en: String(item.value || '')})
})).filter(item => item.value && item.value !== 'custom');

const SERVER_PRESET_OPTIONS = [
    ...EXTERNAL_SERVER_PRESETS,
    {
        value: 'custom',
        server: '',
        webui: '',
        replaceHost: null,
        label: makeLocaleEntry({zh: '自定义服务器', en: 'Custom server', ja: 'カスタムサーバー', ko: '사용자 지정 서버', zhTw: '自訂伺服器', zhHk: '自訂伺服器'})
    }
];
const parseUrlTemplate = () => {
    const fallback = {exportMode: 'diff', overrides: {}};
    try {
        const search = window?.location?.search || '';
        if (!search) return fallback;
        const params = new URLSearchParams(search);
        const overrides = {};
        const aliases = {
            gameserver: ['dns', 'default'],
            server: ['dns', 'default'],
            keychipid: ['keychip', 'id'],
            keychip: ['keychip', 'id'],
            startupserver: ['dns', 'startup'],
            billingserver: ['dns', 'billing'],
            aimedbserver: ['dns', 'aimedb']
        };
        const setOverride = (section, key, value) => {
            if (!section || !key || value === null || value === undefined || value === '') return;
            if (!overrides[section]) overrides[section] = {};
            overrides[section][key] = value;
        };

        params.forEach((value, rawKey) => {
            const key = rawKey.trim();
            const lowered = key.toLowerCase();
            if (lowered === 'mode') return;
            if (aliases[lowered]) {
                const [section, sectionKey] = aliases[lowered];
                setOverride(section, sectionKey, value.trim());
                return;
            }
            if (key.includes('.')) {
                const [section, ...rest] = key.split('.');
                setOverride(section.trim().toLowerCase(), rest.join('.').trim(), value.trim());
            }
        });

        const mode = String(params.get('mode') || '').trim().toLowerCase();
        return {
            exportMode: mode === 'full' ? 'full' : 'diff',
            overrides
        };
    } catch (error) {
        return fallback;
    }
};

// UI 文案统一按“语言包”形式维护，避免散落的小块翻译难维护。

function detectInitialLanguage() {
    const candidates = [...new Set([...(navigator.languages || []), navigator.language].filter(Boolean))]
        .map(value => value.toLowerCase());
    for (const candidate of candidates) {
        if (candidate === 'zh-hk' || candidate === 'zh-mo' || candidate.startsWith('zh-hk') || candidate.startsWith('zh-mo')) return 'zhHk';
        if (candidate === 'zh-tw' || candidate === 'zh-hant' || candidate.startsWith('zh-tw') || candidate.startsWith('zh-hant')) return 'zhTw';
        if (candidate.startsWith('ja')) return 'ja';
        if (candidate.startsWith('ko')) return 'ko';
        if (candidate.startsWith('zh')) return 'zh';
        if (candidate.startsWith('en')) return 'en';
    }
    return 'en';
}
