# Linux builds that also run on older systems: clang from the "ziglang" Python package, linked
# against an old glibc (tools/package.sh sets this up). -DZIG_CPU=x86_64|aarch64 -DZIG_BIN=<wrappers>
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR ${ZIG_CPU})
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES ZIG_CPU ZIG_BIN)
set(CMAKE_C_COMPILER ${ZIG_BIN}/cc-${ZIG_CPU})
set(CMAKE_CXX_COMPILER ${ZIG_BIN}/c++-${ZIG_CPU})
set(CMAKE_AR ${ZIG_BIN}/ar CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB ${ZIG_BIN}/ranlib CACHE FILEPATH "" FORCE)
set(CMAKE_FIND_ROOT_PATH /nonexistent)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
