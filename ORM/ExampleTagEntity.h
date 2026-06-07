#pragma once

// std
#include <array>
#include <optional>

// Core
#include "../Core/DbGenericConcepts.h"

// ORM
#include "CommonTableFunctions.h"

// ============================================================ //
//   EXAMPLE ENTITY — a table whose ONLY column is the PK        //
// ============================================================ //

/*!
 * \brief Minimal entity with only an auto-increment primary key — nothing else to insert.
 *
 * Deliberately declares NO asInsertTuple(): there are no non-PK columns to bind. This is the
 * edge case the insert builder must special-case, because SQLite rejects the empty form
 * "INSERT INTO t () VALUES ()" and requires "INSERT INTO t DEFAULT VALUES" instead.
 * DbInsert detects the absence of asInsertTuple at compile time (DbInsert::HasAsInsertTuple)
 * and emits the DEFAULT VALUES form — see Query/DbInsert.h and tests/tst_dbinsert.cpp.
 *
 * Apart from the missing asInsertTuple it follows the same IsSqlTable contract as the other
 * example entities (see ExampleProductEntity.h for the documented reference).
 */
class TagEntity {
public:

    enum class Parameter { Id = 0 };

    static constexpr auto tableName() noexcept { return std::to_array("tags"); }

    static constexpr Parameter g_PrimaryKey            = Parameter::Id;
    static constexpr int       g_PrimaryKeyCardinality = 1;

    [[nodiscard]] static constexpr auto tableColSequence() noexcept {
        constexpr auto seq = std::array{ Parameter::Id };
        static_assert(CommonTableFunctions::is_valid_col_sequence(seq),
                      "tableColSequence must be 0-based, sorted, and contiguous");
        return seq;
    }

    template <Parameter Par>
    [[nodiscard]] static constexpr auto parameterToStr() noexcept {
        if constexpr (Par == Parameter::Id) { return std::to_array("id"); }
        else { static_assert(false, "Unknown Parameter value"); }
    }

    template <Parameter Par>
    [[nodiscard]] static constexpr auto parameter() noexcept {
        if constexpr (Par == Parameter::Id) { return &TagEntity::id; }
        else { static_assert(false, "Unknown Parameter value"); }
    }

    [[nodiscard]] static consteval auto identifierColumns() noexcept
    { return std::array{ Parameter::Id }; }

    std::optional<int> id;
    // No asInsertTuple(): the auto-increment PK is the only column.
};

static_assert(DbGenericConceptsNs::IsSqlTable<TagEntity>,
              "TagEntity must satisfy the IsSqlTable concept");
