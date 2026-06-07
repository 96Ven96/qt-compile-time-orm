cmake_minimum_required(VERSION 3.23)   # 3.23+ for target_sources(FILE_SET HEADERS)

project(portfolio_orm
    VERSION 1.0.0
    DESCRIPTION "Type-safe compile-time C++ ORM layer (portfolio extract)"
    LANGUAGES CXX)

# ─────────────────────────────────────────────────────────────
# Global settings
# ─────────────────────────────────────────────────────────────
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Sql)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Sql)

# ─────────────────────────────────────────────────────────────
# External dependency: TemplateHelper (cpp-template-toolkit).
#
# This module reuses my separate header-only template toolkit instead of
# vendoring a copy. Resolution order ("use a local checkout, else download"):
#   - if a parent project already defines the target (e.g. this module is
#     consumed as a submodule and the parent pulled the toolkit itself),
#     do nothing — the guard below prevents a duplicate-target error;
#   - else, if -DTEMPLATEHELPER_DIR=/path/to/cpp-template-toolkit is given,
#     use that local checkout (no network);
#   - else, fetch it from GitHub at configure time via FetchContent.
# A git submodule is deliberately NOT used.
# ─────────────────────────────────────────────────────────────
if(NOT TARGET TemplateHelper::Qt)
    include(FetchContent)

    set(TEMPLATEHELPER_DIR "" CACHE PATH
        "Optional path to a local cpp-template-toolkit checkout; fetched from GitHub if empty/missing.")

    if(TEMPLATEHELPER_DIR AND EXISTS "${TEMPLATEHELPER_DIR}/CMakeLists.txt")
        message(STATUS "TemplateHelper: using local checkout at ${TEMPLATEHELPER_DIR}")
        add_subdirectory("${TEMPLATEHELPER_DIR}" "${CMAKE_BINARY_DIR}/_templatehelper")
    else()
        message(STATUS "TemplateHelper: no local checkout, fetching from GitHub")
        FetchContent_Declare(template_helper
            GIT_REPOSITORY https://github.com/96Ven96/cpp-template-toolkit.git
            GIT_TAG        main)
        FetchContent_MakeAvailable(template_helper)
    endif()
endif()

# ─────────────────────────────────────────────────────────────
# The ORM library — header-only, exposed as an INTERFACE target.
# Consumers just link `portfolio_orm::orm` and include by folder, e.g.
#   #include "ORM/ExampleProductEntity.h"
# ─────────────────────────────────────────────────────────────
set(ORM_HEADERS
    Core/DbSql.h
    Core/DbType.h
    Core/DbCondition.h
    Core/DbEntry.h
    Core/DbGenericConcepts.h
    Support/DbUtils.h
    ORM/CommonTableFunctions.h
    ORM/ExampleProductEntity.h
    ORM/ExampleOrderItemEntity.h
    ORM/ExampleTagEntity.h
    Query/DbJoin.h
    Query/DbInsert.h
    Reactive/ReactiveDrainCache.h)

add_library(orm INTERFACE)
add_library(portfolio_orm::orm ALIAS orm)

# Declaring the headers as a FILE_SET makes them:
#   1. visible in IDE project trees (Qt Creator, Visual Studio, …) — an
#      INTERFACE library has no compiled sources, so without this the IDE
#      shows nothing but the tests;
#   2. propagated (with their base dir as an include path) to any consumer,
#      so the sources are available when this module is used as a submodule;
#   3. installable/exportable cleanly should that ever be needed.
target_sources(orm
    INTERFACE
        FILE_SET orm_headers TYPE HEADERS
        BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
        FILES ${ORM_HEADERS})

target_include_directories(orm INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}")

target_link_libraries(orm INTERFACE
    Qt${QT_VERSION_MAJOR}::Core
    Qt${QT_VERSION_MAJOR}::Sql
    TemplateHelper::Qt)   # pulls in the toolkit headers + its include dir

target_compile_features(orm INTERFACE cxx_std_20)

# ─────────────────────────────────────────────────────────────
# Tests — built only when this is the top-level project (i.e. NOT when the
# module is pulled in as a submodule via add_subdirectory). Override with
# -DPORTFOLIO_ORM_BUILD_TESTS=ON/OFF.
# ─────────────────────────────────────────────────────────────
option(PORTFOLIO_ORM_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})

if(PORTFOLIO_ORM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
