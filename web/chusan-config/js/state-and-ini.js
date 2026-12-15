const appState = {
    lang: INITIAL_LANG,
    theme: 'auto',
    mode: 'simple',
    exportMode: INITIAL_URL_TEMPLATE.exportMode || 'diff',
    currentScreen: 'welcome',
    sourceFileName: '',
    importedData: {},
    presentSections: new Set(),
    missingSections: [],
    captureTarget: null,
    dynamicLists: {'chuniio-mux': []},
    dynamicListsInitialized: new Set(),
    pathPresetState: {},
    expandedGroups: new Set(),
    collapsedSections: new Set(),
    changesPanelOpen: false,
    rawEditorText: '',
    rawEditorFormat: 'ini',
    rawEditorFileName: '',
    previousScreen: 'welcome'
};

// 常用 DOM 引用集中管理，避免后面重复查询。
const elements = {
    welcomeScreen: document.getElementById('welcome-screen'),
    mainEditor: document.getElementById('main-editor'),
    rawEditorScreen: document.getElementById('raw-editor-screen'),
    fileInput: document.getElementById('file-input'),
    rawFileInput: document.getElementById('raw-file-input'),
    dropZone: document.getElementById('drop-zone'),
    createNewBtn: document.getElementById('create-new-btn'),
    openRawEditorBtn: document.getElementById('open-raw-editor-btn'),
    openOutputEditorBtn: document.getElementById('open-output-editor-btn'),
    guidedSetupBtn: document.getElementById('guided-setup-btn'),
    guidedSetupPanel: document.getElementById('guided-setup-panel'),
    wizardInputMode: document.getElementById('wizard-input-mode'),
    wizardAirMode: document.getElementById('wizard-air-mode'),
    wizardController: document.getElementById('wizard-controller'),
    wizardAimeMode: document.getElementById('wizard-aime-mode'),
    wizardRefreshRate: document.getElementById('wizard-refresh-rate'),
    wizardWindowMode: document.getElementById('wizard-window-mode'),
    wizardOverlay: document.getElementById('wizard-overlay'),
    wizardServerPreset: document.getElementById('wizard-server-preset'),
    wizardServerPresetLabel: document.getElementById('wizard-server-preset-label'),
    wizardServerInputField: document.getElementById('wizard-server-input-field'),
    wizardServer: document.getElementById('wizard-server'),
    wizardKeychipId: document.getElementById('wizard-keychip-id'),
    wizardKeychipLink: document.getElementById('wizard-keychip-link'),
    wizardStatus: document.getElementById('wizard-status'),
    wizardHint: document.getElementById('wizard-hint'),
    wizardCancelBtn: document.getElementById('wizard-cancel-btn'),
    wizardApplyBtn: document.getElementById('wizard-apply-btn'),
    reloadBtn: document.getElementById('reload-btn'),
    exportBtn: document.getElementById('export-btn'),
    fieldsContainer: document.getElementById('fields-container'),
    modeSimpleBtn: document.getElementById('mode-simple-btn'),
    modeAdvancedBtn: document.getElementById('mode-advanced-btn'),
    languageSwitches: document.querySelectorAll('[data-lang-switch]'),
    themeSwitches: document.querySelectorAll('[data-theme-switch]'),
    changesToggleBtn: document.getElementById('changes-toggle-btn'),
    changesPanel: document.getElementById('changes-panel'),
    changesList: document.getElementById('changes-list'),
    rawEditorTitle: document.getElementById('raw-editor-title'),
    rawBackBtn: document.getElementById('raw-back-btn'),
    rawOpenFileBtn: document.getElementById('raw-open-file-btn'),
    rawDownloadBtn: document.getElementById('raw-download-btn'),
    rawFormatSelect: document.getElementById('raw-format-select'),
    rawFileValue: document.getElementById('raw-file-value'),
    rawFileLabel: document.getElementById('raw-file-label'),
    rawTextarea: document.getElementById('raw-textarea'),
    rawHighlight: document.getElementById('raw-highlight')
};

