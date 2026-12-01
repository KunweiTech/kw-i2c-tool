cmake_minimum_required(VERSION 3.12)

# 判断是不是作为子项目
get_directory_property(hasParent PARENT_DIRECTORY)

# Setting #
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_HOST_SYSTEM_NAME MATCHES Windows)
elseif(CMAKE_HOST_SYSTEM_NAME MATCHES Linux)
	set(CMAKE_TOOLCHAIN_FILE "${CMAKE_CURRENT_SOURCE_DIR}/toolchain-aarch64-raspi5.cmake")
else()
	message(FATAL_ERROR "unsupported host system: ${CMAKE_HOST_SYSTEM_NAME}.")
endif()

# Project #
set(MAIN_TARGET_NAME kw-i2c-lib)
project(${MAIN_TARGET_NAME})

# MSVC 默认按系统代码页(936/GBK)读取源码，本项目源码是 UTF-8（含中文注释），
# 必须加 /utf-8，否则中文注释会被误解析导致语法错误 / #if 不匹配。
if(MSVC)
    add_compile_options(/utf-8)
endif()

# Output Dir #
if(CMAKE_BUILD_TYPE MATCHES Debug)
	set(OUTPUT_DIR_SUFFIX -debug)
else()
	set(OUTPUT_DIR_SUFFIX -release)
endif()

if(NOT DEFINED CMAKE_RUNTIME_OUTPUT_DIRECTORY)
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/_bin-aarch64${OUTPUT_DIR_SUFFIX})
endif()

# .so 等 Linux 共享库输出路径
if(NOT DEFINED CMAKE_LIBRARY_OUTPUT_DIRECTORY)
	set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/_bin-aarch64${OUTPUT_DIR_SUFFIX})
endif()

# .lib .a 等静态库输出路径
if(NOT DEFINED CMAKE_ARCHIVE_OUTPUT_DIRECTORY)
	set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/_lib-aarch64${OUTPUT_DIR_SUFFIX})
endif()

###############
# App Targets #
###############
# 源文件统一用 GLOB 收集（新增/删除 .cpp 无需改 CMake）。
# 平台实现拆成 _win.cpp / _linux.cpp，各自用 #ifdef 守卫、跨平台编译为空，故无需按系统挑文件。
file(GLOB ECAT_SOCKET_SOURCES CONFIGURE_DEPENDS src/*.cpp)
add_library(${MAIN_TARGET_NAME} STATIC)
target_include_directories(${MAIN_TARGET_NAME} PUBLIC include)
target_sources(${MAIN_TARGET_NAME} PRIVATE ${ECAT_SOCKET_SOURCES})

# JooIee I2C #
if(CMAKE_HOST_SYSTEM_NAME MATCHES Windows)
	get_filename_component(JI2C_PATH ../../kw-3rd-libs/jooiee-i2c REALPATH BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR})
	target_include_directories(${MAIN_TARGET_NAME} PRIVATE ${JI2C_PATH})
	target_link_libraries(${MAIN_TARGET_NAME} PRIVATE ${JI2C_PATH}/jtool.lib)
	
	add_custom_command(TARGET ${MAIN_TARGET_NAME} POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}
		COMMAND ${CMAKE_COMMAND} -E copy ${JI2C_PATH}/jtool.dll ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/
		# COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/copy-to-output ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/
		COMMENT "Copying library files to build directory"
	)

endif()

if(NOT hasParent)
	set(TEST_TARGET_NAME kw-i2c-tool)
	add_executable(${TEST_TARGET_NAME})
	file(GLOB TEST_SOURCES CONFIGURE_DEPENDS test/*.cpp)
	target_sources(${TEST_TARGET_NAME} PRIVATE ${TEST_SOURCES})
	target_link_libraries(${TEST_TARGET_NAME} PRIVATE ${MAIN_TARGET_NAME})
endif()