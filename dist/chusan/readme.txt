Segatools (Chusan) - Quick Notes
================================

1. Copy `segatools.example.ini` to `segatools.ini` and edit it for your setup
   (or open `config.html` in any browser and drag-and-drop `segatools.ini` onto
   the page to configure it visually).
2. Run `start.bat` to launch `amdaemon.exe` and `chusanApp.exe`.
   - To disable the automatic `prepare-config.ps1` config guard in `start.bat`,
     comment out `set "ENABLE_CONFIG_GUARD=1"` with `rem`.
3. For Brokenithm / OBS overlays, enable `[brokenithm]` in `segatools.ini` and
   open `http://127.0.0.1:<port>/` (or `/obs` for OBS Browser Sources).
   Do not expose the Brokenithm port to untrusted networks.
4. For third-party licenses and upstream credits, see `THIRD_PARTY_LICENSES.md`
   and `README.md` in the source repository.
