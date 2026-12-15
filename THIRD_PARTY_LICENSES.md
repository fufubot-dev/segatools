# Third-Party Licenses & Upstream Attributions

This repository builds upon upstream open-source projects and community
contributions. All third-party components retain their original copyrights
and licenses.

## Upstream Segatools Lineage

- **Segatools (Original Upstream, preserved through `26cf9aa`)**
  - Original author: **Tau** (`djhackersdev/segatools`).
  - Upstream contributors in preserved history: **icex2**, **Matt Bilker**, **Shiz**, **dogtopus**, **Bemani Witch**, **Karl**, **Will Toohey**, **Felix**, **James Liu**, **Sam Sun**, **seika1**.
- **Community Segatools Forks & Contributors**
  - Modules and compatibility improvements in this repository incorporate or build upon work from community forks and contributors, including:
    - **Fang Lu (`ilufang`)**, **samnyan**, **Sucareto / Sucaretto**, **Felix**, **MoeGrid**, **Bemani Witch**, **icex2**, **Treeskin**, **Spade Lushen**, **PollyBEAR**, **Raki Saionji**, **mahuyo**, **nerimoe**, **Kevin Trocolli (`Hay1tsme`)**, **kyoubate-haruka**, **Bottersnike**, **Kagamine Haku**, **zaphkito**.
    - **TeamTofuShop / dniel97** (`gfxhook` extensions, `unityhook` Doorstop integration, `chuniio` LED pipe/serial output architecture, and modern game hook patterns).

## Bundled Third-Party Libraries

### Dear ImGui (`external/imgui/`)
- License: **MIT License**
- Copyright (c) 2014-2025 Omar Cornut
- Full license text: `external/imgui/LICENSE.txt`

### cJSON (`cjson/`)
- License: **MIT License**
- Copyright (c) 2009-2017 Dave Gamble and cJSON contributors
- Full license header included in `cjson/cJSON.h` and `cjson/cJSON.c`.

### JSON5 (`chuniio/brokenithm-web-json5.h`)
- License: **MIT License**
- Copyright (c) 2012-2018 Aseem Kishore, and others (with bundled `core-js` helpers, Copyright (c) 2014-2019 Denis Pushkarev).

### UnityDoorstop (`unityhook/`)
- License: **CC0 1.0 Universal (Public Domain)**
- Based on UnityDoorstop (`NeighTools/UnityDoorstop`) and community segatools `unityhook` integration.

### Capnhook (`subprojects/capnhook.wrap`)
- Pulled via Meson subproject wrap from upstream `capnhook`.
