function createGroupTitle(sectionName, groupName, titleText, expandable = false) {
    const title = createTextNode('div', `group-title${expandable ? ' toggleable' : ''}`);
    title.appendChild(createTextNode('span', '', titleText));

    if (expandable) {
        const note = createTextNode('span', 'group-toggle-note');
        note.dataset.role = 'group-toggle-note';
        title.appendChild(note);
        title.addEventListener('click', () => toggleGroupExpanded(sectionName, groupName));
    }

    return title;
}

function createGroupContainer(sectionName, groupName, titleText, options = {}) {
    const {expandable = false, compact = false} = options;
    const group = createTextNode('div', 'group');
    group.dataset.group = groupName;
    if (expandable) group.dataset.expandable = '1';
    group.appendChild(createGroupTitle(sectionName, groupName, titleText, expandable));

    let grid = null;
    if (options.withGrid !== false) {
        grid = createTextNode('div', `field-grid ${compact ? 'compact' : ''}`.trim());
        group.appendChild(grid);
    }

    return {group, grid};
}

function createKeyCaptureButton(label, payloadFactory) {
    const button = createTextNode('button', '', label);
    button.type = 'button';
    button.addEventListener('click', () => startKeyCapture(payloadFactory(button)));
    return button;
}

function getCurrentValueMap() {
    return CONFIG_SCHEMA.reduce((accumulator, item) => {
        const input = document.getElementById(getFieldId(item));
        accumulator[getFieldLookupKey(item.section, item.key)] = input ? input.value.trim() : getFieldValue(item);
        return accumulator;
    }, {});
}

function setFieldInputValue(section, key, value, options = {}) {
    const {silent = false} = options;
    const input = document.getElementById(getFieldId({section, key}));
    if (!input) return;
    input.value = value;
    if (input.tagName === 'SELECT') {
        const matchedIndex = Array.from(input.options).findIndex(option => option.value === String(value));
        if (matchedIndex >= 0) input.selectedIndex = matchedIndex;
    }
    if (silent) {
        const card = document.querySelector(`.field[data-item-id="${section}.${key}"]`);
        const targetItem = CONFIG_SCHEMA.find(entry => entry.section === section && entry.key === key);
        if (card && targetItem) updateFieldState(card, targetItem, input.value);
        return;
    }
    input.dispatchEvent(new Event('input'));
    input.dispatchEvent(new Event('change'));
}

function refreshDisabledStates() {
    const values = getCurrentValueMap();
    CONFIG_SCHEMA.forEach(item => {
        const card = document.querySelector(`.field[data-item-id="${item.section}.${item.key}"]`);
        if (!card) return;
        const disabled = typeof item.disabledWhen === 'function' ? item.disabledWhen(values) : false;
        const hidden = typeof item.hiddenWhen === 'function' ? item.hiddenWhen(values) : false;
        card.hidden = hidden;
        card.classList.toggle('disabled', disabled);
        card.title = disabled && item.disabledReason ? getLocalizedText(item.disabledReason) : '';
        card.querySelectorAll('input, select, button').forEach(control => {
            control.disabled = disabled;
            control.title = disabled && item.disabledReason ? getLocalizedText(item.disabledReason) : '';
        });
    });

    document.querySelectorAll('.section .group').forEach(group => {
        const visibleFields = Array.from(group.querySelectorAll('.field')).filter(field => !field.hidden);
        group.hidden = visibleFields.length === 0;
    });

    const irEnabled = isEnabledValue(readValue(values, 'ir', 'enable'));
    const irSection = document.querySelector('.section[data-section="ir"]');
    if (irSection) {
        irSection.querySelectorAll('.field[data-item-id^="ir.ir"]').forEach(card => {
            const disabled = !irEnabled;
            card.classList.toggle('disabled', disabled);
            card.title = disabled ? getLocalizedText(getSchemaFieldI18n('ir', 'enable').description) : '';
            card.querySelectorAll('input, select, button').forEach(control => {
                control.disabled = disabled;
                control.title = disabled ? getLocalizedText(getSchemaFieldI18n('ir', 'enable').description) : '';
            });
        });
    }
}

function setMode(mode) {
    appState.mode = mode;
    applyMode();
}

function setLanguage(lang) {
    if (!LANGUAGE_META.some(item => item.id === lang)) return;
    appState.lang = lang;
    applyI18n();
}

function setThemeMode(mode) {
    if (!['auto', 'light', 'dark'].includes(mode)) return;
    appState.theme = mode;
    applyThemeMode();
}

function applyThemeMode() {
    document.documentElement.dataset.theme = appState.theme;
    updateToggleButtonState('[data-theme-switch] button', appState.theme);
}

function updateToggleButtonState(selector, activeValue) {
    document.querySelectorAll(selector).forEach(button => {
        button.classList.toggle('active', button.dataset.value === activeValue);
    });
}

