cmake_minimum_required(VERSION 3.14)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(leveldevil_vita C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)
set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,-z,max-page-size=0x10000 -Wl,-z,common-page-size=0x10000")

set(VITA_APP_NAME "Level Devil")
set(VITA_TITLEID  "LVLD00001")
set(VITA_VERSION  "00.10")
set(VITA_MKSFOEX_FLAGS "-d ATTRIBUTE2=12")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -O2 -mfloat-abi=softfp -mfpu=neon -Wall -Wno-unused-function -Wno-unused-variable -Wl,-q")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -mfloat-abi=softfp -mfpu=neon -fno-rtti -fno-exceptions -Wl,-q")

add_executable(${PROJECT_NAME}
  src/main.c
  src/debug.c
  src/so_util.c
  src/bionic_shims.c
  src/gl_shims.c
  src/jni_bridge.c
)

target_include_directories(${PROJECT_NAME} PRIVATE src)

target_link_libraries(${PROJECT_NAME}
  vitaGL
  vitashark
  SceShaccCgExt
  SceShaccCg_stub
  taihen_stub
  kubridge_stub
  mathneon
  SceCtrl_stub
  SceTouch_stub
  SceDisplay_stub
  SceGxm_stub
  SceSysmodule_stub
  ScePower_stub
  SceAppMgr_stub
  SceAudio_stub
  SceCommonDialog_stub
  SceKernelDmacMgr_stub
  SceNet_stub
  SceNetCtl_stub
  pthread
  m
  stdc++
  c
)

vita_create_self(eboot.bin ${PROJECT_NAME} UNSAFE)
vita_create_vpk(leveldevil.vpk ${VITA_TITLEID} eboot.bin
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
)
