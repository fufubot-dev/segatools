SHELL := /bin/bash
V               ?= @

.DEFAULT_GOAL := help

BUILD_DIR := build
BUILD_DIR_32 := $(BUILD_DIR)/build32
BUILD_DIR_64 := $(BUILD_DIR)/build64
BUILD_DIR_DOCKER := $(BUILD_DIR)/docker
BUILD_DIR_CONTAINER_POSIX := $(BUILD_DIR)/container-posix
BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX := $(BUILD_DIR)/apple-container-posix-context
BUILD_DIR_32_POSIX := $(BUILD_DIR)/build32-posix
BUILD_DIR_64_POSIX := $(BUILD_DIR)/build64-posix
BUILD_DIR_DOCKER_POSIX := $(BUILD_DIR)/docker-posix
BUILD_DIR_ZIP := $(BUILD_DIR)/zip
BUILD_DIR_ZIP_POSIX := $(BUILD_DIR)/zip-posix
TOOLS_DIR := tools
TOOLS_BUILD_DIR := $(BUILD_DIR)/tools
TOOLS_BUILD_DIR_POSIX := $(BUILD_DIR)/tools-posix
PATCH_PE_IMPORT := $(TOOLS_BUILD_DIR)/patch-pe-import-name
PATCH_PE_IMPORT_POSIX := $(TOOLS_BUILD_DIR_POSIX)/patch-pe-import-name

DOC_DIR := doc

DIST_DIR := dist

DOCKER_CONTAINER_NAME := "segatools-build"
DOCKER_IMAGE_NAME     := "segatools:build"
DOCKER_CONTAINER_NAME_POSIX := "segatools-build-posix"
DOCKER_IMAGE_NAME_POSIX     := "segatools:build-posix"
APPLE_CONTAINER_NAME_POSIX := "segatools-build-container-posix"
APPLE_CONTAINER_IMAGE_NAME_POSIX := "segatools:build-container-posix"
APPLE_CONTAINER ?= /usr/local/bin/container

# -----------------------------------------------------------------------------
# Targets
# -----------------------------------------------------------------------------

include Package.mk

.PHONY: build # Build the project
build: $(PATCH_PE_IMPORT)
	$(V)meson setup --cross cross-mingw-32.txt $(MESON_EXTRA_ARGS) $(BUILD_DIR_32)
	$(V)ninja -C $(BUILD_DIR_32)
	$(V)meson setup --cross cross-mingw-64.txt $(MESON_EXTRA_ARGS) $(BUILD_DIR_64)
	$(V)ninja -C $(BUILD_DIR_64)

$(PATCH_PE_IMPORT): $(TOOLS_DIR)/patch-pe-import-name.c
	$(V)mkdir -p $(TOOLS_BUILD_DIR)
	$(V)cc -O2 -o $@ $<

ifneq ($(PATCH_PE_IMPORT),$(PATCH_PE_IMPORT_POSIX))
$(PATCH_PE_IMPORT_POSIX): $(TOOLS_DIR)/patch-pe-import-name.c
	$(V)mkdir -p $(TOOLS_BUILD_DIR_POSIX)
	$(V)cc -O2 -o $@ $<
endif

.PHONY: dist # Build and create a zip distribution package
dist: build zip

.PHONY: build-posix # Build the project using the Debian mingw-w64 posix toolchain
build-posix: $(PATCH_PE_IMPORT_POSIX)
	$(V)meson setup --cross cross-mingw-32-posix.txt $(MESON_EXTRA_ARGS) $(BUILD_DIR_32_POSIX)
	$(V)ninja -C $(BUILD_DIR_32_POSIX)
	$(V)meson setup --cross cross-mingw-64-posix.txt $(MESON_EXTRA_ARGS) $(BUILD_DIR_64_POSIX)
	$(V)ninja -C $(BUILD_DIR_64_POSIX)

.PHONY: dist-posix # Build and create a zip package using the Debian mingw-w64 posix toolchain
dist-posix: build-posix
	$(V)$(MAKE) BUILD_DIR_32=$(BUILD_DIR_32_POSIX) BUILD_DIR_64=$(BUILD_DIR_64_POSIX) BUILD_DIR_ZIP=$(BUILD_DIR_ZIP_POSIX) PATCH_PE_IMPORT=$(PATCH_PE_IMPORT_POSIX) INCLUDE_WINPTHREAD_DLLS=0 zip

.PHONY: zip # Create a zip distribution pacakge
zip: $(BUILD_DIR_ZIP)/segatools.zip

.PHONY: config-html # Bundle web/chusan-config into single-file config.html
config-html:
	$(V)python3 scripts/build-config-html.py --src web/chusan-config/index.html --out $(DIST_DIR)/chusan/config.html $(shell if [ -d fufubot-segatools-docs/docs/public/chusan ]; then echo "--out fufubot-segatools-docs/docs/public/chusan/config.html"; fi)

