#pragma once

// Qt
#include <QStringList>
#include <QSqlQuery>

// Core
#include "../Core/DbType.h"
#include "../Core/DbCondition.h"

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

// ============================================================ //
//              GENERIC ORM TABLE OPERATIONS                    //
// ============================================================ //

/*!
 * \brief Template utilities shared by every entity class.
 *
 * All functions are static and operate generically on any type that
 * satisfies the IsSqlTable structural contract.  Entity classes delegate
 * to these functions rather than duplicating the implementation.
 *
 * Key functions:
 *
 *  getPar<Par>(entity)
 *    Returns a reference (or const-ref) to the member variable for
 *    Parameter Par, resolving pointer-to-member at compile time.
 *    Works transparently on both value types and raw pointers.
 *
 *  setPar<Par>(entity, value)
 *    Assigns value to the member variable for Par with automatic type
 *    coercion: VarChar/LongText fields receive a wrapper construction,
 *    enums are cast to their underlying type, std::optional is unwrapped.
 *
 *  dbKeyGetValTuple<TableT>()
 *    Builds a std::tuple of DbKeyGetValStruct elements — one per column
 *    in tableColSequence() — associating each column name with its
 *    pointer-to-member.  Used by basicConditionFromDbKeyGetFunctions()
 *    to generate WHERE clauses for containment checks.
 *
 *  checkForNotRedundantRowsForInsert(list)
 *    O(n²) duplicate detection based on identifierColumns().
 *    Called before INSERT to catch logic errors before they hit the DB.
 *
 *  insertElemetsQuery<ReturnId>(elements)
 *    Builds the INSERT INTO … VALUES (?,?…) QSqlQuery.
 *    If ReturnId is true and more than one row is inserted, a RETURNING
 *    clause is added to retrieve the generated identifiers.
 *
 *  is_valid_col_sequence(array)
 *    Validates at compile time that an entity's tableColSequence() array
 *    starts at 0, is sorted, and is contiguous — a prerequisite for
 *    using Parameter values as array indices safely.
 */
namespace CommonTableFunctions {

    // ── Member variable access ────────────────────────────────

    /*!
     * \brief Returns a reference to the member variable for Parameter Par.
     *
     * Handles both value types and raw pointers uniformly, so callers
     * need not care about how the entity is stored.
     */
    template <auto Par, typename TableT>
    static decltype(auto) getPar(TableT &&ele) noexcept {
        using RawT  = std::remove_reference_t<TableT>;
        using Table = std::remove_pointer_t<RawT>;
        constexpr auto MemberPtr = Table::template parameter<Par>();
        auto &obj = [](TableT &e) -> Table & {
            if constexpr (std::is_pointer_v<RawT>) { return *e; }
            else                                   { return  e; }
        }(ele);
        return (obj.*MemberPtr); // parentheses preserve lvalue-ref category
    }

    /*!
     * \brief Assigns val to the member variable for Parameter Par.
     *
     * Coercion rules:
     *  - VarChar / LongText fields: construct the wrapper from val.
     *  - std::optional fields: the optional is unwrapped to its inner type.
     *  - Same type: direct assignment (move if possible).
     *  - Otherwise: static_cast.
     */
    template <auto Par, typename TableT, typename ValToSet>
    static void setPar(TableT &&ele, ValToSet &&val) noexcept {
        auto &dst = getPar<Par>(ele);
        using DstT     = std::remove_cvref_t<decltype(dst)>;
        using RealDstT = FunctionTraitsNs::optional_value_t<DstT>;

        if constexpr (DbTypeUtility::is_db_string_type_v<RealDstT>) {
            dst = RealDstT{std::forward<ValToSet>(val)};
        } else if constexpr (std::is_same_v<DstT, std::remove_cvref_t<ValToSet>>) {
            dst = std::forward<ValToSet>(val);
        } else {
            dst = static_cast<RealDstT>(std::forward<ValToSet>(val));
        }
    }

    // ── Column sequence validation ────────────────────────────

    template <typename Enum> requires (std::is_enum_v<Enum>)
    [[nodiscard]] static constexpr bool compare(Enum a, Enum b) noexcept {
        using U = std::underlying_type_t<Enum>;
        return static_cast<U>(a) < static_cast<U>(b);
    }

    template <typename Enum, std::size_t N> requires (std::is_enum_v<Enum>)
    constexpr bool is_contiguous_inc_by_one(const std::array<Enum, N> &arr) noexcept {
        if constexpr (N < 2) { return true; }
        for (std::size_t i = 1; i < N; ++i) {
            using U = std::underlying_type_t<Enum>;
            if (static_cast<U>(arr[i]) - static_cast<U>(arr[i-1]) != 1) { return false; }
        }
        return true;
    }

    /*!
     * \brief Validates that an entity's column sequence is dense and 0-based.
     *
     * Three invariants enforced:
     *  1. First element has underlying value 0 (safe to use as array index).
     *  2. Elements are sorted ascending.
     *  3. Elements are contiguous (no gaps) — no hidden column numbers.
     */
    template <typename Enum, std::size_t N> requires (std::is_enum_v<Enum>)
    [[nodiscard]] static constexpr bool is_valid_col_sequence(
        const std::array<Enum, N> &val) noexcept
    {
        using U = std::underlying_type_t<Enum>;
        bool startsFromZero  = !val.empty() && static_cast<U>(val[0]) == 0;
        bool isSorted        = std::is_sorted(val.begin(), val.end(), &compare<Enum>);
        bool isContiguous    = is_contiguous_inc_by_one(val);
        return startsFromZero && isSorted && isContiguous;
    }

