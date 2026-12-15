function renderEditor() {
    ensureDynamicLists();
    elements.fieldsContainer.innerHTML = '';

    const bySection = CONFIG_SCHEMA.reduce((accumulator, item) => {
        if (!accumulator[item.section]) accumulator[item.section] = [];
        accumulator[item.section].push(item);
        return accumulator;
    }, {});

    const orderedSections = Object.keys(SECTION_META).sort((left, right) => getSectionMeta(left).order - getSectionMeta(right).order);
    orderedSections.forEach(sectionName => {
        const sectionNode = sectionName === 'slider'
            ? createSliderSection(bySection.slider || [])
            : DYNAMIC_LIST_SECTIONS[sectionName]
                ? createDynamicListSection(sectionName)
                : createGroupedSection(sectionName, bySection[sectionName] || []);
        elements.fieldsContainer.appendChild(sectionNode);
    });

    applyMode();
    refreshDisabledStates();
    updateSummary();
}

// 模式刷新：统一处理 section / group 的展开收起状态。
function applyMode() {
    document.querySelectorAll('.group').forEach(group => {
        const section = group.closest('.section');
        const sectionName = section ? section.dataset.section : '';
        const groupName = group.dataset.group || '';
        const expanded = isGroupExpanded(sectionName, groupName);
        group.classList.toggle('is-collapsed', !expanded && group.dataset.expandable === '1');

        const isAdvancedMode = appState.mode === 'advanced';
        group.querySelectorAll('[data-advanced="1"]').forEach(node => {
            node.hidden = !isAdvancedMode && !expanded;
        });

        const note = group.querySelector('[data-role="group-toggle-note"]');
        if (note) {
            note.textContent = expanded ? EXPANDED_SYMBOL : COLLAPSED_SYMBOL;
        }
    });

    document.querySelectorAll('.group').forEach(group => {
        const visibleField = group.querySelector('.field:not([hidden]), .slider-cell:not([hidden]), .list-item:not([hidden])');
        group.hidden = !visibleField && group.dataset.expandable !== '1';
    });

    document.querySelectorAll('.section').forEach(section => {
        const sectionName = section.dataset.section || '';
        const collapsed = isSectionCollapsed(sectionName);
        section.classList.toggle('is-collapsed', collapsed);

        const meta = getSectionMeta(sectionName);
        const isAdvancedMode = appState.mode === 'advanced';
        const hideAdvancedSection = meta.advancedOnly && !isAdvancedMode;
        const hideMuxSection = sectionName === 'chuniio-mux'
            && readValue(getCurrentValueMap(), 'chuniio', 'path') !== 'chuniio-mux.dll';

        const visibleGroup = section.querySelector('.group:not([hidden])');
        section.hidden = hideAdvancedSection || hideMuxSection || (!visibleGroup && !collapsed);

        const note = section.querySelector('[data-role="section-toggle-note"]');
        if (note) {
            note.textContent = collapsed ? COLLAPSED_SYMBOL : EXPANDED_SYMBOL;
        }
    });

    updateToggleButtonState('#mode-simple-btn, #mode-advanced-btn', appState.mode);
}

function getCurrentValues() {
    return CONFIG_SCHEMA.map(item => {
        const input = document.getElementById(getFieldId(item));
        return {item, value: input ? input.value.trim() : getFieldValue(item)};
    });
}

function getModifiedEntries() {
    const fieldEntries = getCurrentValues()
        .filter(({item, value}) => item.type !== 'profile' && isModified(item, value))
        .map(({item, value}) => ({
            type: 'field',
            id: `${item.section}.${item.key}`,
            section: item.section,
            key: item.key,
            label: getLocalizedText(item.label) || item.key,
            from: item.default,
            to: value
        }));

    const current = getDynamicListValues('chuniio-mux');
    const imported = getDynamicListBaseline('chuniio-mux');
    const listEntries = [];
    const max = Math.max(current.length, imported.length);
    for (let index = 0; index < max; index += 1) {
        const from = (imported[index] || '').trim();
        const to = (current[index] || '').trim();
        if (from === to) continue;
        listEntries.push({
            type: 'list',
            id: `chuniio-mux.dll${index + 1}`,
            section: 'chuniio-mux',
            key: `dll${index + 1}`,
            label: `dll${index + 1}`,
            from,
            to
        });
    }

    return [...fieldEntries, ...listEntries];
}

