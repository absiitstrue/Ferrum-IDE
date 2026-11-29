add_library(cremniy_git_core STATIC
    blamelineinfo.h
    gitblameservice.c
    gitblameservice.h
    gitmanager.c
    gitmanager.h
    internal/gitrepository.c
    internal/gitrepository.h
    internal/gitblameengine.c
    internal/gitblameengine.h
    internal/gitbranchservice.c
    internal/gitbranchservice.h
    internal/gitcommitservice.c
    internal/gitcommitservice.h
    internal/gitremoteservice.c
    internal/gitremoteservice.h
    internal/gitindexservice.c
    internal/gitindexservice.h
    internal/gitmergeservice.c
    internal/gitmergeservice.h
    internal/gitstashservice.c
    internal/gitstashservice.h
)

set_target_properties(cremniy_git_core PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)

target_include_directories(cremniy_git_core
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../..
)

if(CREMNIY_LIBGIT2_INCLUDE_DIRS)
    target_include_directories(cremniy_git_core PRIVATE ${CREMNIY_LIBGIT2_INCLUDE_DIRS})
endif()

target_link_libraries(cremniy_git_core
    PUBLIC
        pthread
    PRIVATE
        cremniy_settings_core
        ${CREMNIY_LIBGIT2_TARGET}
)

if(BUILD_TESTING)
    add_executable(gitcoretest
        tests/gitcoretest.c
    )
    set_target_properties(gitcoretest PROPERTIES
        C_STANDARD 11
        C_STANDARD_REQUIRED ON
    )
    target_link_libraries(gitcoretest PRIVATE cremniy_git_core pthread)
    add_test(NAME gitcoretest COMMAND gitcoretest)
endif()