function t(key) {
    return (((getLocaleBundle().ui || {})[key]) ?? key);
}

function getLocalizedText(entry, preferredLang = getCurrentLang()) {
    if (!entry) return '';
    if (typeof entry === 'string') return entry;
    const fallbacks = {
        zh: ['zh', 'zhTw', 'zhHk', 'en', 'ja', 'ko'],
        en: ['en', 'zh', 'ja', 'ko', 'zhTw', 'zhHk'],
        ja: ['ja', 'zh', 'en', 'ko', 'zhTw', 'zhHk'],
        ko: ['ko', 'zh', 'en', 'ja', 'zhTw', 'zhHk'],
        zhTw: ['zhTw', 'zhHk', 'zh', 'en', 'ja', 'ko'],
        zhHk: ['zhHk', 'zhTw', 'zh', 'en', 'ja', 'ko']
    };
    const order = fallbacks[preferredLang] || ['en', 'zh', 'zhTw', 'zhHk', 'ja', 'ko'];
    const matched = order.find(langKey => entry[langKey] !== undefined && entry[langKey] !== '');
    return matched ? entry[matched] : '';
}

function formatText(template, params = {}) {
    return Object.entries(params).reduce((result, [name, value]) => result.replaceAll(`{${name}}`, value), template);
}

function renderLanguageSwitches() {
    elements.languageSwitches.forEach(container => {
        container.innerHTML = '';
        container.setAttribute('aria-label', t('languageSwitch'));
        LANGUAGE_META.forEach(({id, button}) => {
            const langButton = document.createElement('button');
            langButton.type = 'button';
            langButton.dataset.value = id;
            langButton.textContent = button;
            langButton.addEventListener('click', () => setLanguage(id));
            container.appendChild(langButton);
        });
    });
}

function renderThemeSwitches() {
    const themeOptions = [
        {id: 'auto', label: t('themeAuto')},
        {id: 'light', label: t('themeLight')},
        {id: 'dark', label: t('themeDark')}
    ];
    elements.themeSwitches.forEach(container => {
        container.innerHTML = '';
        container.setAttribute('aria-label', t('themeSwitch'));
        themeOptions.forEach(({id, label}) => {
            const themeButton = document.createElement('button');
            themeButton.type = 'button';
            themeButton.dataset.value = id;
            themeButton.textContent = label;
            themeButton.addEventListener('click', () => setThemeMode(id));
            container.appendChild(themeButton);
        });
    });
}

function renderWizardOptions(select, options, currentValue = '') {
    if (!select) return;
    select.innerHTML = '';
    options.forEach(item => {
        const optionElement = document.createElement('option');
        optionElement.value = item.value;
        optionElement.textContent = typeof item.label === 'string' ? item.label : getLocalizedText(item.label);
        select.appendChild(optionElement);
    });
    if (select.id === 'wizard-aime-mode' && currentValue === 'hinata-native') {
        currentValue = 'serial';
    }
    if (currentValue) select.value = currentValue;
}

function renderServerPresetOptions(currentValue = '') {
    renderWizardOptions(elements.wizardServerPreset, SERVER_PRESET_OPTIONS, currentValue);
}

function getWizardServerValue() {
    const preset = SERVER_PRESET_OPTIONS.find(item => item.value === elements.wizardServerPreset.value);
    if (!preset || preset.value === 'custom') return elements.wizardServer.value.trim();
    return preset.server;
}

function getWizardServerPresetMeta() {
    return SERVER_PRESET_OPTIONS.find(item => item.value === elements.wizardServerPreset.value) || null;
}

function inferServerPreset(serverValue = '') {
    const normalized = String(serverValue || '').trim().toLowerCase();
    const preset = SERVER_PRESET_OPTIONS.find(item => item.server && item.server.toLowerCase() === normalized);
    return preset ? preset.value : 'custom';
}

