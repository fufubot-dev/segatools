STRIP32=i686-w64-mingw32-strip
STRIP64=x86_64-w64-mingw32-strip
WINPTHREAD32_SRC := $(shell sh -c 'if command -v i686-w64-mingw32-gcc-posix >/dev/null 2>&1; then i686-w64-mingw32-gcc-posix -print-file-name=libwinpthread-1.dll; else i686-w64-mingw32-gcc -print-file-name=libwinpthread-1.dll; fi')
WINPTHREAD64_SRC := $(shell sh -c 'if command -v x86_64-w64-mingw32-gcc-posix >/dev/null 2>&1; then x86_64-w64-mingw32-gcc-posix -print-file-name=libwinpthread-1.dll; else x86_64-w64-mingw32-gcc -print-file-name=libwinpthread-1.dll; fi')
INCLUDE_WINPTHREAD_DLLS ?= 1

$(BUILD_DIR_ZIP)/chuni.zip:
	$(V)echo ... $@
	$(V)mkdir -p $(BUILD_DIR_ZIP)/chuni
	$(V)mkdir -p $(BUILD_DIR_ZIP)/chuni/DEVICE
	$(V)cp $(BUILD_DIR_32)/subprojects/capnhook/inject/inject.exe \
		$(BUILD_DIR_32)/chunihook/chunihook.dll \
		$(DIST_DIR)/chuni/segatools.example.ini \
		$(DIST_DIR)/prepare-config.ps1 \
		$(DIST_DIR)/chuni/start.bat \
		$(BUILD_DIR_ZIP)/chuni
	$(V)cp $(BUILD_DIR_32)/chuniio/chuniio-mux.dll $(BUILD_DIR_ZIP)/chuni/
	$(V)cp $(BUILD_DIR_32)/chuniio/brokenithm.dll $(BUILD_DIR_ZIP)/chuni/
	$(V)if [ -d msys2_deps/opt/mingw32/bin ]; then cp msys2_deps/opt/mingw32/bin/libimobiledevice-1.0.dll \
		msys2_deps/opt/mingw32/bin/libimobiledevice-glue-1.0.dll \
		msys2_deps/opt/mingw32/bin/libusbmuxd-2.0.dll \
		msys2_deps/opt/mingw32/bin/libplist-2.0.dll \
		msys2_deps/opt/mingw32/bin/libssl-3.dll \
		msys2_deps/opt/mingw32/bin/libcrypto-3.dll \
		msys2_deps/opt/mingw32/bin/libwinpthread-1.dll \
		$(BUILD_DIR_ZIP)/chuni/; fi
	$(V)cp pki/billing.pub \
		pki/ca.crt \
    	$(BUILD_DIR_ZIP)/chuni/DEVICE
	$(V)$(STRIP32) $(BUILD_DIR_ZIP)/chuni/*.{exe,dll}
	$(V)cd $(BUILD_DIR_ZIP)/chuni ; zip -r ../chuni.zip *

$(BUILD_DIR_ZIP)/chusan.zip:
	$(V)echo ... $@
	$(V)rm -rf $(BUILD_DIR_ZIP)/chusan
	$(V)mkdir -p $(BUILD_DIR_ZIP)/chusan/DEVICE
	$(V)python3 scripts/build-config-html.py --src web/chusan-config/index.html --out $(BUILD_DIR_ZIP)/chusan/config.html
	$(V)cp $(DIST_DIR)/chusan/segatools.example.ini $(DIST_DIR)/prepare-config.ps1 $(DIST_DIR)/chusan/readme.txt $(DIST_DIR)/chusan/start.bat $(DIST_DIR)/chusan/config_hook.json $(BUILD_DIR_ZIP)/chusan
	$(V)cp $(BUILD_DIR_32)/subprojects/capnhook/inject/inject.exe $(BUILD_DIR_ZIP)/chusan/inject_x86.exe
	$(V)cp $(BUILD_DIR_64)/subprojects/capnhook/inject/inject.exe $(BUILD_DIR_ZIP)/chusan/inject_x64.exe
	$(V)cp $(BUILD_DIR_32)/chusanhook/chusanhook.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_64)/chusanhook/chusanamhook.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_32)/chuniio/chuniio.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_32)/chuniio/chuniio-mux.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_32)/chuniio/brokenithm.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_32)/chuniio/nativepassthrough.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)if [ -d msys2_deps/opt/mingw32/bin ]; then cp msys2_deps/opt/mingw32/bin/libimobiledevice-1.0.dll \
		msys2_deps/opt/mingw32/bin/libimobiledevice-glue-1.0.dll \
		msys2_deps/opt/mingw32/bin/libusbmuxd-2.0.dll \
		msys2_deps/opt/mingw32/bin/libplist-2.0.dll \
		msys2_deps/opt/mingw32/bin/libssl-3.dll \
		msys2_deps/opt/mingw32/bin/libcrypto-3.dll \
		$(BUILD_DIR_ZIP)/chusan/; fi
ifeq ($(INCLUDE_WINPTHREAD_DLLS),1)
	$(V)cp "$(WINPTHREAD32_SRC)" $(BUILD_DIR_ZIP)/chusan/libwinpthread32.dll
	$(V)cp "$(WINPTHREAD64_SRC)" $(BUILD_DIR_ZIP)/chusan/libwinpthread64.dll
	$(V)$(PATCH_PE_IMPORT) \
		$(BUILD_DIR_ZIP)/chusan/chusanhook.dll \
		libwinpthread-1.dll \
		libwinpthread32.dll
	$(V)$(PATCH_PE_IMPORT) \
		$(BUILD_DIR_ZIP)/chusan/chusanamhook.dll \
		libwinpthread-1.dll \
		libwinpthread64.dll
endif
	$(V)cp $(BUILD_DIR_64)/aimeio/aimeio.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_64)/aimeio/aimeio-mux.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_64)/aimeio/aime2x.dll $(BUILD_DIR_ZIP)/chusan/
	$(V)cp $(BUILD_DIR_32)/aimeio/aimeio-mux.dll $(BUILD_DIR_ZIP)/chusan/aimeio-mux32.dll
	$(V)cp pki/billing.pub \
		pki/ca.crt \
    	$(BUILD_DIR_ZIP)/chusan/DEVICE
	$(V)$(STRIP32) \
		$(BUILD_DIR_ZIP)/chusan/inject_x86.exe \
		$(BUILD_DIR_ZIP)/chusan/chusanhook.dll \
		$(BUILD_DIR_ZIP)/chusan/chuniio.dll \
		$(BUILD_DIR_ZIP)/chusan/chuniio-mux.dll \
		$(BUILD_DIR_ZIP)/chusan/brokenithm.dll \
		$(BUILD_DIR_ZIP)/chusan/nativepassthrough.dll \
		$(BUILD_DIR_ZIP)/chusan/aimeio-mux32.dll
	$(V)if [ -f $(BUILD_DIR_ZIP)/chusan/libwinpthread32.dll ]; then $(STRIP32) $(BUILD_DIR_ZIP)/chusan/libwinpthread32.dll; fi
	$(V)$(STRIP64) \
		$(BUILD_DIR_ZIP)/chusan/inject_x64.exe \
		$(BUILD_DIR_ZIP)/chusan/chusanamhook.dll \
		$(BUILD_DIR_ZIP)/chusan/aimeio.dll \
		$(BUILD_DIR_ZIP)/chusan/aimeio-mux.dll \
		$(BUILD_DIR_ZIP)/chusan/aime2x.dll
	$(V)if [ -f $(BUILD_DIR_ZIP)/chusan/libwinpthread64.dll ]; then $(STRIP64) $(BUILD_DIR_ZIP)/chusan/libwinpthread64.dll; fi
	$(V)cd $(BUILD_DIR_ZIP)/chusan ; zip -r ../chusan.zip *

$(BUILD_DIR_ZIP)/idz.zip:
	$(V)echo ... $@
	$(V)mkdir -p $(BUILD_DIR_ZIP)/idz
	$(V)mkdir -p $(BUILD_DIR_ZIP)/idz/DEVICE
	$(V)cp $(BUILD_DIR_64)/subprojects/capnhook/inject/inject.exe \
		$(BUILD_DIR_64)/idzhook/idzhook.dll \
		$(DIST_DIR)/idz/segatools.example.ini \
		$(DIST_DIR)/prepare-config.ps1 \
		$(DIST_DIR)/idz/start.bat \
		$(BUILD_DIR_ZIP)/idz
	$(V)cp pki/billing.pub \
		pki/ca.crt \
    	$(BUILD_DIR_ZIP)/idz/DEVICE
	$(V)$(STRIP64) $(BUILD_DIR_ZIP)/idz/*.{exe,dll}
	$(V)cd $(BUILD_DIR_ZIP)/idz ; zip -r ../idz.zip *

$(BUILD_DIR_ZIP)/mai2.zip:
	$(V)echo ... $@
	$(V)mkdir -p $(BUILD_DIR_ZIP)/mai2
	$(V)mkdir -p $(BUILD_DIR_ZIP)/mai2/DEVICE
	$(V)cp $(BUILD_DIR_64)/subprojects/capnhook/inject/inject.exe \
		$(BUILD_DIR_64)/mai2hook/mai2hook.dll \
		$(DIST_DIR)/mai2/segatools.example.ini \
		$(DIST_DIR)/prepare-config.ps1 \
		$(DIST_DIR)/mai2/start.bat \
		$(BUILD_DIR_ZIP)/mai2
	$(V)cp pki/billing.pub \
		pki/ca.crt \
		$(BUILD_DIR_ZIP)/mai2/DEVICE
	$(V)$(STRIP64) $(BUILD_DIR_ZIP)/mai2/*.{exe,dll}
	$(V)cd $(BUILD_DIR_ZIP)/mai2 ; zip -r ../mai2.zip *

$(BUILD_DIR_ZIP)/mu3.zip:
	$(V)echo ... $@
	$(V)mkdir -p $(BUILD_DIR_ZIP)/mu3
	$(V)mkdir -p $(BUILD_DIR_ZIP)/mu3/DEVICE
	$(V)cp $(BUILD_DIR_64)/subprojects/capnhook/inject/inject.exe \
		$(BUILD_DIR_64)/mu3hook/mu3hook.dll \
		$(BUILD_DIR_64)/mu3io/mu3io.dll \
		$(DIST_DIR)/mu3/segatools.example.ini \
		$(DIST_DIR)/prepare-config.ps1 \
		$(DIST_DIR)/mu3/start.bat \
		$(BUILD_DIR_ZIP)/mu3
	$(V)cp pki/billing.pub \
		pki/ca.crt \
		$(BUILD_DIR_ZIP)/mu3/DEVICE
	$(V)$(STRIP64) $(BUILD_DIR_ZIP)/mu3/*.{exe,dll}
	$(V)cd $(BUILD_DIR_ZIP)/mu3 ; zip -r ../mu3.zip *

$(BUILD_DIR_ZIP)/cm.zip:
	$(V)echo ... $@
	$(V)mkdir -p $(BUILD_DIR_ZIP)/cm
	$(V)mkdir -p $(BUILD_DIR_ZIP)/cm/DEVICE
	$(V)cp $(BUILD_DIR_64)/subprojects/capnhook/inject/inject.exe \
		$(BUILD_DIR_64)/cmhook/cmhook.dll \
		$(DIST_DIR)/cm/segatools.example.ini \
		$(DIST_DIR)/prepare-config.ps1 \
		$(DIST_DIR)/cm/start.bat \
		$(BUILD_DIR_ZIP)/cm
	$(V)cp pki/billing.pub \
		pki/ca.crt \
		$(BUILD_DIR_ZIP)/cm/DEVICE
	$(V)$(STRIP64) $(BUILD_DIR_ZIP)/cm/*.{exe,dll}
	$(V)cd $(BUILD_DIR_ZIP)/cm ; zip -r ../cm.zip *

$(BUILD_DIR_ZIP)/doc.zip: \
		$(DOC_DIR)/config \
		$(DOC_DIR)/chunihook.md \
		$(DOC_DIR)/idzhook.md \
		| $(BUILD_DIR_ZIP)/
	$(V)echo ... $@
	$(V)zip -r $@ $^

$(BUILD_DIR_ZIP)/segatools.zip: \
		$(BUILD_DIR_ZIP)/chuni.zip \
		$(BUILD_DIR_ZIP)/chusan.zip \
		$(BUILD_DIR_ZIP)/doc.zip \
		$(BUILD_DIR_ZIP)/idz.zip \
		$(BUILD_DIR_ZIP)/mai2.zip \
		$(BUILD_DIR_ZIP)/mu3.zip \
		$(BUILD_DIR_ZIP)/cm.zip \
		README.md \

	$(V)echo ... $@
	$(V)zip -j $@ $^
