SET(CMAKE_SYSTEM_NAME Generic)
SET(PLATFORM_DREAMCAST TRUE)
set(CMAKE_CROSSCOMPILING TRUE)

INCLUDE($ENV{KOS_BASE}/utils/cmake/kallistios.toolchain.cmake)

ADD_DEFINITIONS(
  -D__DREAMCAST__
  -DDREAMCAST
  -D_arch_dreamcast
  -D__arch_dreamcast
  -D_arch_sub_pristine
)

if (CMAKE_BUILD_TYPE MATCHES Debug)
  REMOVE_DEFINITIONS(-DNDEBUG)
else()
  ADD_DEFINITIONS(-DNDEBUG)
endif()

SET(CMAKE_EXECUTABLE_SUFFIX ".elf")
SET(CMAKE_EXECUTABLE_SUFFIX_CXX ".elf")

# DC99: old engine code type-puns (e.g. Quaternion read as Vec3); keep GCC 15 from breaking it
add_compile_options(-fno-strict-aliasing)