function getKnownServerPresetMeta(serverValue = '') {
    const presetValue = inferServerPreset(serverValue);
    return SERVER_PRESET_OPTIONS.find(item => item.value === presetValue) || null;
}

function syncKeychipPortalLinks() {
    const wizardPresetValue = elements.wizardServerPreset.value || 'custom';
    const wizardPreset = SERVER_PRESET_OPTIONS.find(item => item.value === wizardPresetValue) || null;
    const wizardWebui = wizardPreset?.webui || '';
    elements.wizardKeychipLink.hidden = !wizardWebui;
    elements.wizardKeychipLink.href = wizardWebui || '#';

    const editorLink = document.getElementById('field-keychip-id-link');
    if (!editorLink) return;
    const dnsInput = document.getElementById(getFieldId({section: 'dns', key: 'default'}));
    const editorPreset = getKnownServerPresetMeta(dnsInput ? dnsInput.value.trim() : '');
    const editorWebui = editorPreset?.webui || '';
    editorLink.hidden = !editorWebui;
    editorLink.href = editorWebui || '#';
    editorLink.textContent = t('wizardKeychipLink');

    const dnsJumpLink = document.getElementById('field-dns-default-keychip-link');
    if (!dnsJumpLink) return;
    dnsJumpLink.hidden = !editorWebui;
    dnsJumpLink.href = `#${getItemAnchorId({section: 'keychip', key: 'id'})}`;
    dnsJumpLink.textContent = t('dnsKeychipJump');
}

function syncWizardServerPreset() {
    const presetValue = elements.wizardServerPreset.value || 'custom';
    const preset = SERVER_PRESET_OPTIONS.find(item => item.value === presetValue);
    const isCustom = !preset || preset.value === 'custom';
    elements.wizardServerInputField.hidden = !isCustom;
    elements.wizardServerInputField.querySelector('label').textContent = getLocalizedText(CUSTOM_SERVER_LABEL);
    if (!isCustom) {
        elements.wizardServer.value = preset.server;
    }
    syncKeychipPortalLinks();
    syncWizardValidation();
}

function showScreen(screenName) {
    appState.currentScreen = screenName;
    elements.welcomeScreen.hidden = screenName !== 'welcome';
    elements.mainEditor.hidden = screenName !== 'editor';
    elements.rawEditorScreen.hidden = screenName !== 'raw';
}

function resetWizardForm() {
    renderWizardOptions(elements.wizardInputMode, getWizardOptions('inputMode'), 'keyboard');
    renderWizardOptions(elements.wizardController, getWizardOptions('controller'), 'none');
    renderWizardOptions(elements.wizardAirMode, getWizardOptions('airMode'), 'all-in-one');
    renderWizardOptions(elements.wizardAimeMode, getWizardOptions('aimeMode'), 'virtual');
    renderWizardOptions(elements.wizardRefreshRate, getWizardOptions('refreshRate'), '60');
    renderWizardOptions(elements.wizardWindowMode, getWizardOptions('windowMode'), 'borderless');
    renderWizardOptions(elements.wizardOverlay, getWizardOptions('overlay'), '1');
    const initialServer = INITIAL_URL_TEMPLATE.overrides?.dns?.default || '127.0.0.1';
    renderServerPresetOptions(inferServerPreset(initialServer));
    elements.wizardServer.value = initialServer;
    elements.wizardKeychipId.value = INITIAL_URL_TEMPLATE.overrides?.keychip?.id || 'A69E-01A88888888';
    syncWizardServerPreset();
    syncWizardModeState();
}

function showGuidedSetup(show) {
    elements.guidedSetupPanel.hidden = !show;
    if (show) resetWizardForm();
    else elements.wizardStatus.textContent = '';
}

