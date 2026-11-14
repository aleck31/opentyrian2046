LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_MODULE := c++_shared
LOCAL_SRC_FILES := $(LOCAL_PATH)/lib/$(APP_ABI)/libc++_shared.so
#LOCAL_EXPORT_C_INCLUDES :=
include $(PREBUILT_SHARED_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := SDL3
LOCAL_SRC_FILES := $(LOCAL_PATH)/lib/$(APP_ABI)/libSDL3.so
LOCAL_EXPORT_C_INCLUDES := $(LOCAL_PATH)/include
include $(PREBUILT_SHARED_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := SDL3_net
LOCAL_SRC_FILES := $(LOCAL_PATH)/lib/$(APP_ABI)/libSDL3_net.so
LOCAL_EXPORT_C_INCLUDES := $(LOCAL_PATH)/include
include $(PREBUILT_SHARED_LIBRARY)

include $(CLEAR_VARS)

LOCAL_MODULE := main

# Every source file must see the SDL3 build, even those that include SDL headers before opentyr.h
LOCAL_CFLAGS := -DWITH_SDL3=1
ifeq ($(DEV_HARNESS),1)
LOCAL_CFLAGS += -DOPENTYRIAN_DEV_HARNESS
endif

LOCAL_C_INCLUDES := $(LOCAL_PATH)/$(SDL_PATH)/include

# Add your application source files here...
LOCAL_SRC_FILES := ../../../../src/cjk_story.c ../../../../src/cjk_layout.c ../../../../src/cjk_font.c ../../../../src/i18n.c ../../../../src/hd_assets.c ../../../../src/hd_integrity.c ../../../../src/view.c ../../../../src/map_edges.c ../../../../src/hud.c ../../../../src/menu_frames.c ../../../../src/dev_harness.c ../../../../src/diagnostics.c ../../../../src/digest.c ../../../../src/arg_parse.c ../../../../src/config.c ../../../../src/config_file.c ../../../../src/save.c ../../../../src/save_import.c ../../../../src/destruct.c ../../../../src/editship.c ../../../../src/episodes.c ../../../../src/file.c ../../../../src/font.c ../../../../src/fonthand.c ../../../../src/helptext.c ../../../../src/joystick.c ../../../../src/jukebox.c ../../../../src/keyboard.c ../../../../src/lds_play.c ../../../../src/loudness.c ../../../../src/lvllib.c ../../../../src/lvlmast.c ../../../../src/mainint.c ../../../../src/menu_input.c ../../../../src/menus.c ../../../../src/mtrand.c ../../../../src/musmast.c ../../../../src/network.c ../../../../src/nortsong.c ../../../../src/nortvars.c ../../../../src/opentyr.c ../../../../src/pack.c ../../../../src/opl.c ../../../../src/palette.c ../../../../src/params.c ../../../../src/pcxload.c ../../../../src/pcxmast.c ../../../../src/picload.c ../../../../src/player.c ../../../../src/shots.c ../../../../src/sizebuf.c ../../../../src/sndmast.c ../../../../src/sprite.c ../../../../src/vga_palette.c ../../../../src/video.c ../../../../src/xmas.c

LOCAL_STATIC_LIBRARIES := raster_kernels


LOCAL_LDLIBS := -lGLESv1_CM -lGLESv2 -lOpenSLES -llog -landroid -lc++ -lc++abi
LOCAL_SHARED_LIBRARIES := SDL3 SDL3_net c++_shared

include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := raster_kernels
LOCAL_ARM_MODE := arm
LOCAL_STATIC_LIBRARIES := pixel_kernels
LOCAL_CFLAGS := -DWITH_SDL3=1 -O2
ifeq ($(DEV_HARNESS),1)
LOCAL_CFLAGS += -DOPENTYRIAN_DEV_HARNESS
endif
LOCAL_SRC_FILES := ../../../../src/gameplay_clock.c ../../../../src/display_list.c ../../../../src/render.c ../../../../src/wide_polish.c ../../../../src/pickup_art.c ../../../../src/backgrnd.c ../../../../src/tyrian2.c ../../../../src/starlib.c ../../../../src/vga256d.c ../../../../src/varz.c ../../../../src/game_menu.c ../../../../src/mouse.c ../../../../src/animlib.c
ifeq ($(DEV_HARNESS),1)
LOCAL_SRC_FILES := $(subst ../../../../src/gameplay_clock.c,../../../../build/harness/gameplay_clock.c,$(LOCAL_SRC_FILES))
LOCAL_C_INCLUDES += $(LOCAL_PATH)/../../../../src
endif
LOCAL_SHARED_LIBRARIES := SDL3 SDL3_net
include $(BUILD_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := pixel_kernels
LOCAL_ARM_MODE := arm
LOCAL_CFLAGS := -DWITH_SDL3=1 -O2
ifeq ($(DEV_HARNESS),1)
LOCAL_CFLAGS += -DOPENTYRIAN_DEV_HARNESS
endif
ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
# Runtime dispatch and scalar kernels also run on ARMv7 CPUs without NEON.
LOCAL_CFLAGS += -mfpu=vfpv3-d16 -fno-vectorize -fno-slp-vectorize
endif
LOCAL_SRC_FILES := ../../../../src/raster_kernels.c
LOCAL_STATIC_LIBRARIES := pixel_neon
LOCAL_SHARED_LIBRARIES := SDL3
include $(BUILD_STATIC_LIBRARY)

include $(CLEAR_VARS)
LOCAL_MODULE := pixel_neon
LOCAL_ARM_MODE := arm
LOCAL_CFLAGS := -DWITH_SDL3=1 -O2
ifeq ($(DEV_HARNESS),1)
LOCAL_CFLAGS += -DOPENTYRIAN_DEV_HARNESS
endif
ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
LOCAL_CFLAGS += -mfpu=neon
endif
LOCAL_SRC_FILES := ../../../../src/raster_neon.c
LOCAL_SHARED_LIBRARIES := SDL3
include $(BUILD_STATIC_LIBRARY)