.PHONY: clean # Cleanup build output
clean:
	$(V)rm -rf $(BUILD_DIR) subprojects/capnhook

.PHONY: build-docker # Build the project in a docker container
build-docker:
	$(V)docker rm -f $(DOCKER_CONTAINER_NAME) 2> /dev/null || true
	$(V)docker build -t $(DOCKER_IMAGE_NAME) -f Dockerfile .
	$(V)docker create --name $(DOCKER_CONTAINER_NAME) $(DOCKER_IMAGE_NAME)
	$(V)rm -rf $(BUILD_DIR_DOCKER)
	$(V)mkdir -p $(BUILD_DIR_DOCKER)
	$(V)docker cp $(DOCKER_CONTAINER_NAME):/segatools/$(BUILD_DIR_ZIP) $(BUILD_DIR_DOCKER)

.PHONY: build-docker-posix # Build the project in a Debian Docker container using mingw-w64 posix
build-docker-posix:
	$(V)docker rm -f $(DOCKER_CONTAINER_NAME_POSIX) 2> /dev/null || true
	$(V)docker build -t $(DOCKER_IMAGE_NAME_POSIX) -f Dockerfile.debian-posix .
	$(V)docker create --name $(DOCKER_CONTAINER_NAME_POSIX) $(DOCKER_IMAGE_NAME_POSIX)
	$(V)rm -rf $(BUILD_DIR_DOCKER_POSIX)
	$(V)mkdir -p $(BUILD_DIR_DOCKER_POSIX)
	$(V)docker cp $(DOCKER_CONTAINER_NAME_POSIX):/segatools/$(BUILD_DIR_ZIP_POSIX) $(BUILD_DIR_DOCKER_POSIX)
	$(V)docker rm -f $(DOCKER_CONTAINER_NAME_POSIX) > /dev/null

.PHONY: build-container-posix # Build the project with Apple container using the Debian mingw-w64 posix toolchain
build-container-posix:
	$(V)$(APPLE_CONTAINER) delete --force $(APPLE_CONTAINER_NAME_POSIX) 2> /dev/null || true
	$(V)rm -rf $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX)
	$(V)mkdir -p $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX)
	$(V)rsync -a --exclude .git --exclude /$(BUILD_DIR)/ --exclude /build32/ --exclude /build64/ ./ $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX)/
	$(V)rm -f $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX)/.dockerignore $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX)/.gitignore
	$(V)(cd $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX) && $(APPLE_CONTAINER) build -t $(APPLE_CONTAINER_IMAGE_NAME_POSIX) -f Dockerfile.debian-posix .)
	$(V)rm -rf $(BUILD_DIR_APPLE_CONTAINER_CONTEXT_POSIX)
	$(V)$(APPLE_CONTAINER) run --detach --name $(APPLE_CONTAINER_NAME_POSIX) --entrypoint sleep $(APPLE_CONTAINER_IMAGE_NAME_POSIX) infinity
	$(V)rm -rf $(BUILD_DIR_CONTAINER_POSIX)
	$(V)mkdir -p $(BUILD_DIR_CONTAINER_POSIX)
	$(V)$(APPLE_CONTAINER) cp $(APPLE_CONTAINER_NAME_POSIX):/segatools/$(BUILD_DIR_ZIP_POSIX) $(CURDIR)/$(BUILD_DIR_CONTAINER_POSIX)
	$(V)$(APPLE_CONTAINER) delete --force $(APPLE_CONTAINER_NAME_POSIX) > /dev/null

# -----------------------------------------------------------------------------
# Utility, combo and alias targets
# -----------------------------------------------------------------------------

# Help screen note:
# Variables that need to be displayed in the help screen need to strictly
# follow the pattern "^[A-Z_]+ \?= .* # .*".
# Targets that need to be displayed in the help screen need to add a separate
# phony definition strictly following the pattern "^\.PHONY\: .* # .*".

.PHONY: help # Print help screen
help:
	$(V)echo segatools makefile.
	$(V)echo
	$(V)echo "Environment variables:"
	$(V)grep -E '^[A-Z_]+ \?\= .* #' Makefile | gawk 'match($$0, /([A-Z_]+) \?= [$$\(]*([^\)]*)[\)]{0,1} # (.*)/, a) { printf("  \033[0;35m%-25s \033[0;0m%-45s [%s]\n", a[1], a[3], a[2]) }'
	$(V)echo ""
	$(V)echo "Targets:"
	$(V)grep '^.PHONY: .* #' Makefile | gawk 'match($$0, /\.PHONY: (.*) # (.*)/, a) { printf("  \033[0;32m%-25s \033[0;0m%s\n", a[1], a[2]) }'