function renderChangesPanel(entries = getModifiedEntries()) {
    elements.changesList.innerHTML = '';
    if (!entries.length) {
        elements.changesList.appendChild(createTextNode('div', 'muted', t('changesEmpty')));
        return;
    }

    entries.forEach(entry => {
        const item = createTextNode('button', 'change-item');
        item.type = 'button';
        item.addEventListener('click', () => {
            const field = document.getElementById(getFieldId({section: entry.section, key: entry.key}));
            if (field) {
                field.scrollIntoView({behavior: 'smooth', block: 'center'});
                field.focus({preventScroll: true});
                return;
            }
            const listRow = document.querySelector(`.list-item[data-list-key="${entry.key}"]`);
            if (listRow) listRow.scrollIntoView({behavior: 'smooth', block: 'center'});
        });
        item.appendChild(createTextNode('div', 'change-item-key', `[${entry.section}] ${entry.key}`));
        item.appendChild(createTextNode('div', 'field-help', entry.label));
        item.appendChild(createTextNode('div', 'change-item-values', `${t('changesValueFrom')}: ${entry.from || t('emptyValue')}  |  ${t('changesValueTo')}: ${entry.to || t('emptyValue')}`));
        elements.changesList.appendChild(item);
    });
}

function escapeHtml(text) {
    return String(text ?? '')
        .replaceAll('&', '&amp;')
        .replaceAll('<', '&lt;')
        .replaceAll('>', '&gt;');
}