    // ── dbKeyGetValTuple ──────────────────────────────────────

    template <std::size_t N>
    [[nodiscard]] static constexpr std::string_view toStringView(
        const std::array<char, N> &val) noexcept
    { return {val.data(), val.size() - 1}; }

    /*!
     * \brief Builds a tuple of (column_name, pointer-to-member) pairs.
     *
     * Iterates over tableColSequence() at compile time using an index
     * sequence, producing a heterogeneous tuple where each element is a
     * DbKeyGetValStruct.  The tuple is then applied (via std::apply) to
     * build WHERE conditions without any runtime string lookup.
     */
    template <typename TableT>
    [[nodiscard]] static auto dbKeyGetValTuple() noexcept {
        constexpr auto Cols = TableT::tableColSequence();
        static_assert(is_valid_col_sequence(Cols), "tableColSequence() must be 0-based, sorted, and contiguous");
        return []<std::size_t ...Is>(std::index_sequence<Is...>) {
            return std::make_tuple(
                DbKeyGetValStruct{
                    TableT::template parameterToStr<Cols[Is]>(),
                    TableT::template parameter<Cols[Is]>()
                }...
            );
        }(std::make_index_sequence<Cols.size()>{});
    }

    // ── Duplicate detection ───────────────────────────────────

    /*!
     * \brief O(n²) check that no two rows in 'list' share the same unique identifier.
     *
     * Compares elements on the columns returned by identifierColumns(),
     * skipping the primary key (which is undefined before INSERT).
     * Call this before insertElemetsQuery() to catch logic errors early.
     */
    template <typename TableT>
    [[nodiscard]] static bool checkForNotRedundantRowsForInsert(
        const QList<TableT> &list) noexcept
    {
        using Pure = std::remove_cvref_t<std::remove_pointer_t<TableT>>;

        constexpr auto AreEqualAt =
            []<std::size_t I>(const TableT &a, const TableT &b) -> bool {
                constexpr auto Ids = Pure::identifierColumns();
                if constexpr (I >= Ids.size())                   { return true; }
                else if constexpr (Ids[I] == Pure::g_PrimaryKey) { return true; }
                else                                             { return getPar<Ids[I]>(a) == getPar<Ids[I]>(b); }
            };

        constexpr auto AreEqual =
            []<std::size_t ...Is>(const TableT &a, const TableT &b,
                                  std::index_sequence<Is...>) -> bool {
                return (AreEqualAt.template operator()<Is>(a, b) && ...);
            };

        constexpr auto Ids = Pure::identifierColumns();
        for (std::size_t i = 0; i < static_cast<std::size_t>(list.size()); ++i) {
            for (std::size_t j = i + 1; j < static_cast<std::size_t>(list.size()); ++j) {
                if (AreEqual(list.at(i), list.at(j),
                             std::make_index_sequence<Ids.size()>{}))
                    return false;
            }
        }
        return true;
    }

    // ── Compile-time column name join ─────────────────────────

    template <typename Table, auto EnumVect, auto Separator, std::size_t ...Is>
    [[nodiscard]] static constexpr auto joinEnumsAsStrImpl(
        std::index_sequence<Is...>) noexcept
    {
        return ConstexprHelperNs::join(
            Separator, Table::template parameterToStr<EnumVect.at(Is)>()...);
    }

    /*!
     * \brief Produces a compile-time string of identifier column names joined by ", ".
     *
     * Used to generate the RETURNING clause in multi-row INSERT statements.
     * E.g. for identifierColumns() = {Id, Name} → "id, name"
     */
    template <typename Table>
    [[nodiscard]] static constexpr auto joinTableRowIdentifierEnums() noexcept {
        using Pure = std::remove_cvref_t<std::remove_pointer_t<Table>>;
        constexpr auto Sep    = std::to_array(", ");
        constexpr auto IdVect = Pure::identifierColumns();
        constexpr std::size_t N = std::tuple_size_v<decltype(IdVect)>;
        return joinEnumsAsStrImpl<Pure, IdVect, Sep>(std::make_index_sequence<N>{});
    }

    // ── Generic accessor helpers ──────────────────────────────

    template <typename Obj>
    [[nodiscard]] static QStringList genericPrimaryKeyList() noexcept {
        return {ConversionTypesNs::Qt_::toQString(
            Obj::parameterToStr(Obj::g_PrimaryKey))};
    }

    template <typename Obj, typename T>
    [[nodiscard]] static auto getPrimaryKeyFnValue(const T &accessPk) noexcept {
        static_assert(std::is_invocable_v<T, Obj>,
                      "accessPk must be invocable with Obj");
        return std::make_tuple([=](const Obj &ele) {
            using Ret = std::invoke_result_t<T, Obj>;
            auto res  = std::invoke(accessPk, ele);
            if constexpr (FunctionTraitsNs::is_std_optional_v<std::decay_t<Ret>>) { return res.value(); }
            else { return res; }
        });
    }

} // namespace CommonTableFunctions