function formatKeyCode(code) {
    return `0x${Number(code).toString(16).toUpperCase()}`;
}

function getVirtualKeyCode(event) {
    if (typeof event.keyCode === 'number' && event.keyCode > 0) return event.keyCode;
    if (typeof event.which === 'number' && event.which > 0) return event.which;
    return 0;
}

function stopKeyCapture(resetStatus = false) {
    if (appState.captureTarget && appState.captureTarget.button) {
        appState.captureTarget.button.classList.remove('capture-active');
        if (resetStatus) appState.captureTarget.button.title = '';
    }
    appState.captureTarget = null;
}

function startKeyCapture(target) {
    stopKeyCapture(false);
    appState.captureTarget = target;
    target.button.classList.add('capture-active');
    target.button.title = t('captureActive');
}

document.addEventListener('keydown', event => {
    if (!appState.captureTarget) return;
    event.preventDefault();
    if (event.key === 'Escape') {
        stopKeyCapture(true);
        return;
    }

    const code = getVirtualKeyCode(event);
    if (!code) return;
    const token = formatKeyCode(code);
    const {input, item, append, onChange} = appState.captureTarget;

    if (append && item.multipleKeys && input.value.trim()) {
        const tokens = input.value.split('|').map(part => part.trim()).filter(Boolean);
        tokens.push(token);
        input.value = [...new Set(tokens)].join('|');
    } else {
        input.value = token;
    }

    onChange();
    stopKeyCapture(true);
});

// 根据字段类型创建输入控件；后续新增 type 时优先扩展这里。
function createInput(item, value) {
    if (item.type === 'select') {
        const select = document.createElement('select');
        item.options.forEach(opt => {
            const optionElement = document.createElement('option');
            optionElement.value = opt.value;
            optionElement.textContent = getLocalizedText(opt.label);
            select.appendChild(optionElement);
        });
        select.value = value;
        return select;
    }

    const input = document.createElement('input');
    input.type = item.type === 'number'
        ? 'number'
        : item.type === 'url'
            ? 'url'
            : item.type === 'range'
                ? 'range'
                : 'text';
    if (item.min !== undefined) input.min = item.min;
    if (item.max !== undefined) input.max = item.max;
    if (item.step !== undefined) input.step = item.step;
    input.value = value;
    input.placeholder = getLocalizedText(item.placeholder) || t(`placeholder${item.type.charAt(0).toUpperCase()}${item.type.slice(1)}`) || t('placeholderText');
    input.spellcheck = false;
    return input;
}

function createRangeInputControls(input, item, onChange) {
    const row = createTextNode('div', 'range-input-row');
    const numberInput = document.createElement('input');
    numberInput.type = 'number';
    numberInput.value = input.value;
    if (item.min !== undefined) numberInput.min = item.min;
    if (item.max !== undefined) numberInput.max = item.max;
    if (item.step !== undefined) numberInput.step = item.step;

    input.addEventListener('input', () => {
        numberInput.value = input.value;
        onChange();
    });
    input.addEventListener('change', () => {
        numberInput.value = input.value;
        onChange();
    });
    numberInput.addEventListener('input', () => {
        input.value = numberInput.value;
        onChange();
    });
    numberInput.addEventListener('change', () => {
        input.value = numberInput.value;
        onChange();
    });

    row.appendChild(input);
    row.appendChild(numberInput);
    return row;
}

function clampRgbValue(value) {
    const number = Number.parseInt(String(value ?? '').trim(), 10);
    if (Number.isNaN(number)) return 0;
    return Math.max(0, Math.min(255, number));
}

function rgbToHex(red, green, blue) {
    return `#${[red, green, blue].map(value => clampRgbValue(value).toString(16).padStart(2, '0')).join('')}`;
}

