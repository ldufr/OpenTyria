# Builds OpenTyria for Linux (native gcc/clang) and Windows (MinGW-w64 cross).
#
#   make                  # Linux, debug    -> build/linux/debug/OpenTyria
#   make windows          # Windows, debug  -> build/windows/debug/OpenTyria.exe
#   make all-platforms    # both
#   make CONFIG=release   # optimized build (works with any target)
#   make tests            # Linux build of the unit tests (COMPILE_TESTS)
#   make msgnames         # regenerate msgnames.h after changing opcodes.h
#   make NO_GUI=1         # Linux build without GTK (subcommands only)
#   make clean
#
# The Linux GUI needs GTK 3 development files (libgtk-3-dev / gtk3).
#
# The Visual Studio solution in vc/ is still the way to build with MSVC.

CONFIG ?= debug

SRC_DIR     := code/OpenTyria
MBEDTLS_DIR := deps/mbedtls-3.6.0
SQLITE_DIR  := deps/sqlite-amalgamation-3460000
MINIZ_DIR   := deps/miniz-3.0.2
# Must match the defines before `#include "miniz.h"` in build_open_tyria.c.
MINIZ_FLAGS := -DMINIZ_NO_ARCHIVE_APIS -DMINIZ_NO_ZLIB_COMPATIBLE_NAMES
MBEDTLS_SRC := $(wildcard $(MBEDTLS_DIR)/library/*.c)

ifeq ($(CONFIG),release)
  OPT_FLAGS := -O2 -DNDEBUG
else ifeq ($(CONFIG),debug)
  OPT_FLAGS := -O0 -g
else
  $(error CONFIG must be 'debug' or 'release', got '$(CONFIG)')
endif

COMMON_CFLAGS := -std=gnu11 $(OPT_FLAGS) -I$(MBEDTLS_DIR)/include

# The game protocol uses UTF-16 strings and the code writes them as L"..."
# literals, which MSVC and MinGW treat as 16-bit. Match that on Linux.
LINUX_CC      ?= cc
LINUX_CFLAGS  := $(COMMON_CFLAGS) -fshort-wchar -pthread
LINUX_LDLIBS  := -lm -pthread

# The GTK front end is a separate object compiled without -fshort-wchar.
ifeq ($(NO_GUI),1)
  LINUX_GUI_SRC    := $(SRC_DIR)/gui/gui_none.c
  LINUX_GUI_CFLAGS :=
  LINUX_GUI_LIBS   :=
else
  LINUX_GUI_SRC    := $(SRC_DIR)/gui/gui_gtk.c
  # FreeType loads the title font embedded in the executable.
  LINUX_GUI_CFLAGS := $(shell pkg-config --cflags gtk+-3.0 freetype2 2>/dev/null)
  LINUX_GUI_LIBS   := $(shell pkg-config --libs gtk+-3.0 freetype2 2>/dev/null)
  # Checked in the gui.o rule, so `make windows` works without GTK.
  ifeq ($(LINUX_GUI_LIBS),)
    LINUX_GUI_MISSING := 1
  endif
endif

WIN_CC        ?= x86_64-w64-mingw32-gcc
WIN_WINDRES   ?= x86_64-w64-mingw32-windres
WIN_CFLAGS    := $(COMMON_CFLAGS) -D_WIN32_WINNT=0x0601 -Wno-unknown-pragmas
# ntdll and bcrypt are listed in vc/OpenTyria.vcxproj; ws2_32 comes from a
# '#pragma comment(lib)' that MinGW ignores. -static avoids shipping MinGW DLLs.
# user32/gdi32/shell32/ole32/comctl32/comdlg32 are for the GUI, psapi for the
# reverse engineering tools.
WIN_LDLIBS    := -lws2_32 -lbcrypt -lntdll -luser32 -lgdi32 -lshell32 -lole32 -lcomctl32 -lcomdlg32 -lpsapi -static

LINUX_OUT := build/linux/$(CONFIG)
WIN_OUT   := build/windows/$(CONFIG)
TEST_OUT  := build/linux-tests/$(CONFIG)

.PHONY: linux windows all-platforms tests clean
linux:         $(LINUX_OUT)/OpenTyria
windows:       $(WIN_OUT)/OpenTyria.exe
tests:         $(TEST_OUT)/OpenTyria-tests
all-platforms: linux windows

# Unity build: build_open_tyria.c #includes every other source file, so it is
# rebuilt whenever any of them changes.
UNITY_DEPS := $(wildcard $(SRC_DIR)/*.c $(SRC_DIR)/*.h $(SRC_DIR)/linux/*.c $(SRC_DIR)/win32/*.c \
                         $(SRC_DIR)/launcher/*.c $(SRC_DIR)/launcher/*.h $(SRC_DIR)/gui/gui_win32.c \
                         $(SRC_DIR)/retools/*.c $(SRC_DIR)/retools/*.h $(MINIZ_DIR)/miniz.h)

# The message names in the traces. Generated from opcodes.h by the binary
# itself and committed since the binary includes them. Run `make msgnames`
# after changing opcodes.h (the msgnames test fails until then).
MSGNAMES := $(SRC_DIR)/msgnames.h
UNITY_DEPS += $(MSGNAMES)
.PHONY: msgnames
msgnames: $(LINUX_OUT)/OpenTyria
	$< gen-msgnames $(SRC_DIR)/opcodes.h -o $(MSGNAMES)

# The database migrations are built into the executable: with `.incbin` in
# launcher/DbMigrate.c on Linux and as resources on Windows.
DB_MIGRATIONS := $(wildcard db/*.sql)
UNITY_DEPS    += $(DB_MIGRATIONS)
UNITY_FLAGS   := -DDB_MIGRATIONS_SRC_DIR='"$(abspath db)"'

# The map manifests are built in the same way (see GmMapManifests.h).
MAP_MANIFESTS := $(wildcard data/maps/*.json)
UNITY_DEPS    += $(MAP_MANIFESTS)
UNITY_FLAGS   += -DGM_MAP_MANIFESTS_SRC_DIR='"$(abspath data/maps)"'

# The sqlite3 command-line shell, reachable as `OpenTyria sqlite3`.
SHELL_CFLAGS := -w -DSQLITE_SHELL_IS_UTF8=1 -Dmain=sqlite3_shell_main -I$(SQLITE_DIR)

# $(1) = output dir, $(2) = compiler, $(3) = cflags, $(4) = ldlibs,
# $(5) = binary name, $(6) = extra flags for the unity file,
# $(7) = extra objects (sqlite shell, GUI)
define platform_rules
$(1)/mbedtls/%.o: $(MBEDTLS_DIR)/library/%.c
	@mkdir -p $$(@D)
	$(2) $(3) -c $$< -o $$@

$(1)/sqlite3.o: $(SRC_DIR)/sqlite3.c
	@mkdir -p $$(@D)
	$(2) $(3) -w -c $$< -o $$@

$(1)/build_open_tyria.o: $(UNITY_DEPS)
	@mkdir -p $$(@D)
	$(2) $(3) $(UNITY_FLAGS) $(6) -c $(SRC_DIR)/build_open_tyria.c -o $$@

$(1)/miniz.o: $(MINIZ_DIR)/miniz.c $(MINIZ_DIR)/miniz.h
	@mkdir -p $$(@D)
	$(2) $(3) $(MINIZ_FLAGS) -w -c $$< -o $$@

$(1)/shell.o: $(SQLITE_DIR)/shell.c
	@mkdir -p $$(@D)
	$(2) $(filter-out -fshort-wchar,$(3)) $(SHELL_CFLAGS) -c $$< -o $$@

$(1)/$(5): $(1)/build_open_tyria.o $(1)/sqlite3.o $(1)/miniz.o $(7) $(patsubst $(MBEDTLS_DIR)/library/%.c,$(1)/mbedtls/%.o,$(MBEDTLS_SRC))
	$(2) $$(filter %.o,$$^) -o $$@ $(4)
endef

LINUX_GUI_OBJ := $(LINUX_OUT)/$(basename $(notdir $(LINUX_GUI_SRC))).o

# Stamp files hold a build setting and are only rewritten when it changes so
# anything depending on one is rebuilt exactly when that setting changes.
# $(1) = stamp path, $(2) = content
ifeq ($(filter clean,$(MAKECMDGOALS)),)
  update_stamp = $(shell mkdir -p $(dir $(1)) && (printf '%s\n' '$(subst ',,$(2))' | cmp -s - $(1) || printf '%s\n' '$(subst ',,$(2))' > $(1)))
endif

# Which GUI the Linux binary was last linked with so toggling NO_GUI relinks
# even when the other GUI object is older than the binary.
LINUX_GUI_STAMP := $(LINUX_OUT)/gui.stamp
$(call update_stamp,$(LINUX_GUI_STAMP),$(LINUX_GUI_SRC))

# The compiler plus glibc and GTK versions. build/ is shared when the repository
# is built both on the host and in the dev container. Objects compiled against
# one system's headers fail to link or run on the other so a change here
# rebuilds every Linux object.
LINUX_TOOLCHAIN := $(shell $(LINUX_CC) --version 2>/dev/null | head -n 1) | $(shell ldd --version 2>/dev/null | head -n 1) | gtk $(shell pkg-config --modversion gtk+-3.0 2>/dev/null)
$(call update_stamp,$(LINUX_OUT)/toolchain.stamp,$(LINUX_TOOLCHAIN))
$(call update_stamp,$(TEST_OUT)/toolchain.stamp,$(LINUX_TOOLCHAIN))

# The GUI background image and title font are embedded in the executable: with
# `.incbin` in the GTK front end and as resources on Windows.
GUI_BACKGROUND := assets/gui-background.png
GUI_TITLE_FONT := assets/fonts/Marcellus-Regular.ttf

$(LINUX_GUI_OBJ): $(LINUX_GUI_SRC) $(SRC_DIR)/launcher/Launcher.h $(GUI_BACKGROUND) $(GUI_TITLE_FONT)
ifeq ($(LINUX_GUI_MISSING),1)
	$(error GTK 3 or FreeType not found by pkg-config. Install libgtk-3-dev and libfreetype-dev (Debian/Ubuntu) or gtk3 and freetype2 (Arch/Fedora), or build with NO_GUI=1)
endif
	@mkdir -p $(@D)
	$(LINUX_CC) -std=gnu11 $(OPT_FLAGS) $(LINUX_GUI_CFLAGS) -DGUI_BACKGROUND_PATH='"$(abspath $(GUI_BACKGROUND))"' -DGUI_TITLE_FONT_PATH='"$(abspath $(GUI_TITLE_FONT))"' -c $< -o $@

WIN_RC := $(SRC_DIR)/win32/OpenTyria.rc
$(WIN_OUT)/OpenTyria.res.o: $(WIN_RC) $(SRC_DIR)/win32/OpenTyria.manifest $(GUI_BACKGROUND) $(GUI_TITLE_FONT) $(DB_MIGRATIONS) $(MAP_MANIFESTS)
	@mkdir -p $(@D)
	$(WIN_WINDRES) -DOPENTYRIA_EMBED_MANIFEST -I $(dir $(WIN_RC)) -i $< -o $@

$(eval $(call platform_rules,$(LINUX_OUT),$(LINUX_CC),$(LINUX_CFLAGS),$(LINUX_LDLIBS) $(LINUX_GUI_LIBS),OpenTyria,,$(LINUX_OUT)/shell.o $(LINUX_GUI_OBJ) $(LINUX_GUI_STAMP)))
$(eval $(call platform_rules,$(WIN_OUT),$(WIN_CC),$(WIN_CFLAGS),$(WIN_LDLIBS),OpenTyria.exe,,$(WIN_OUT)/shell.o $(WIN_OUT)/OpenTyria.res.o))
$(eval $(call platform_rules,$(TEST_OUT),$(LINUX_CC),$(LINUX_CFLAGS),$(LINUX_LDLIBS),OpenTyria-tests,-DCOMPILE_TESTS,))

# $(1) = output dir
linux_objs = $(1)/build_open_tyria.o $(1)/sqlite3.o $(1)/miniz.o $(1)/shell.o \
             $(patsubst $(MBEDTLS_DIR)/library/%.c,$(1)/mbedtls/%.o,$(MBEDTLS_SRC))
$(call linux_objs,$(LINUX_OUT)) $(LINUX_OUT)/gui_gtk.o $(LINUX_OUT)/gui_none.o: $(LINUX_OUT)/toolchain.stamp
$(call linux_objs,$(TEST_OUT)): $(TEST_OUT)/toolchain.stamp

# The mapper (code/mapper) records maps from the official client. Its Windows
# build is 32-bit so the Linux mapper can run it with the game's Proton to
# attach to the client (a 64-bit tracer can't attach there). The same
# Mapper.exe is the whole mapper on Windows.
#
#   make mapper           # both of the below
#   make mapper-linux     # -> build/linux/debug/Mapper
#   make mapper-windows   # -> build/windows-x86/debug/Mapper.exe
MAPPER_DIR         := code/mapper
MAPPER_DEPS        := $(UNITY_DEPS) $(wildcard $(MAPPER_DIR)/*.c $(MAPPER_DIR)/*.h)
MAPPER_WIN_CC      ?= i686-w64-mingw32-gcc
MAPPER_WIN_WINDRES ?= i686-w64-mingw32-windres
MAPPER_WIN_OUT     := build/windows-x86/$(CONFIG)
# Its own objects so a 32-bit OpenTyria.exe can be built into the same folder.
MAPPER_WIN_OBJ     := $(MAPPER_WIN_OUT)/mapper-objs

ifeq ($(NO_GUI),1)
  MAPPER_LINUX_GUI_SRC := $(MAPPER_DIR)/gui_none.c
else
  MAPPER_LINUX_GUI_SRC := $(MAPPER_DIR)/gui_gtk.c
endif
MAPPER_LINUX_GUI_OBJ := $(LINUX_OUT)/mapper_$(basename $(notdir $(MAPPER_LINUX_GUI_SRC))).o
MAPPER_LINUX_GUI_STAMP := $(LINUX_OUT)/mapper_gui.stamp
$(call update_stamp,$(MAPPER_LINUX_GUI_STAMP),$(MAPPER_LINUX_GUI_SRC))

.PHONY: mapper mapper-linux mapper-windows
mapper:         mapper-linux mapper-windows
mapper-linux:   $(LINUX_OUT)/Mapper
mapper-windows: $(MAPPER_WIN_OUT)/Mapper.exe

$(LINUX_OUT)/build_mapper.o: $(MAPPER_DEPS) $(LINUX_OUT)/toolchain.stamp
	@mkdir -p $(@D)
	$(LINUX_CC) $(LINUX_CFLAGS) $(UNITY_FLAGS) -c $(MAPPER_DIR)/build_mapper.c -o $@

$(MAPPER_LINUX_GUI_OBJ): $(MAPPER_LINUX_GUI_SRC) $(MAPPER_DIR)/Mapper.h $(LINUX_OUT)/toolchain.stamp
ifeq ($(LINUX_GUI_MISSING),1)
	$(error GTK 3 not found by pkg-config. Install libgtk-3-dev (Debian/Ubuntu) or gtk3 (Arch/Fedora), or build with NO_GUI=1)
endif
	@mkdir -p $(@D)
	$(LINUX_CC) -std=gnu11 $(OPT_FLAGS) $(LINUX_GUI_CFLAGS) -c $< -o $@

$(LINUX_OUT)/Mapper: $(LINUX_OUT)/build_mapper.o $(LINUX_OUT)/sqlite3.o $(LINUX_OUT)/miniz.o $(MAPPER_LINUX_GUI_OBJ) $(MAPPER_LINUX_GUI_STAMP) $(patsubst $(MBEDTLS_DIR)/library/%.c,$(LINUX_OUT)/mbedtls/%.o,$(MBEDTLS_SRC))
	$(LINUX_CC) $(filter %.o,$^) -o $@ $(LINUX_LDLIBS) $(LINUX_GUI_LIBS)

$(MAPPER_WIN_OBJ)/mbedtls/%.o: $(MBEDTLS_DIR)/library/%.c
	@mkdir -p $(@D)
	$(MAPPER_WIN_CC) $(WIN_CFLAGS) -c $< -o $@

$(MAPPER_WIN_OBJ)/sqlite3.o: $(SRC_DIR)/sqlite3.c
	@mkdir -p $(@D)
	$(MAPPER_WIN_CC) $(WIN_CFLAGS) -w -c $< -o $@

$(MAPPER_WIN_OBJ)/miniz.o: $(MINIZ_DIR)/miniz.c $(MINIZ_DIR)/miniz.h
	@mkdir -p $(@D)
	$(MAPPER_WIN_CC) $(WIN_CFLAGS) $(MINIZ_FLAGS) -w -c $< -o $@

$(MAPPER_WIN_OBJ)/build_mapper.o: $(MAPPER_DEPS)
	@mkdir -p $(@D)
	$(MAPPER_WIN_CC) $(WIN_CFLAGS) $(UNITY_FLAGS) -c $(MAPPER_DIR)/build_mapper.c -o $@

# The map manifests are resources like in OpenTyria.exe.
$(MAPPER_WIN_OBJ)/OpenTyria.res.o: $(WIN_RC) $(SRC_DIR)/win32/OpenTyria.manifest $(GUI_BACKGROUND) $(GUI_TITLE_FONT) $(DB_MIGRATIONS) $(MAP_MANIFESTS)
	@mkdir -p $(@D)
	$(MAPPER_WIN_WINDRES) -DOPENTYRIA_EMBED_MANIFEST -I $(dir $(WIN_RC)) -i $< -o $@

$(MAPPER_WIN_OUT)/Mapper.exe: $(MAPPER_WIN_OBJ)/build_mapper.o $(MAPPER_WIN_OBJ)/sqlite3.o $(MAPPER_WIN_OBJ)/miniz.o $(MAPPER_WIN_OBJ)/OpenTyria.res.o $(patsubst $(MBEDTLS_DIR)/library/%.c,$(MAPPER_WIN_OBJ)/mbedtls/%.o,$(MBEDTLS_SRC))
	$(MAPPER_WIN_CC) $(filter %.o,$^) -o $@ $(WIN_LDLIBS)

clean:
	rm -rf build
