cmake_minimum_required(VERSION 3.9)
project(DrivingStrikers)

OPTION(BUILD_TESTS "Enable test compilation" OFF)
OPTION(BENCHMARKING_ENABLED "Enable benchmark mode" OFF)

OPTION(OPT_USE_QUICK_CHAT "Use quick chat, if disabled use full keyboard input" TRUE)
OPTION(OPT_ENABLE_DIRECT_IP "Whether or not direct IP can be enabled through a cheat" FALSE)
OPTION(OPT_STEAM_BUILD "Whether to include Steamworks stuff" FALSE)
OPTION(OPT_USE_VOICES "Whether to use voice announcements" TRUE)
OPTION(OPT_TEST_BUILD "Is this a test build?" FALSE)
add_definitions("-DDC99_TIMING=1")
OPTION(DC99_SCREEN_LOG "Print log output on screen (Dreamcast debug)" FALSE)
IF(DC99_SCREEN_LOG)
    add_definitions("-DDC99_SCREEN_LOG=1")
ENDIF()

OPTION(DC99_SERVER "Build the match server (no screen, no sound)" FALSE)
IF(DC99_SERVER)
    add_definitions("-DDC99_SERVER=1")
    SET(OPT_USE_VOICES FALSE)
    SET(OPT_USE_QUICK_CHAT FALSE)
ENDIF()

SET(USE_QUICK_CHAT FALSE)
SET(ENABLE_DIRECT_IP FALSE)
SET(STEAM FALSE)
SET(USE_VOICES FALSE)

IF(OPT_TEST_BUILD)
    add_definitions("-DTEST_BUILD=1")
ENDIF()

IF(OPT_USE_QUICK_CHAT)
    SET(USE_QUICK_CHAT TRUE)
ENDIF()

IF(OPT_ENABLE_DIRECT_IP)
    SET(ENABLE_DIRECT_IP TRUE)
ENDIF()

IF(OPT_STEAM_BUILD)
    SET(STEAM TRUE)
ENDIF()

IF(OPT_USE_VOICES)
    SET(USE_VOICES TRUE)
ENDIF()

IF(ANDROID)
    SET(USE_VOICES FALSE)
ENDIF()

IF(PLATFORM_DREAMCAST)
    SET(USE_QUICK_CHAT FALSE)
    SET(ENABLE_DIRECT_IP TRUE)
ENDIF()

IF(PLATFORM_PSP)
    SET(USE_QUICK_CHAT TRUE)
    SET(ENABLE_DIRECT_IP TRUE)
    SET(USE_VOICES FALSE)
ENDIF()

UNSET(OPT_USE_QUICK_CHAT)
UNSET(OPT_ENABLE_DIRECT_IP)

set(CDDA_SHIFT 0 CACHE STRING "Shift CDDA tracks")
SET(SIMULANT_FLAVOUR "" CACHE STRING "Simulant flavour")
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_SOURCE_DIR}/tools/simulant/cmake_modules")

include(CheckIPOSupported)
check_ipo_supported(RESULT FLTO_SUPPORTED OUTPUT FLTO_ERROR)

IF(MINGW)
    # mingw has bugs which prevent flto
   SET(FLTO_SUPPORTED FALSE)
   SET(CMAKE_EXE_LINKER_FLAGS  "${CMAKE_EXE_LINKER_FLAGS} -static-libgcc -static-libstdc++")
   add_definitions(-D_WIN32_WINNT=0x0601 -D_WINSOCK_DEPRECATED_NO_WARNINGS -Dmain=SDL_main)
   link_libraries(ws2_32 iphlpapi)
ENDIF()

IF(SIMULANT_FLAVOUR)
MESSAGE("-- Building Flavour: ${SIMULANT_FLAVOUR}")
ELSE()
MESSAGE("!! NO FLAVOUR SELECTED. BUILDING FULL GAME !!")
ENDIF()

add_definitions(-DCD_SHIFT=${CDDA_SHIFT})

IF(SIMULANT_FLAVOUR STREQUAL "netdemo")
    set(REVISION "netdemo-${REVISION}")
    add_definitions(-DIS_NETDEMO_MODE=1)
    add_definitions(-DIS_DEMO_MODE=1)
ELSEIF(SIMULANT_FLAVOUR STREQUAL "demo")
    set(REVISION "demo-${REVISION}")
    add_definitions(-DIS_DEMO_MODE=1)
ELSEIF(SIMULANT_FLAVOUR STREQUAL "holiday")
    add_definitions(-DIS_HOLIDAY_MODE=1)
    add_definitions(-DIS_DEMO_MODE=1)
    add_definitions(-DDISABLE_NETWORKING=1)
    set(REVISION "holiday-demo-${REVISION}")
ENDIF()

IF(STEAM)
    MESSAGE("-- Enabling Steamworks")
    ADD_DEFINITIONS(-DSTEAM)
    LINK_DIRECTORIES(${CMAKE_SOURCE_DIR}/steam/steamworks)
    IF(MINGW)
        LINK_LIBRARIES(crypt32 cryptsp mincore cryptdll steam_api64)
    ELSEIF(UNIX)
        LINK_LIBRARIES(steam_api)
    ENDIF()
    INCLUDE_DIRECTORIES(${CMAKE_SOURCE_DIR}/steam/steamworks/steam)