function syncWizardModeState() {
    const isNativeMode = elements.wizardInputMode.value === 'native';
    const controller = elements.wizardController.value;
    const aimeMode = elements.wizardAimeMode.value === 'hinata-native' ? 'serial' : elements.wizardAimeMode.value;
    const isYubiDeck = controller === 'yubideck';
    const refreshRate = elements.wizardRefreshRate.value;
    const windowMode = elements.wizardWindowMode.value;
    if (isNativeMode) {
        elements.wizardAirMode.value = 'all-in-one';
    }
    if (isYubiDeck) {
        elements.wizardAimeMode.value = 'dll';
    }
    elements.wizardAirMode.disabled = isNativeMode;
    elements.wizardAirMode.title = isNativeMode ? t('wizardAirDisabled') : '';
    elements.wizardAimeMode.disabled = false;
    elements.wizardAimeMode.title = isYubiDeck ? t('wizardHintYubiDeckReader') : '';

    const hints = [];
    if (controller === 'tasoller') hints.push(t('wizardHintTASOLLER'));
    if (controller === 'tasoller-plus') hints.push(t('wizardHintTASOLLERPlus'));
    if (controller === 'yubideck') hints.push(t('wizardHintYubiDeck'));
    if (controller === 'brokenithm') hints.push(t('wizardHintBrokenithm'));
    if (isNativeMode) hints.push(t('wizardHintNative'));
    if (aimeMode === 'serial') hints.push(t('wizardHintHinataNative'));
    if (refreshRate === '120') hints.push(t('wizardHintRefreshRate'));
    if (windowMode === 'fullscreen') hints.push(t('wizardHintFullscreen'));
    elements.wizardHint.textContent = hints.join(' ');
    syncWizardValidation();
}

function syncWizardValidation() {
    const server = getWizardServerValue();
    const serverPreset = getWizardServerPresetMeta();
    const keychipId = elements.wizardKeychipId.value.trim();
    const keychipPattern = /^A\d{2}(E|X)-(01|20)[ABCDU]\d{8}$/;
    const serverIsDefault = !server || server === '127.0.0.1';
    const keychipIsDefault = !keychipId || keychipId === 'A69E-01A88888888';
    const keychipInvalid = !keychipPattern.test(keychipId);
    const invalid = serverIsDefault || keychipIsDefault || keychipInvalid;
    elements.wizardApplyBtn.disabled = invalid;
    elements.wizardStatus.textContent = keychipId && keychipInvalid
        ? t('wizardInvalidKeychip')
        : (invalid ? t('wizardRequireRealValues') : '');
}

function getSectionMeta(sectionName) {
    return SECTION_META[sectionName] || {order: 999, descKey: ''};
}

function getGroupMeta(groupName) {
    return GROUP_META[groupName] || {order: 999, labelKey: ''};
}

function getGroupStateKey(sectionName, groupName) {
    return `${sectionName}::${groupName}`;
}

function isSectionCollapsed(sectionName) {
    return appState.collapsedSections.has(sectionName);
}

function toggleSectionCollapsed(sectionName) {
    if (appState.collapsedSections.has(sectionName)) appState.collapsedSections.delete(sectionName);
    else appState.collapsedSections.add(sectionName);
    applyMode();
}

function isGroupExpanded(sectionName, groupName) {
    return appState.mode === 'advanced' || appState.expandedGroups.has(getGroupStateKey(sectionName, groupName));
}

function toggleGroupExpanded(sectionName, groupName) {
    const key = getGroupStateKey(sectionName, groupName);
    if (appState.expandedGroups.has(key)) appState.expandedGroups.delete(key);
    else appState.expandedGroups.add(key);
    applyMode();
}

function normalizeNumberish(value) {
    const raw = String(value ?? '').trim();
    if (!raw) return '';
    if (/^[-+]?0x[0-9a-f]+$/i.test(raw)) return String(parseInt(raw, 16));
    if (/^[-+]?\d+(\.\d+)?$/i.test(raw)) return String(Number(raw));
    return raw;
}

