# ─────────────────────────────────────────────────────────────
# Unit tests — built on QtTest (ships with Qt, no external deps).
#
# Each tst_*.cpp is a self-contained QtTest QObject with QTEST_MAIN,
# compiled to its own executable and registered with CTest.
# Run all with:  ctest --output-on-failure
# ─────────────────────────────────────────────────────────────

find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Test)

# AUTOMOC is required: QtTest classes use the Q_OBJECT / private slots machinery.
set(CMAKE_AUTOMOC ON)

set(PORTFOLIO_ORM_TESTS
    tst_dbsql
    tst_dbtype
    tst_dbcondition
    tst_dbentry
    tst_commontablefunctions
    tst_dbjoin
    tst_dbinsert
    tst_reactivedraincache
)

foreach(test_name IN LISTS PORTFOLIO_ORM_TESTS)
    add_executable(${test_name} "${test_name}.cpp")
    target_link_libraries(${test_name} PRIVATE
        portfolio_orm::orm
        Qt${QT_VERSION_MAJOR}::Test)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()