function normalizeHexColor(value) {
    const raw = String(value ?? '').trim().replace(/^#/, '');
    if (!/^[0-9a-f]{6}$/i.test(raw)) return null;
    return raw.toLowerCase();
}

function createColorProfileControls() {
    const row = createTextNode('div', 'color-input-row');
    const colorInput = document.createElement('input');
    colorInput.type = 'color';
    const hexInput = document.createElement('input');
    hexInput.type = 'text';
    hexInput.spellcheck = false;
    hexInput.placeholder = '39c5bb';
    hexInput.maxLength = 7;

    const redInput = document.getElementById(getFieldId({section: 'zhousensor', key: 'side_red'}));
    const greenInput = document.getElementById(getFieldId({section: 'zhousensor', key: 'side_green'}));
    const blueInput = document.getElementById(getFieldId({section: 'zhousensor', key: 'side_blue'}));

    const numberInputs = [redInput, greenInput, blueInput].map(source => {
        const input = document.createElement('input');
        input.type = 'number';
        input.min = '0';
        input.max = '255';
        input.step = '1';
        return input;
    });

    const syncFromFields = () => {
        const red = clampRgbValue(redInput ? redInput.value : 0);
        const green = clampRgbValue(greenInput ? greenInput.value : 0);
        const blue = clampRgbValue(blueInput ? blueInput.value : 0);
        colorInput.value = rgbToHex(red, green, blue);
        hexInput.value = rgbToHex(red, green, blue).slice(1).toLowerCase();
        numberInputs[0].value = String(red);
        numberInputs[1].value = String(green);
        numberInputs[2].value = String(blue);
    };

    const applyRgb = (red, green, blue) => {
        setFieldInputValue('zhousensor', 'side_red', String(clampRgbValue(red)));
        setFieldInputValue('zhousensor', 'side_green', String(clampRgbValue(green)));
        setFieldInputValue('zhousensor', 'side_blue', String(clampRgbValue(blue)));
        syncFromFields();
    };

    colorInput.addEventListener('input', () => {
        const value = colorInput.value || '#000000';
        applyRgb(parseInt(value.slice(1, 3), 16), parseInt(value.slice(3, 5), 16), parseInt(value.slice(5, 7), 16));
    });

    hexInput.addEventListener('input', () => {
        const normalized = normalizeHexColor(hexInput.value);
        if (!normalized) return;
        applyRgb(
            parseInt(normalized.slice(0, 2), 16),
            parseInt(normalized.slice(2, 4), 16),
            parseInt(normalized.slice(4, 6), 16)
        );
    });

    numberInputs.forEach((input, index) => {
        input.addEventListener('input', () => {
            const values = numberInputs.map(item => clampRgbValue(item.value));
            values[index] = clampRgbValue(input.value);
            applyRgb(values[0], values[1], values[2]);
        });
    });

    syncFromFields();
    row.appendChild(colorInput);
    row.appendChild(hexInput);
    numberInputs.forEach(input => row.appendChild(input));
    return row;
}

function createKeyInputControls(input, item, onChange) {
    const row = createTextNode('div', `key-input-row ${item.multipleKeys ? '' : 'single-extra'}`.trim());
    row.appendChild(input);
    row.appendChild(createKeyCaptureButton(t('capture'), button => ({
        input,
        item,
        append: false,
        button,
        onChange
    })));

    if (item.multipleKeys) {
        row.appendChild(createKeyCaptureButton(t('append'), button => ({
            input,
            item,
            append: true,
            button,
            onChange
        })));
    }

    return row;
}

function getPathPresetStateKey(item) {
    return `${item.section}.${item.key}`;
}

function inferPathPresetState(item, value) {
    const presets = item.pathPresets || [];
    const current = String(value ?? '');
    const matched = presets.find(preset => preset.value === current);
    const saved = appState.pathPresetState[getPathPresetStateKey(item)] || {};
    return {
        selectedId: matched ? matched.id : 'custom',
        lastPresetId: matched ? matched.id : (saved.lastPresetId || presets[0]?.id || ''),
        customValue: matched ? '' : current
    };
}

function createPathPresetControls(input, item, onChange, descNode) {
    const row = createTextNode('div', 'path-preset-row');
    const stateKey = getPathPresetStateKey(item);
    const initial = inferPathPresetState(item, input.value);
    appState.pathPresetState[stateKey] = initial;

    const select = document.createElement('select');
    (item.pathPresets || []).forEach(preset => {
        const optionElement = document.createElement('option');
        optionElement.value = preset.id;
        optionElement.textContent = getLocalizedText(preset.label);
        select.appendChild(optionElement);
    });
    const customOption = document.createElement('option');
    customOption.value = 'custom';
    customOption.textContent = getLocalizedText(makeLocaleEntry({
        zh: '自定义',
        en: 'Custom',
        ja: 'カスタム',
        ko: '사용자 지정',
        zhTw: '自訂',
        zhHk: '自訂'
    }));
    select.appendChild(customOption);

    const customInput = document.createElement('input');
    customInput.type = 'text';
    customInput.spellcheck = false;
    customInput.placeholder = t('placeholderPath');
    customInput.value = initial.customValue;

    const applyPresetDescription = presetId => {
        const descriptionPreset = (item.pathPresets || []).find(entry => entry.id === presetId);
        if (descNode && descriptionPreset?.description) {
            descNode.textContent = getLocalizedText(descriptionPreset.description);
        }
    };

    const syncVisibility = () => {
        customInput.hidden = select.value !== 'custom';
    };

    select.value = initial.selectedId;
    applyPresetDescription(initial.selectedId === 'custom' ? initial.lastPresetId : initial.selectedId);
    syncVisibility();

    select.addEventListener('change', () => {
        const state = appState.pathPresetState[stateKey] || {...initial};
        if (select.value === 'custom') {
            state.selectedId = 'custom';
            input.value = customInput.value.trim();
            applyPresetDescription(state.lastPresetId);
        } else {
            const preset = (item.pathPresets || []).find(entry => entry.id === select.value);
            state.selectedId = select.value;
            state.lastPresetId = select.value;
            input.value = preset ? preset.value : '';
            applyPresetDescription(select.value);
        }
        appState.pathPresetState[stateKey] = state;
        syncVisibility();
        onChange();
    });

    customInput.addEventListener('input', () => {
        if (select.value !== 'custom') return;
        input.value = customInput.value.trim();
        onChange();
    });

    row.appendChild(select);
    row.appendChild(customInput);
    return row;
}

function createProfileControls(item) {
    if (item.control === 'color') return createColorProfileControls();
    const row = createTextNode('div', 'profile-buttons');
    (item.profiles || []).forEach(profile => {
        const button = createTextNode('button', '', getLocalizedText(profile.label));
        button.type = 'button';
        button.addEventListener('click', () => {
            Object.entries(profile.values || {}).forEach(([target, nextValue]) => {
                const [section, key] = target.split('.');
                const resolvedValue = typeof nextValue === 'object' && nextValue !== null ? getLocalizedText(nextValue) : String(nextValue);
                setFieldInputValue(section, key, resolvedValue);
            });
            refreshDisabledStates();
            updateSummary();
        });
        row.appendChild(button);
    });
    return row;
}

function syncLinkedFieldRules(item, input) {
    if (item.section === 'gpio' && (item.key === 'dipsw2' || item.key === 'dipsw3')) {
        const targetKey = item.key === 'dipsw2' ? 'dipsw3' : 'dipsw2';
        const targetInput = document.getElementById(getFieldId({section: 'gpio', key: targetKey}));
        if (targetInput && targetInput.value !== input.value) {
            setFieldInputValue('gpio', targetKey, input.value, {silent: true});
        }
    }
}

function applyWizardConfig() {
    const config = buildDefaultConfigObject();
    const inputMode = elements.wizardInputMode.value;
    const airMode = elements.wizardAirMode.value;
    const controller = elements.wizardController.value;
    const aimeMode = elements.wizardAimeMode.value === 'hinata-native' ? 'serial' : elements.wizardAimeMode.value;
    const refreshRate = elements.wizardRefreshRate.value;
    const windowMode = elements.wizardWindowMode.value;
    const overlay = elements.wizardOverlay.value;
    const server = getWizardServerValue();
    const serverPreset = getWizardServerPresetMeta();
    const keychipId = elements.wizardKeychipId.value.trim();

    if (inputMode === 'native') {
        config.io4.enable = '0';
        config.slider.enable = '0';
    }

    if (airMode === 'individual') {
        config.io3.ir = '0';
        config.ir.enable = '1';
    } else {
        config.io3.ir = '0x20';
        config.ir.enable = '0';
    }

    if (controller === 'yubideck') {
        config.aime.enable = '1';
        config.aimeio.path = 'chunicontroller.dll';
        config.zhousensor.real_aime = '1';
    } else if (aimeMode === 'serial') {
        config.aime.enable = '0';
    } else if (aimeMode === 'hinata-io') {
        config.aime.enable = '1';
        config.aimeio.path = 'aimeio_hinata.dll';
    } else if (aimeMode === 'dll') {
        config.aime.enable = '1';
    } else {
        config.aime.enable = '1';
    }

    if (refreshRate === '120') {
        config.gpio.dipsw2 = '0';
        config.gpio.dipsw3 = '0';
    } else {
        config.gpio.dipsw2 = '1';
        config.gpio.dipsw3 = '1';
    }

    if (windowMode === 'fullscreen') {
        config.gfx.windowed = '0';
        config.gfx.borderless_windowed = '0';
    } else if (windowMode === 'borderless') {
        config.gfx.windowed = '1';
        config.gfx.borderless_windowed = '1';
    } else if (windowMode === 'windowed') {
        config.gfx.windowed = '1';
        config.gfx.borderless_windowed = '0';
    }

    if (overlay === '1') {
        config.overlay.enable = '1';
    } else {
        config.overlay.enable = '0';
    }

    if (server) config.dns.default = server;
    if (serverPreset && serverPreset.replaceHost !== null) {
        config.dns.replaceHost = serverPreset.replaceHost;
    }
    if (keychipId) config.keychip.id = keychipId;
    const mergedConfig = applyTemplateOverrides(config);

    const presentSections = new Set(Object.keys(mergedConfig));
    initEditor({config: mergedConfig, presentSections}, '');
}

function cloneConfigObject(config = {}) {
    return Object.fromEntries(Object.entries(config).map(([section, values]) => [section, {...values}]));
}

function applyTemplateOverrides(config = {}) {
    const next = cloneConfigObject(config);
    Object.entries(INITIAL_URL_TEMPLATE.overrides || {}).forEach(([section, values]) => {
        if (!next[section]) next[section] = {};
        Object.entries(values || {}).forEach(([key, value]) => {
            next[section][key] = value;
        });
    });
    return next;
}

function updateSummary() {
    const modifiedEntries = getModifiedEntries();
    const modifiedCount = modifiedEntries.length;
    document.getElementById('meta-file-value').textContent = appState.sourceFileName || t('fileDefault');
    document.getElementById('meta-modified-value').textContent = String(modifiedCount);
    document.getElementById('meta-missing-value').textContent = String(appState.missingSections.length);
    renderChangesPanel(modifiedEntries);
    elements.changesPanel.hidden = !appState.changesPanelOpen;
    elements.changesToggleBtn.textContent = appState.changesPanelOpen ? t('changesHide') : t('changesToggle');
}

function updateFieldState(card, item, value) {
    card.classList.toggle('modified', isModified(item, value));
}

// 普通字段渲染：大多数 text / select / key 类型都走这里。
function createNormalField(item) {
    const value = getFieldValue(item);
    const card = document.createElement('div');
    card.className = 'field';
    if (item.fullRow) card.classList.add('full-row');
    card.id = getItemAnchorId(item);
    card.dataset.itemId = `${item.section}.${item.key}`;
    card.dataset.advanced = item.advanced ? '1' : '0';
    if (isModified(item, value)) card.classList.add('modified');

    const label = document.createElement('label');
    label.className = 'field-label';
    label.htmlFor = getFieldId(item);
    label.appendChild(createTextNode('span', 'field-label-key', item.key));

    const translatedLabel = getLocalizedText(item.label);
    if (translatedLabel && translatedLabel !== item.key) {
        label.appendChild(createTextNode('span', 'field-label-text', translatedLabel));
    }

    card.appendChild(label);

    const description = getLocalizedText(item.description);
    let desc = null;
    if (description) {
        desc = document.createElement('div');
        desc.className = 'field-desc';
        desc.textContent = description;
        card.appendChild(desc);
    }

    const controlWrap = document.createElement('div');
    const input = createInput(item, value);
    input.id = getFieldId(item);
    input.dataset.section = item.section;
    input.dataset.key = item.key;

    const onChange = () => {
        syncLinkedFieldRules(item, input);
        updateFieldState(card, item, input.value);
        refreshDisabledStates();
        syncKeychipPortalLinks();
        updateSummary();
    };

    if (item.type === 'profile') {
        controlWrap.appendChild(createProfileControls(item));
    } else if (item.type === 'path' && item.pathPresets) {
        input.className = 'sr-only';
        controlWrap.appendChild(input);
        controlWrap.appendChild(createPathPresetControls(input, item, onChange, desc));
    } else if (item.type === 'key') {
        controlWrap.appendChild(createKeyInputControls(input, item, onChange));
    } else if (item.type === 'range') {
        controlWrap.appendChild(createRangeInputControls(input, item, onChange));
    } else {
        controlWrap.appendChild(input);
    }

    if (item.type !== 'profile') {
        input.addEventListener('input', onChange);
        input.addEventListener('change', onChange);
    }

    const help = document.createElement('div');
    help.className = 'field-help';
    help.textContent = item.type === 'profile'
        ? ''
        : item.type === 'key'
            ? (item.multipleKeys ? t('keyHintMulti') : t('keyHintSingle'))
            : (item.default !== '' ? `${t('usingDefault')}: ${item.default}` : '');
    if (help.textContent) controlWrap.appendChild(help);

    if (item.section === 'keychip' && item.key === 'id') {
        const portalLink = document.createElement('a');
        portalLink.id = 'field-keychip-id-link';
        portalLink.className = 'wizard-link';
        portalLink.href = '#';
        portalLink.target = '_blank';
        portalLink.rel = 'noopener noreferrer';
        portalLink.hidden = true;
        portalLink.textContent = t('wizardKeychipLink');
        controlWrap.appendChild(portalLink);
    }

    if (item.section === 'dns' && item.key === 'default') {
        const dnsJumpLink = document.createElement('a');
        dnsJumpLink.id = 'field-dns-default-keychip-link';
        dnsJumpLink.className = 'wizard-link';
        dnsJumpLink.href = `#${getItemAnchorId({section: 'keychip', key: 'id'})}`;
        dnsJumpLink.hidden = true;
        dnsJumpLink.textContent = t('dnsKeychipJump');
        controlWrap.appendChild(dnsJumpLink);
    }

    card.appendChild(controlWrap);
    return card;
}

// Slider 特殊渲染：使用按钮矩阵，而不是通用输入卡片。
function createSliderSection(items) {
    const section = createSectionShell('slider');
    const body = section.querySelector('.section-body');

    const normalGroups = [...new Set(items.filter(item => item.group !== 'slider').map(item => item.group))]
        .sort((left, right) => getGroupMeta(left).order - getGroupMeta(right).order);

    normalGroups.forEach(groupName => {
        const groupItems = items.filter(item => item.group === groupName);
        const hasAdvancedFields = groupItems.some(item => item.advanced);
        const titleText = getGroupMeta(groupName).labelKey ? t(getGroupMeta(groupName).labelKey) : groupName;
        const {group, grid} = createGroupContainer('slider', groupName, titleText, {
            expandable: hasAdvancedFields,
            compact: groupName === 'input' || groupName === 'switches'
        });

        groupItems.forEach(item => {
            const fieldNode = createNormalField(item);
            if (item.advanced) fieldNode.dataset.advanced = '1';
            grid.appendChild(fieldNode);
        });

        body.appendChild(group);
    });

    const {group} = createGroupContainer('slider', 'slider', t('groupSlider'), {expandable: true, withGrid: false});

    const help = document.createElement('div');
    help.className = 'section-footnote';
    help.textContent = `${t('sliderHelp')} ${t('sliderFootnote')}`;
    group.appendChild(help);

    const grid = document.createElement('div');
    grid.className = 'slider-grid';

    items.filter(item => item.group === 'slider').forEach(item => {
        const value = getFieldValue(item);
        const cell = document.createElement('div');
        cell.className = 'slider-cell';
        cell.dataset.itemId = `${item.section}.${item.key}`;
        cell.dataset.advanced = '1';

        const label = document.createElement('div');
        label.className = 'slider-index';
        label.textContent = item.key;
        cell.appendChild(label);

        const hiddenInput = document.createElement('input');
        hiddenInput.type = 'text';
        hiddenInput.value = value;
        hiddenInput.className = 'sr-only';
        hiddenInput.id = getFieldId(item);
        hiddenInput.dataset.section = item.section;
        hiddenInput.dataset.key = item.key;
        cell.appendChild(hiddenInput);

        const button = document.createElement('button');
        button.type = 'button';
        button.className = 'slider-button';

        const syncButton = () => {
            const current = hiddenInput.value.trim();
            button.textContent = current || t('sliderUnset');
            button.classList.toggle('modified', isModified(item, current));
        };

        const onChange = () => {
            syncButton();
            updateSummary();
        };

        button.addEventListener('click', () => startKeyCapture({
            input: hiddenInput,
            item,
            append: false,
            button,
            onChange
        }));
        button.addEventListener('contextmenu', event => {
            event.preventDefault();
            hiddenInput.value = '';
            onChange();
        });

        syncButton();
        cell.appendChild(button);
        grid.appendChild(cell);
    });

    group.appendChild(grid);
    body.appendChild(group);
    return section;
}

function getDynamicListValues(sectionName) {
    const values = appState.dynamicLists[sectionName];

    if (Array.isArray(values) && values.length > 0) {
        return values;
    }

    if (appState.dynamicListsInitialized.has(sectionName)) {
        return values || [];
    }

    return getDynamicListBaseline(sectionName);
}

function setDynamicListValues(sectionName, values) {
    appState.dynamicLists[sectionName] = values;
}

function getDynamicListBaseline(sectionName) {
    const importedValues = getImportedDynamicList(sectionName);
    if (importedValues.length > 0) {
        return importedValues.slice(0, DYNAMIC_LIST_SECTIONS[sectionName].max);
    }

    return (DYNAMIC_LIST_SECTIONS[sectionName].defaultValues || [])
        .slice(0, DYNAMIC_LIST_SECTIONS[sectionName].max);
}

function getImportedDynamicList(sectionName) {
    const sectionData = appState.importedData[sectionName] || appState.importedData[sectionName.toLowerCase()] || {};
    return Object.entries(sectionData)
        .filter(([key]) => key.toLowerCase().startsWith('dll'))
        .sort((left, right) => parseInt(left[0].replace(/\D/g, ''), 10) - parseInt(right[0].replace(/\D/g, ''), 10))
        .map(([, value]) => value);
}

function ensureDynamicLists() {
    Object.keys(DYNAMIC_LIST_SECTIONS).forEach(sectionName => {
        if (appState.dynamicListsInitialized.has(sectionName)) return;
        setDynamicListValues(sectionName, getDynamicListBaseline(sectionName));
        appState.dynamicListsInitialized.add(sectionName);
    });
}

function getDynamicListDiffCount() {
    const current = getDynamicListValues('chuniio-mux');
    const baseline = getDynamicListBaseline('chuniio-mux');
    const max = Math.max(current.length, baseline.length);
    let count = 0;
    for (let i = 0; i < max; i += 1) {
        if ((current[i] || '').trim() !== (baseline[i] || '').trim()) count += 1;
    }
    return count;
}

// 列表型 section 渲染：例如 chuniio-mux 这种需要按需添加行的配置。
function createDynamicListSection(sectionName) {
    const section = createSectionShell(sectionName);
    const body = section.querySelector('.section-body');
    const config = DYNAMIC_LIST_SECTIONS[sectionName];
    const {group} = createGroupContainer(sectionName, config.group, t('groupList'), {
        expandable: config.advanced,
        withGrid: false
    });

    const toolbar = document.createElement('div');
    toolbar.className = 'list-toolbar';
    const addButton = document.createElement('button');
    addButton.type = 'button';
    addButton.textContent = t('addDll');
    toolbar.appendChild(addButton);
    group.appendChild(toolbar);

    const list = document.createElement('div');
    list.className = 'list-items';
    group.appendChild(list);

    const renderRows = () => {
        const values = getDynamicListValues(sectionName);
        list.innerHTML = '';
        if (!values.length) {
            const empty = document.createElement('div');
            empty.className = 'list-item muted';
            empty.textContent = t('noListItems');
            list.appendChild(empty);
        }

        values.forEach((rowValue, index) => {
            const row = document.createElement('div');
            row.className = 'list-item';
            row.dataset.listKey = `${config.prefix}${index + 1}`;
            if (config.advanced) row.dataset.advanced = '1';

            const label = document.createElement('div');
            label.textContent = `${config.prefix}${index + 1}`;
            row.appendChild(label);

            const input = document.createElement('input');
            input.type = 'text';
            input.value = rowValue;
            input.placeholder = 'chunicontroller.dll';
            input.addEventListener('input', () => {
                const next = [...getDynamicListValues(sectionName)];
                next[index] = input.value;
                setDynamicListValues(sectionName, next);
                updateSummary();
            });
            row.appendChild(input);

            const removeButton = document.createElement('button');
            removeButton.type = 'button';
            removeButton.textContent = t('remove');
            removeButton.addEventListener('click', () => {
                const next = [...getDynamicListValues(sectionName)];
                next.splice(index, 1);
                setDynamicListValues(sectionName, next);
                renderRows();
                applyMode();
                updateSummary();
            });
            row.appendChild(removeButton);
            list.appendChild(row);
        });
    };

    addButton.addEventListener('click', () => {
        const current = [...getDynamicListValues(sectionName)];
        if (current.length >= config.max) return;
        current.push('');
        setDynamicListValues(sectionName, current);
        renderRows();
        applyMode();
        updateSummary();
    });

    renderRows();
    body.appendChild(group);
    return section;
}

// section 外壳：统一处理 section 标题、备注和折叠交互。
function createSectionShell(sectionName) {
    const section = document.createElement('section');
    section.className = 'section';
    section.dataset.section = sectionName;
    section.id = getSectionAnchorId(sectionName);
    const meta = getSectionMeta(sectionName);

    const head = document.createElement('div');
    head.className = 'section-head toggleable';
    const titleWrap = createTextNode('div', '');
    titleWrap.appendChild(createTextNode('div', 'section-title', `[${sectionName}]`));
    if (meta.note) {
        titleWrap.appendChild(createTextNode('div', 'section-note', getLocalizedText(meta.note)));
    }
    head.appendChild(titleWrap);

    const note = createTextNode('span', 'section-toggle-note');
    note.dataset.role = 'section-toggle-note';
    head.appendChild(note);
    head.addEventListener('click', () => toggleSectionCollapsed(sectionName));
    section.appendChild(head);

    const body = document.createElement('div');
    body.className = 'section-body';
    section.appendChild(body);
    return section;
}

// 普通 section 渲染：先按 group 分组，再在组内渲染字段。
function createGroupedSection(sectionName, items) {
    const section = createSectionShell(sectionName);
    const body = section.querySelector('.section-body');
    const groups = [...new Set(items.map(item => item.group))].sort((left, right) => getGroupMeta(left).order - getGroupMeta(right).order);

    groups.forEach(groupName => {
        const groupItems = items.filter(item => item.group === groupName);
        const hasAdvancedFields = groupItems.some(item => item.advanced);
        const titleText = getGroupMeta(groupName).labelKey ? t(getGroupMeta(groupName).labelKey) : groupName;
        const {group, grid} = createGroupContainer(sectionName, groupName, titleText, {
            expandable: hasAdvancedFields,
            compact: groupName === 'input' || groupName === 'switches'
        });
        groupItems.forEach(item => {
            const fieldNode = createNormalField(item);
            if (item.advanced) fieldNode.dataset.advanced = '1';
            grid.appendChild(fieldNode);
        });
        group.appendChild(grid);
        body.appendChild(group);
    });

    if (sectionName === 'brokenithm') {
        body.appendChild(createBrokenithmObsHelper());
    }

    return section;
}

function createBrokenithmObsHelper() {
    const isZh = ['zh', 'zhTw', 'zhHk'].includes(getCurrentLang());
    const box = document.createElement('div');
    box.className = 'obs-helper';

    const head = document.createElement('div');
    head.className = 'obs-helper-head';
    head.appendChild(createTextNode(
        'div',
        'obs-helper-title',
        isZh ? 'OBS 直播浏览器源地址（120Hz SSE）' : 'OBS Browser Source URLs (120Hz SSE)'
    ));

    const enableBtn = document.createElement('button');
    enableBtn.type = 'button';
    enableBtn.className = 'secondary';
    enableBtn.textContent = isZh ? '一键开启 webServer=1' : 'Enable webServer=1';
    enableBtn.addEventListener('click', () => {
        setFieldInputValue('brokenithm', 'webServer', '1');
        syncUrls();
    });
    head.appendChild(enableBtn);
    box.appendChild(head);

    const hint = createTextNode('div', 'obs-helper-hint', '');
    box.appendChild(hint);

    const widgets = [
        {
            label: isZh ? 'OBS 挂件预览中心' : 'OBS Overlay Hub',
            path: '/obs'
        },
        {
            label: isZh ? '判定 HUD (540×150)' : 'Judgement HUD (540x150)',
            path: '/obs?widget=judgement&transparent=1'
        },
        {
            label: isZh ? '滑条 + Air 可视化 (800×170)' : 'Slider & Air Visualizer (800x170)',
            path: '/obs?widget=input&transparent=1'
        },
        {
            label: isZh ? '机台灯阵可视化 (760×260)' : 'Cabinet Billboard + Air (760x260)',
            path: '/obs?widget=cab&transparent=1&flipY=1'
        },
        {
            label: isZh ? '主播一体化底栏 (1080×90)' : 'All-in-One Streamer Bar (1080x90)',
            path: '/obs?widget=hud&transparent=1'
        }
    ];

    const list = document.createElement('div');
    list.className = 'obs-helper-list';
    const urlInputs = [];

    widgets.forEach(item => {
        const row = document.createElement('div');
        row.className = 'obs-helper-row';
        row.appendChild(createTextNode('div', 'obs-helper-label', item.label));

        const input = document.createElement('input');
        input.type = 'text';
        input.readOnly = true;
        input.className = 'obs-helper-url';
        input.dataset.obsPath = item.path;
        urlInputs.push(input);
        row.appendChild(input);

        const copyBtn = document.createElement('button');
        copyBtn.type = 'button';
        copyBtn.className = 'secondary';
        copyBtn.textContent = isZh ? '复制' : 'Copy';
        copyBtn.addEventListener('click', () => {
            input.select();
            if (navigator.clipboard && navigator.clipboard.writeText) {
                navigator.clipboard.writeText(input.value).catch(() => {});
            } else {
                try {
                    document.execCommand('copy');
                } catch (_) {}
            }
            const old = copyBtn.textContent;
            copyBtn.textContent = isZh ? '已复制' : 'Copied';
            setTimeout(() => {
                copyBtn.textContent = old;
            }, 1100);
        });
        row.appendChild(copyBtn);

        const openBtn = document.createElement('button');
        openBtn.type = 'button';
        openBtn.className = 'secondary';
        openBtn.textContent = isZh ? '打开' : 'Open';
        openBtn.addEventListener('click', () => {
            window.open(input.value, '_blank', 'noopener');
        });
        row.appendChild(openBtn);

        list.appendChild(row);
    });

    box.appendChild(list);

    function syncUrls() {
        const portEntry = appState.fieldEntries.get(getFieldLookupKey('brokenithm', 'port'));
        const webEntry = appState.fieldEntries.get(getFieldLookupKey('brokenithm', 'webServer'));
        const rawPort = (portEntry?.input?.value || '4420').trim();
        const port = /^\d+$/.test(rawPort) ? rawPort : '4420';
        const webEnabled = isEnabledValue(webEntry?.input?.value ?? '0');

        urlInputs.forEach(input => {
            input.value = `http://127.0.0.1:${port}${input.dataset.obsPath}`;
        });

        enableBtn.hidden = webEnabled;
        hint.textContent = webEnabled
            ? (isZh
                ? `已启用内置 Web 服务（端口 ${port}），启动游戏后可直接将下方地址添加为 OBS 浏览器源。`
                : `Built-in web server enabled on port ${port}. Add any URL below as an OBS Browser Source while the game is running.`)
            : (isZh
                ? `当前 webServer=0，需先开启 [brokenithm] webServer=1 才能在 OBS 中访问以下地址。`
                : `webServer is currently 0. Enable [brokenithm] webServer=1 to use these OBS Browser Sources.`);
    }

    const portInput = appState.fieldEntries.get(getFieldLookupKey('brokenithm', 'port'))?.input;
    const webInput = appState.fieldEntries.get(getFieldLookupKey('brokenithm', 'webServer'))?.input;
    if (portInput) {
        portInput.addEventListener('input', syncUrls);
        portInput.addEventListener('change', syncUrls);
    }
    if (webInput) {
        webInput.addEventListener('change', syncUrls);
    }

    syncUrls();
    return box;
}

// 主渲染入口：导入配置、切换语言、重建界面时都会调用。