function normalizeKeyToken(token) {
    const raw = String(token ?? '').trim();
    if (!raw) return '';
    if (/^0x[0-9a-f]+$/i.test(raw)) return String(parseInt(raw, 16));
    if (/^\d+$/.test(raw)) return String(parseInt(raw, 10));
    return raw.toUpperCase();
}

function normalizeKeySequence(value) {
    const tokens = String(value ?? '').split('|').map(normalizeKeyToken).filter(Boolean);
    return [...new Set(tokens)].sort((left, right) => Number(left) - Number(right)).join('|');
}

function normalizeValue(item, value) {
    if (item.compareAs === 'number' || item.type === 'number') return normalizeNumberish(value);
    if (item.type === 'key') return normalizeKeySequence(value);
    return String(value ?? '').trim();
}

function isEnabledValue(value) {
    return normalizeNumberish(value) !== '0' && String(value ?? '').trim() !== '';
}

function readValue(values, section, key) {
    return values[`${section}.${key}`] ?? '';
}

function getIrMode(values = getCurrentValueMap()) {
    return isEnabledValue(readValue(values, 'ir', 'enable')) ? 'individual' : 'all-in-one';
}

function isModified(item, value) {
    return normalizeValue(item, value) !== normalizeValue(item, item.default);
}

function stripInlineComment(line) {
    for (let index = 0; index < line.length; index += 1) {
        const char = line[index];
        const previous = line[index - 1];
        if ((char === ';' || char === '#') && (index === 0 || /\s/.test(previous))) {
            return line.slice(0, index).trimEnd();
        }
    }
    return line;
}

// INI 解析器：忽略空行与注释，并保留 section / key / value 结构。
function parseIni(text) {
    const config = {};
    const presentSections = new Set();
    let currentSection = '';

    text.split(/\r?\n/).forEach(rawLine => {
        const trimmed = rawLine.trim();
        if (!trimmed || trimmed.startsWith(';') || trimmed.startsWith('#')) return;
        const line = stripInlineComment(trimmed).trim();
        if (!line) return;

        const sectionMatch = line.match(/^\[(.+)]$/);
        if (sectionMatch) {
            currentSection = sectionMatch[1].trim().toLowerCase();
            presentSections.add(currentSection);
            config[currentSection] = config[currentSection] || {};
            return;
        }

        const separatorIndex = line.indexOf('=');
        if (separatorIndex === -1 || !currentSection) return;
        const key = line.slice(0, separatorIndex).trim();
        const value = line.slice(separatorIndex + 1).trim();
        config[currentSection][key] = value;
    });

    return {config, presentSections};
}

// 按大小写不敏感方式查找导入值，兼容不同 ini 写法。
function findImportedKey(section, targetKey) {
    const sectionData = appState.importedData[section] || appState.importedData[section.toLowerCase()];
    if (!sectionData) return null;
    const matchedKey = Object.keys(sectionData).find(key => key.toLowerCase() === targetKey.toLowerCase());
    return matchedKey ? sectionData[matchedKey] : null;
}

function getFieldValue(item) {
    const value = findImportedKey(item.section, item.key);
    return value === null ? item.default : value;
}

function buildDefaultConfigObject() {
    return CONFIG_SCHEMA.reduce((result, item) => {
        if (item.type === 'profile') return result;
        if (!result[item.section]) result[item.section] = {};
        result[item.section][item.key] = item.default;
        return result;
    }, {});
}

function createTemplateConfigState() {
    const config = applyTemplateOverrides({});
    return {
        config,
        presentSections: new Set(Object.keys(config))
    };
}

function getFieldLookupKey(section, key) {
    return `${section}.${key}`;
}

function getSectionAnchorId(sectionName) {
    return `section-${sectionName}`;
}

function getItemAnchorId(item) {
    return `item-${item.section}-${item.key}`;
}

function getFieldId(item) {
    return `field-${item.section}-${item.key}`;
}

function createTextNode(tagName, className, text) {
    const node = document.createElement(tagName);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
}
