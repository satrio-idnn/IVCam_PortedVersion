LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
ifeq ($(TARGET_ARCH_ABI),armeabi-v7a)
    LOCAL_MODULE := IVCam
else
    LOCAL_MODULE := IVCam64
endif
LOCAL_SRC_FILES  := src/main.cpp mod/logger.cpp mod/config.cpp
LOCAL_C_INCLUDES := $(LOCAL_PATH) $(LOCAL_PATH)/include $(LOCAL_PATH)/aml-psdk
LOCAL_CPPFLAGS   := -O2 -DNDEBUG -std=c++17 -fvisibility=hidden
LOCAL_LDLIBS     := -llog
include $(BUILD_SHARED_LIBRARY)