function highlightIni(text) {
    return escapeHtml(text).split('\n').map(line => {
        if (/^\s*[;#]/.test(line)) return `<span class="token-comment">${line}</span>`;
        const sectionMatch = line.match(/^(\s*\[[^\]]+\]\s*)$/);
        if (sectionMatch) return `<span class="token-section">${sectionMatch[1]}</span>`;
        const pairMatch = line.match(/^(\s*[^=;\n#]+?)(\s*=\s*)(.*)$/);
        if (pairMatch) {
            return `<span class="token-key">${pairMatch[1]}</span><span class="token-brace">${pairMatch[2]}</span>${pairMatch[3]}`;
        }
        return line;
    }).join('\n');
}

function highlightJson(text) {
    const escaped = escapeHtml(text);
    return escaped
        .replace(/("(?:\\.|[^"\\])*")(\s*:)?/g, (_, stringToken, colon) => `${colon ? `<span class="token-key">${stringToken}</span><span class="token-brace">${colon}</span>` : `<span class="token-string">${stringToken}</span>`}`)
        .replace(/\b(true|false|null)\b/g, '<span class="token-boolean">$1</span>')
        .replace(/(?<![\w"])(-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)/g, '<span class="token-number">$1</span>')
        .replace(/([{}\[\],])/g, '<span class="token-brace">$1</span>');
}

function renderRawHighlight() {
    const text = elements.rawTextarea.value || '';
    elements.rawHighlight.innerHTML = appState.rawEditorFormat === 'json' ? highlightJson(text) : highlightIni(text);
    elements.rawFileValue.textContent = appState.rawEditorFileName || t('rawFileDefault');
}

function detectRawFormat(fileName = '', text = '') {
    const lower = String(fileName).toLowerCase();
    if (lower.endsWith('.json')) return 'json';
    if (lower.endsWith('.ini')) return 'ini';
    const trimmed = String(text).trim();
    return trimmed.startsWith('{') || trimmed.startsWith('[') ? 'json' : 'ini';
}

function openRawEditor(options = {}) {
    appState.previousScreen = appState.currentScreen;
    appState.rawEditorText = options.text ?? appState.rawEditorText ?? '';
    appState.rawEditorFileName = options.fileName ?? appState.rawEditorFileName ?? '';
    appState.rawEditorFormat = options.format ?? detectRawFormat(appState.rawEditorFileName, appState.rawEditorText);
    elements.rawTextarea.value = appState.rawEditorText;
    renderWizardOptions(elements.rawFormatSelect, RAW_FORMAT_OPTIONS(), appState.rawEditorFormat);
    renderRawHighlight();
    showScreen('raw');
}

function closeRawEditor() {
    showScreen(appState.previousScreen === 'editor' ? 'editor' : 'welcome');
}

function downloadRawText() {
    const content = elements.rawTextarea.value;
    const format = elements.rawFormatSelect.value || appState.rawEditorFormat || 'ini';
    const fileName = appState.rawEditorFileName || (format === 'json' ? 'config.json' : t('downloadName'));
    const blob = new Blob([content], {type: 'text/plain;charset=utf-8'});
    const url = URL.createObjectURL(blob);
    const anchor = document.createElement('a');
    anchor.href = url;
    anchor.download = fileName;
    anchor.click();
    URL.revokeObjectURL(url);
}

function handleRawFile(file) {
    if (!file) return;
    const reader = new FileReader();
    reader.onload = event => {
        const text = String(event.target.result || '');
        appState.rawEditorText = text;
        appState.rawEditorFileName = file.name;
        appState.rawEditorFormat = detectRawFormat(file.name, text);
        elements.rawTextarea.value = text;
        renderWizardOptions(elements.rawFormatSelect, RAW_FORMAT_OPTIONS(), appState.rawEditorFormat);
        renderRawHighlight();
        showScreen('raw');
    };
    reader.readAsText(file);
}

// 差分导出：只保留和默认值不同的配置项。
function collectDiff() {
    const diff = new Map();

    getCurrentValues().forEach(({item, value}) => {
        if (item.type === 'profile') return;
        if (item.exportSkip) return;
        if (!isModified(item, value)) return;
        if (!diff.has(item.section)) diff.set(item.section, []);
        diff.get(item.section).push(`${item.key}=${value.trim()}`);
    });

    const muxValues = getDynamicListValues('chuniio-mux');
    const muxBaseline = getDynamicListBaseline('chuniio-mux');
    const muxChanged = Math.max(muxValues.length, muxBaseline.length) > 0
        && Array.from({length: Math.max(muxValues.length, muxBaseline.length)}, (_, index) =>
            (String(muxValues[index] || '').trim() !== String(muxBaseline[index] || '').trim()))
            .some(Boolean);
    if (muxChanged) {
        diff.set('chuniio-mux', muxValues
            .map((value, index) => ({key: `dll${index + 1}`, value: String(value).trim()}))
            .filter(entry => entry.value !== '')
            .map(entry => `${entry.key}=${entry.value}`));
    }

    return diff;
}

function applyLegacySystemMirror(sections) {
    const valueMap = getCurrentValueMap();
    const isMirrorEnabled = isEnabledValue(readValue(valueMap, 'gpio', 'systemCompat'));
    if (!isMirrorEnabled) return;
    const gpioLines = sections.get('gpio') || [];
    const systemLines = gpioLines.filter(line => /^dipsw\d/.test(line));
    if (systemLines.length > 0) {
        sections.set('system', systemLines);
    }
}

function buildDiffIniText() {
    const diff = collectDiff();
    applyLegacySystemMirror(diff);
    let output = `${t('exportHeader1')}\n${t('exportHeader2')}\n`;
    [...diff.entries()]
        .filter(([, lines]) => lines.length)
        .sort((left, right) => getSectionMeta(left[0]).order - getSectionMeta(right[0]).order)
        .forEach(([section, lines]) => {
            output += `\n[${section}]\n${lines.join('\n')}\n`;
        });
    return output;
}

function collectFullConfig() {
    const values = new Map();
    getCurrentValues().forEach(({item, value}) => {
        if (item.type === 'profile') return;
        if (item.exportSkip) return;
        if (!values.has(item.section)) values.set(item.section, []);
        values.get(item.section).push(`${item.key}=${value.trim()}`);
    });

    const muxValues = getDynamicListValues('chuniio-mux');
    const muxBaseline = getDynamicListBaseline('chuniio-mux');
    const muxChanged = Math.max(muxValues.length, muxBaseline.length) > 0
        && Array.from({length: Math.max(muxValues.length, muxBaseline.length)}, (_, index) =>
            (String(muxValues[index] || '').trim() !== String(muxBaseline[index] || '').trim()))
            .some(Boolean);
    const muxLines = muxValues
        .map((value, index) => ({key: `dll${index + 1}`, value: String(value).trim()}))
        .filter(entry => entry.value !== '')
        .map(entry => `${entry.key}=${entry.value}`);
    if (muxChanged) values.set('chuniio-mux', muxLines);
    return values;
}

function buildFullIniText() {
    const all = collectFullConfig();
    applyLegacySystemMirror(all);
    let output = `${t('exportHeader1')}\n${t('exportHeader2')}\n`;
    [...all.entries()]
        .filter(([, lines]) => lines.length)
        .sort((left, right) => getSectionMeta(left[0]).order - getSectionMeta(right[0]).order)
        .forEach(([section, lines]) => {
            output += `\n[${section}]\n${lines.join('\n')}\n`;
        });
    return output;
}

function buildExportIniText() {
    return appState.exportMode === 'full' ? buildFullIniText() : buildDiffIniText();
}

function getExportFileName() {
    return appState.exportMode === 'full' ? 'segatools_full.ini' : t('downloadName');
}

function exportIni() {
    const diff = collectDiff();
    const output = buildExportIniText();

    const blob = new Blob([output], {type: 'text/plain;charset=utf-8'});
    const url = URL.createObjectURL(blob);
    const anchor = document.createElement('a');
    anchor.href = url;
    anchor.download = getExportFileName();
    anchor.click();
    URL.revokeObjectURL(url);
    alert(appState.exportMode === 'full' ? t('exportSuccess') : (diff.size ? t('exportSuccess') : t('exportEmpty')));
}

function initEditor(parsed = {config: {}, presentSections: new Set()}, sourceFileName = '') {
    appState.importedData = applyTemplateOverrides(parsed.config || {});
    appState.presentSections = parsed.presentSections || new Set(Object.keys(appState.importedData));
    Object.keys(INITIAL_URL_TEMPLATE.overrides || {}).forEach(sectionName => appState.presentSections.add(sectionName));
    appState.missingSections = Object.keys(SECTION_META).filter(sectionName => !appState.presentSections.has(sectionName));
    appState.sourceFileName = sourceFileName;
    appState.dynamicLists = {'chuniio-mux': []};
    appState.dynamicListsInitialized = new Set();
    stopKeyCapture();

    showScreen('editor');
    renderEditor();
}

function resetToWelcome() {
    showScreen('welcome');
    elements.fileInput.value = '';
    elements.rawFileInput.value = '';
    appState.sourceFileName = '';
    appState.importedData = {};
    appState.presentSections = new Set();
    appState.missingSections = [];
    appState.dynamicLists = {'chuniio-mux': []};
    appState.dynamicListsInitialized = new Set();
    appState.pathPresetState = {};
    appState.expandedGroups = new Set();
    appState.collapsedSections = new Set();
    stopKeyCapture();
    showGuidedSetup(false);
    applyI18n();
}

function handleFile(file) {
    if (!file) return;
    const reader = new FileReader();
    reader.onload = event => {
        const parsed = parseIni(event.target.result || '');
        initEditor(parsed, file.name);
    };
    reader.readAsText(file);
}

// 语言刷新：仅更新文案，不影响用户已编辑的数据。
function applyI18n() {
    const languageMeta = LANGUAGE_META.find(item => item.id === appState.lang) || LANGUAGE_META[1];
    document.documentElement.lang = languageMeta.locale;
    document.title = `${t('pageTitle')} (${CONFIG_TOOL_VERSION})`;
    renderThemeSwitches();
    applyThemeMode();
    document.getElementById('welcome-title').textContent = `${t('welcomeTitle')} (${CONFIG_TOOL_VERSION})`;
    document.getElementById('drop-title').textContent = t('dropTitle');
    elements.guidedSetupBtn.textContent = t('guidedSetup');
    elements.openRawEditorBtn.textContent = t('rawEditor');
    elements.createNewBtn.textContent = t('createNew');
    document.getElementById('wizard-title').textContent = t('wizardTitle');
    document.getElementById('wizard-desc').textContent = t('wizardDesc');
    document.getElementById('wizard-input-mode-label').textContent = t('wizardInputMode');
    document.getElementById('wizard-air-mode-label').textContent = t('wizardAirMode');
    document.getElementById('wizard-controller-label').textContent = t('wizardController');
    document.getElementById('wizard-aime-mode-label').textContent = t('wizardAimeMode');
    document.getElementById('wizard-refresh-rate-label').textContent = t('wizardRefreshRate');
    document.getElementById('wizard-window-mode-label').textContent = t('wizardWindowMode');
    document.getElementById('wizard-overlay-label').textContent = t('wizardOverlay');
    elements.wizardServerPresetLabel.textContent = getLocalizedText(SERVER_PRESET_LABEL);
    document.getElementById('wizard-server-label').textContent = getLocalizedText(CUSTOM_SERVER_LABEL);
    document.getElementById('wizard-keychip-id-label').textContent = t('wizardKeychipId');
    elements.wizardKeychipLink.textContent = t('wizardKeychipLink');
    elements.wizardCancelBtn.textContent = t('wizardCancel');
    elements.wizardApplyBtn.textContent = t('wizardApply');
    elements.wizardServer.placeholder = t('wizardPlaceholderServer');
    elements.wizardKeychipId.placeholder = t('wizardPlaceholderKeychip');
    renderWizardOptions(elements.wizardInputMode, getWizardOptions('inputMode'), elements.wizardInputMode.value || 'keyboard');
    renderWizardOptions(elements.wizardController, getWizardOptions('controller'), elements.wizardController.value || 'none');
    renderWizardOptions(elements.wizardAirMode, getWizardOptions('airMode'), elements.wizardAirMode.value || 'all-in-one');
    renderWizardOptions(elements.wizardAimeMode, getWizardOptions('aimeMode'), elements.wizardAimeMode.value || 'virtual');
    renderWizardOptions(elements.wizardRefreshRate, getWizardOptions('refreshRate'), elements.wizardRefreshRate.value || '60');
    renderWizardOptions(elements.wizardWindowMode, getWizardOptions('windowMode'), elements.wizardWindowMode.value || 'borderless');
    renderWizardOptions(elements.wizardOverlay, getWizardOptions('overlay'), elements.wizardOverlay.value || '1');
    renderServerPresetOptions(elements.wizardServerPreset.value || inferServerPreset(elements.wizardServer.value));
    syncWizardServerPreset();
    syncWizardModeState();
    syncWizardValidation();
    document.getElementById('editor-title').textContent = t('editorTitle');
    elements.openOutputEditorBtn.textContent = t('openOutputEditor');
    elements.rawEditorTitle.textContent = t('rawEditor');
    elements.rawBackBtn.textContent = t('reload');
    elements.rawOpenFileBtn.textContent = t('openFile');
    elements.rawDownloadBtn.textContent = t('downloadRaw');
    elements.rawFileLabel.textContent = `${t('fileLabel')}:`;
    renderWizardOptions(elements.rawFormatSelect, RAW_FORMAT_OPTIONS(), appState.rawEditorFormat);
    renderRawHighlight();
    document.querySelector('.summary').setAttribute('aria-label', t('summaryLabel'));
    document.querySelector('.actions .switch-group').setAttribute('aria-label', t('modeSwitch'));
    elements.modeSimpleBtn.textContent = t('modeSimple');
    elements.modeAdvancedBtn.textContent = t('modeAdvanced');
    elements.reloadBtn.textContent = t('reload');
    elements.exportBtn.textContent = t('export');
    document.getElementById('meta-file-label').textContent = `${t('fileLabel')}:`;
    document.getElementById('meta-modified-label').textContent = `${t('modifiedLabel')}:`;
    document.getElementById('meta-missing-label').textContent = `${t('missingLabel')}:`;
    document.getElementById('changes-title').textContent = t('changesTitle');

    updateToggleButtonState('[data-lang-switch] button', appState.lang);
    elements.changesToggleBtn.textContent = appState.changesPanelOpen ? t('changesHide') : t('changesToggle');

    if (!elements.mainEditor.hidden) {
        renderEditor();
    }
    syncKeychipPortalLinks();
}

elements.dropZone.addEventListener('click', () => elements.fileInput.click());
elements.dropZone.addEventListener('keydown', event => {
    if (event.key === 'Enter' || event.key === ' ') {
        event.preventDefault();
        elements.fileInput.click();
    }
});
elements.fileInput.addEventListener('change', event => handleFile(event.target.files[0]));
elements.rawFileInput.addEventListener('change', event => handleRawFile(event.target.files[0]));
elements.dropZone.addEventListener('dragover', event => {
    event.preventDefault();
    elements.dropZone.classList.add('is-dragover');
});
elements.dropZone.addEventListener('dragleave', () => elements.dropZone.classList.remove('is-dragover'));
elements.dropZone.addEventListener('drop', event => {
    event.preventDefault();
    elements.dropZone.classList.remove('is-dragover');
    handleFile(event.dataTransfer.files[0]);
});
window.addEventListener('dragover', event => {
    if (event.dataTransfer && Array.from(event.dataTransfer.types || []).includes('Files')) {
        event.preventDefault();
    }
});
window.addEventListener('drop', event => {
    if (!event.dataTransfer || !event.dataTransfer.files || !event.dataTransfer.files.length) {
        return;
    }
    if (elements.dropZone.contains(event.target)) {
        return;
    }
    event.preventDefault();
    if (appState.screen === 'raw') {
        handleRawFile(event.dataTransfer.files[0]);
    } else {
        handleFile(event.dataTransfer.files[0]);
    }
});

elements.createNewBtn.addEventListener('click', () => initEditor(createTemplateConfigState(), ''));
elements.openRawEditorBtn.addEventListener('click', () => openRawEditor({text: '', fileName: '', format: 'ini'}));
elements.openOutputEditorBtn.addEventListener('click', () => openRawEditor({text: buildExportIniText(), fileName: getExportFileName(), format: 'ini'}));
elements.guidedSetupBtn.addEventListener('click', () => showGuidedSetup(elements.guidedSetupPanel.hidden));
elements.wizardInputMode.addEventListener('change', syncWizardModeState);
elements.wizardController.addEventListener('change', syncWizardModeState);
elements.wizardAimeMode.addEventListener('change', syncWizardModeState);
elements.wizardRefreshRate.addEventListener('change', syncWizardModeState);
elements.wizardWindowMode.addEventListener('change', syncWizardModeState);
elements.wizardOverlay.addEventListener('change', syncWizardModeState);
elements.wizardServerPreset.addEventListener('change', syncWizardServerPreset);
elements.wizardServer.addEventListener('input', syncWizardValidation);
elements.wizardKeychipId.addEventListener('input', syncWizardValidation);
elements.wizardCancelBtn.addEventListener('click', () => showGuidedSetup(false));
elements.wizardApplyBtn.addEventListener('click', applyWizardConfig);
elements.reloadBtn.addEventListener('click', resetToWelcome);
elements.exportBtn.addEventListener('click', exportIni);
elements.changesToggleBtn.addEventListener('click', () => {
    appState.changesPanelOpen = !appState.changesPanelOpen;
    updateSummary();
});
elements.rawBackBtn.addEventListener('click', closeRawEditor);
elements.rawOpenFileBtn.addEventListener('click', () => elements.rawFileInput.click());
elements.rawDownloadBtn.addEventListener('click', downloadRawText);
elements.rawFormatSelect.addEventListener('change', () => {
    appState.rawEditorFormat = elements.rawFormatSelect.value;
    renderRawHighlight();
});
elements.rawTextarea.addEventListener('input', () => {
    appState.rawEditorText = elements.rawTextarea.value;
    renderRawHighlight();
});
elements.rawTextarea.addEventListener('scroll', () => {
    elements.rawHighlight.scrollTop = elements.rawTextarea.scrollTop;
    elements.rawHighlight.scrollLeft = elements.rawTextarea.scrollLeft;
});
elements.modeSimpleBtn.dataset.value = 'simple';
elements.modeAdvancedBtn.dataset.value = 'advanced';
elements.modeSimpleBtn.addEventListener('click', () => setMode('simple'));
elements.modeAdvancedBtn.addEventListener('click', () => setMode('advanced'));

renderLanguageSwitches();
applyI18n();