ENDIF()

IF(USE_VOICES)
    MESSAGE("-- Enabling voice announcements")
    ADD_DEFINITIONS(-DUSE_VOICES)
ENDIF()

IF(USE_QUICK_CHAT)
    MESSAGE("-- Enabling quick chat")
    ADD_DEFINITIONS(-DQUICK_CHAT_ENABLED)
ENDIF()

IF(ENABLE_DIRECT_IP)
    Message("-- Enabling Direct IP")
    ADD_DEFINITIONS(-DENABLE_DIRECT_IP)
ENDIF()

find_package(Git)
if(GIT_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
    EXECUTE_PROCESS(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD OUTPUT_VARIABLE SHORT_SHA OUTPUT_STRIP_TRAILING_WHITESPACE)

    SET(REVISION ${SHORT_SHA} CACHE STRING "git short sha" FORCE)
else()
    message(WARNING "Git not found, cannot set version info")
    SET(REVISION "unknown")
endif()

include_directories(${CMAKE_BINARY_DIR})
configure_file("${CMAKE_SOURCE_DIR}/sources/version.h.in" "${CMAKE_BINARY_DIR}/version.h" @ONLY)

SET(OpenGL_GL_PREFERENCE "LEGACY")

FIND_PACKAGE(PkgConfig REQUIRED)

IF(ANDROID)
    FIND_PACKAGE(simulant REQUIRED)
    LINK_LIBRARIES(simulant::simulant)
    add_definitions(-DDISABLE_NETWORKING=1)
ELSE()
    FIND_PACKAGE(Simulant REQUIRED)
    INCLUDE_DIRECTORIES(BEFORE ${SIMULANT_INCLUDE_DIR})
    LINK_LIBRARIES(${SIMULANT_LIBRARY})
ENDIF()

IF(PLATFORM_DREAMCAST)
    LINK_LIBRARIES(stdc++ pthread kallisti gcc c kallisti ppp m)  # new KOS: pthreads live in libpthread
ELSEIF(PLATFORM_PSP)

ELSEIF(ANDROID)
    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")

    SET(GL_LIBRARIES GLESv2 EGL)
    FIND_PATH(GL_INCLUDE_DIRS NAMES gl2.h PATH_SUFFIXES GLES2)
    INCLUDE_DIRECTORIES(${GL_INCLUDE_DIRS})
    LINK_LIBRARIES(${GL_LIBRARIES} m)
ELSEIF(MINGW)
    FIND_PACKAGE(SDL2 REQUIRED)
    FIND_PACKAGE(OpenAL REQUIRED)
    FIND_PACKAGE(OpenGL REQUIRED)

    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")
    SET(SDL2_LIBRARIES mingw32 -mwindows SDL2main SDL2)
    INCLUDE_DIRECTORIES(${SDL2_INCLUDE_DIRS} ${SDL2_INCLUDE_DIR} ${GL_INCLUDE_DIRS})
    LINK_LIBRARIES(${SDL2_LIBRARIES} ${GL_LIBRARIES} m)
ELSE()
    FIND_PACKAGE(SDL2 REQUIRED)
    FIND_PACKAGE(OpenAL REQUIRED)
    FIND_PACKAGE(OpenGL REQUIRED)

    SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -pthread")

    INCLUDE_DIRECTORIES(${SDL2_INCLUDE_DIRS} ${SDL2_INCLUDE_DIR} ${GL_INCLUDE_DIRS})
    LINK_LIBRARIES(${SDL2_LIBRARIES} ${GL_LIBRARIES} m)
ENDIF()

IF(WIN32)
    link_libraries(advapi32 wsock32 ws2_32)
ENDIF()

FILE(GLOB_RECURSE SOURCES FOLLOW_SYMLINKS ${CMAKE_SOURCE_DIR}/sources/*.cpp ${CMAKE_SOURCE_DIR}/sources/*.c)

IF(BENCHMARKING_ENABLED)
    add_definitions(-DBENCHMARK_MODE=1)
ENDIF()

SET(OPTIMIZATION_FLAG, "-O3")
SET(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=c++14")

SET(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} ${OPTIMIZATION_FLAG} -g0 -fomit-frame-pointer -fstrict-aliasing -finline-functions")
SET(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} ${OPTIMIZATION_FLAG} -fstrict-aliasing -finline-functions")

IF(PLATFORM_DREAMCAST)
    SET(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -mfsrra -mfsca -ffast-math")
    SET(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} -mfsrra -mfsca -ffast-math")
ENDIF()

# DC99: keep symbols in the ELF (1ST_READ.BIN is made with objcopy, so it is unaffected)

# This should happen automatically, but, it doesn't seem to on the Dreamcast
if (NOT CMAKE_BUILD_TYPE MATCHES Debug)
    add_definitions(-DNDEBUG)
    add_definitions(-DKOS_DEBUG=0)
endif()

IF(PLATFORM_PSP)
    SET(PSP_TITLE "Driving Strikers")
    SET(PSP_MAJOR_VERSION 1)
    SET(PSP_MINOR_VERSION 0)
    configure_file(${CMAKE_SOURCE_DIR}/conf/psp_module_info.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/psp_module_info_driving_strikers.cpp)
    set(SAMPLE_SOURCES ${SOURCES} ${CMAKE_CURRENT_BINARY_DIR}/psp_module_info_driving_strikers.cpp)
endif()


add_definitions("-Wall")


IF(ANDROID)
    add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -u ANativeActivity_onCreate")
    add_library(driving-strikers SHARED ${SOURCES})

    add_subdirectory(${FIREBASE_CPP_SDK_DIR} bin/ EXCLUDE_FROM_ALL)
    target_link_libraries(driving-strikers android native_app_glue log firebase_gma firebase_app)
ELSE()
    add_executable(driving-strikers ${SOURCES}
        sources/misc/onscreen_controls.h
        sources/misc/onscreen_controls.cpp
        sources/misc/ads.h
        sources/misc/ads.cpp
        sources/networking/filters.h)
ENDIF()


if(FLTO_SUPPORTED)
    message(STATUS "IPO / LTO enabled")
    set_property(TARGET driving-strikers PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
else()
    message(STATUS "IPO / LTO not supported: <${FLTO_ERROR}>")
endif()

IF(PLATFORM_PSP)
    target_link_libraries(
        driving-strikers
        pspgu
        pspgum
        pspge
        pspaudio
        pspctrl
        pspdisplay
    )

    message("Creating PBP")
    create_pbp_file(TARGET driving-strikers)
ENDIF()


#add_custom_command(
#    TARGET driving-strikers
#    PRE_BUILD
#    COMMAND rm
#    ARGS -f ${CMAKE_BINARY_DIR}/version.h
#)

target_link_options(driving-strikers PRIVATE "-Wl,-Map,${CMAKE_BUILD_TYPE}.map")
if(DC99_SCREEN_LOG)
    target_link_options(driving-strikers PRIVATE "-Wl,--wrap=abort")
endif()

# On the Dreamcast it's important to move debugging symbols
# from the .elf to a separate file otherwise the generated .elf
# will be too large for the amount of RAM
if(PLATFORM_DREAMCAST)
    if(CMAKE_BUILD_TYPE MATCHES Debug OR CMAKE_BUILD_TYPE MATCHES RelWithDebInfo)
        set(EXE_FILENAME driving-strikers.elf)
        add_custom_command(
            OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME}.debug
            COMMAND ${CMAKE_OBJCOPY} --only-keep-debug ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME} ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME}.debug && ${CMAKE_OBJCOPY} --strip-all ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME} && ${CMAKE_OBJCOPY} --remove-section .gnu_debuglink ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME} && ${CMAKE_OBJCOPY} --add-gnu-debuglink=${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME}.debug ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME}
            DEPENDS driving-strikers
            COMMENT "Separating debug info for ${EXE_FILENAME}"
        )
        add_custom_target(${EXE_FILENAME}.debug.target ALL DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/${EXE_FILENAME}.debug)
    endif()
endif()

# FILE(COPY ${CMAKE_CURRENT_SOURCE_DIR}/assets/ DESTINATION ${CMAKE_BINARY_DIR}/assets/)

IF(BUILD_TESTS)
    ## Add the test executable
    ENABLE_TESTING()

    # This is the path to the Simulant test generator
    SET(TEST_GENERATOR ${CMAKE_SOURCE_DIR}/tools/simulant/test_generator.py)

    # This is the path to the generate test main.cpp
    SET(TEST_MAIN_FILENAME /tests/main.cpp)

    # We include all project source files, except main.cpp so we can link in the tests
    SET(TEST_SOURCES ${SOURCES})
    LIST(REMOVE_ITEM TEST_SOURCES ${CMAKE_SOURCE_DIR}/sources/main.cpp)

    # Find all the tests, these are header files under "tests"
    FILE(GLOB TEST_FILES ${CMAKE_SOURCE_DIR}/tests/*.h)

    IF(TEST_FILES)
    # Generate the test main.cpp
    ADD_CUSTOM_COMMAND(
        OUTPUT ${CMAKE_SOURCE_DIR}${TEST_MAIN_FILENAME}
        COMMAND ${TEST_GENERATOR} --output ${CMAKE_SOURCE_DIR}${TEST_MAIN_FILENAME} ${TEST_FILES}
        DEPENDS ${TEST_FILES} ${TEST_GENERATOR}
    )

    # Add the tests executable
    ADD_EXECUTABLE(
        tests
        tests/main.cpp
        ${TEST_SOURCES}
    )

    ADD_TEST(tests tests)
    ENDIF()

ENDIF(BUILD_TESTS)

# Installation rules!
FILE(GLOB ASSET_FILES ${CMAKE_SOURCE_DIR}/assets/.*)
INSTALL(TARGETS driving-strikers RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR} COMPONENT RUNTIME)
INSTALL(FILES ${ASSET_FILES} DESTINATION "share/driving-strikers/assets")

