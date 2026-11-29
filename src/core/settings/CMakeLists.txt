add_library(cremniy_settings_core STATIC
    appsettings.c
    appsettings.h
    settingsregistry.c
    settingsregistry.h
)

target_compile_features(cremniy_settings_core PRIVATE c_std_11)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(cremniy_settings_core PRIVATE -Wall -Wextra)
endif()

target_include_directories(cremniy_settings_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
target_link_libraries(cremniy_settings_core PUBLIC PkgConfig::GTK4)
