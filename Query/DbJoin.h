#pragma once

// std
#include <array>
#include <optional>
#include <tuple>

// Qt
#include <QString>
#include <QStringList>
#include <QSqlQuery>
#include <QVariant>

// Core
#include "../Core/DbCondition.h"
#include "../Core/DbGenericConcepts.h"
#include "../Core/DbSql.h"

// Support
#include "../Support/DbUtils.h"
// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

// ============================================================ //
//                    DB TABLE PROJECTION                       //
// ============================================================ //

/*!
 * \brief Associates a SQL entity class with the subset of columns to SELECT.
 *
 * \tparam TableT  Entity class satisfying IsSqlTable (e.g. ProductEntity)
 * \tparam Cols    Columns of interest as Parameter enum values
 *
 * If no Cols are listed the table participates in the JOIN but contributes
 * no columns to the SELECT clause — useful for bridge/pivot tables.
 *
 * Example:
 * \code
 * // Table with selected columns
 * using OrderProj   = DbTableProjection<OrderEntity,
 *                         OrderEntity::Parameter::Id,
 *                         OrderEntity::Parameter::TotalPrice>;
 *
 * // Bridge table — joins but selects nothing
 * using OrderItemProj = DbTableProjection<OrderItemEntity>;
 * \endcode
 */
template <typename TableT, auto ...Cols>
    requires DbGenericConceptsNs::IsSqlTable<TableT>
struct DbTableProjection {

    using Table = TableT;
    static constexpr std::array<typename TableT::Parameter, sizeof...(Cols)> columns = {Cols...};

    /*!
     * \brief Compile-time position of Col within this projection's column array.
     *
     * Combined with DbJoinQuery::columnOffset<Idx>() yields the absolute
     * 0-based index of the column in the query result set, making it
     * possible to call query.value(idx) without any runtime lookup.
     *
     * Returns std::numeric_limits<std::size_t>::max() if Col is not listed
     * in this projection — the caller should static_assert on that.
     */
    template <auto Col>
        requires DbGenericConceptsNs::IsTableColumn<TableT, Col>
    static constexpr std::size_t indexOf() noexcept {
        for (std::size_t i = 0; i < columns.size(); ++i) {
            if (columns[i] == Col) { return i; }
        }
        return std::numeric_limits<std::size_t>::max();
    }
};

// ── Concepts for projection types ────────────────────────────

namespace DbTableProjectionConcepts {

    template <typename T> struct is_db_table_projection : std::false_type {};
    template <typename TableT, auto ...Cols>
    struct is_db_table_projection<DbTableProjection<TableT, Cols...>> : std::true_type {};
    template <typename T>
    constexpr bool is_db_table_projection_v = is_db_table_projection<T>::value;

    template <typename T>
    concept IsDbTableProjection =
        is_db_table_projection_v<T>
        && DbGenericConceptsNs::IsSqlTable<typename T::Table>;

    template <typename ...Ts>
    concept AllDbTableProjections = (IsDbTableProjection<Ts> && ...);

} // namespace DbTableProjectionConcepts

// ============================================================ //
//                     UTILITY FUNCTIONS                        //
// ============================================================ //

namespace DbJoinNs {

    namespace DBC = DbGenericConceptsNs;

    /*!
     * \brief Generates the alias for the table at position Idx in the pack.
     *
     * Idx 0 → "t1" (FROM table), Idx 1 → "t2" (first JOIN), …
     * Having deterministic alias generation means callers never pass
     * strings by hand and can never produce a mismatch between the
     * alias used in SELECT/ON and the alias used in FROM/JOIN.
     */
    template <std::size_t Idx>
    [[nodiscard]] static consteval auto tableAlias() noexcept {
        // Idx is a compile-time template parameter, so the alias ("t1", "t2", …) is
        // built entirely at compile time with the toolkit's int→array + join helpers,
        // returning a std::array<char,N> — no runtime QString / .arg(). Convert with
        // toQString() only at the point where the alias is spliced into the query.
        constexpr std::array<char, 1> NoSep{'\0'};   // empty separator → pure concatenation
        return ConstexprHelperNs::join(NoSep, std::to_array("t"),
                                       ConstexprHelperNs::to_array_from_int<Idx + 1>());
    }

    /*!
     * \brief Builds the qualified column reference "alias.column_name".
     *
     * Used in SELECT and JOIN ON clauses to disambiguate columns that
     * appear in more than one joined table.
     *
     * \code
     * // → "t1.id"
     * auto ref = DbJoinNs::qualifiedColumn<ProductEntity,
     *                                      ProductEntity::Parameter::Id>("t1");
     * \endcode
     */
    template <typename TableT, auto Col>
        requires DBC::IsTableColumn<TableT, Col>
    [[nodiscard]] static QString qualifiedColumn(const QString & alias) noexcept {
        return QLatin1String("%1.%2").arg(
            alias,
            ConversionTypesNs::Qt_::toQString(TableT::template parameterToStr<Col>()));
    }

    /*!
     * \brief Version with compile-time table index — alias derived automatically.
     *
     * \code
     * // → "t3.name"  (Idx=2 → alias "t3")
     * auto ref = DbJoinNs::qualifiedColumn<ProductEntity,
     *                                      ProductEntity::Parameter::Name, 2>();
     * \endcode
     */
    template <typename TableT, auto Col, std::size_t Idx>
        requires DBC::IsTableColumn<TableT, Col>
    [[nodiscard]] static QString qualifiedColumn() noexcept
    { return qualifiedColumn<TableT, Col>(ConversionTypesNs::Qt_::toQString(tableAlias<Idx>())); }

} // namespace DbJoinNs

// ============================================================ //
//                       DbJoin<JoinType>                       //
// ============================================================ //

/*!
 * \brief Describes a single JOIN clause with its ON condition.
 *
 * \tparam JoinT_  The join type (Inner, Left, Cross) as a compile-time value.
 *                 Encoding the type in the template parameter lets DbJoinQuery
 *                 verify statically that each join argument has the correct type.
 *
 * Always constructed via make<…>() — direct construction is intentionally
 * inconvenient to prevent passing an alias string by hand.
 *
 * Example:
 * \code
 * auto join = DbJoin<DbSql::JoinType::Inner>::make<
 *     0, 1,                                           // t1 ON t2
 *     OrderEntity::Parameter::Id,     OrderEntity,
 *     OrderItemEntity::Parameter::OrderId, OrderItemEntity>();
 * \endcode
 */
template <DbSql::JoinType JoinT_>
struct DbJoin {

    static constexpr DbSql::JoinType type = JoinT_;
    DbCondition onCondition;

    /*!
     * \brief Type-safe factory for the ON condition.
     *
     * The alias for each table is derived from MainIdx and JoinedIdx,
     * so the caller only needs to name the tables and columns — never
     * the alias strings. Mismatched table/column pairs are caught by
     * the IsTableColumn concept at compile time.
     */
    template <std::size_t MainIdx,   std::size_t JoinedIdx,
              auto ColMain,          typename MainTableT,
              auto ColJoined,        typename JoinedTableT>
        requires (DbGenericConceptsNs::IsTableColumn<MainTableT,   ColMain>
               && DbGenericConceptsNs::IsTableColumn<JoinedTableT, ColJoined>)
    [[nodiscard]] static DbJoin make() noexcept {
        auto left  = DbJoinNs::qualifiedColumn<MainTableT,   ColMain,   MainIdx  >();
        auto right = DbJoinNs::qualifiedColumn<JoinedTableT, ColJoined, JoinedIdx>();
        return DbJoin{
            DbCondition::parameterComparisonCondition(left, DbSql::CompareOperation::Equal, right)
        };
    }
};

namespace DbJoinConcepts {

    template <typename T> struct is_db_join : std::false_type {};
    template <DbSql::JoinType JT>
    struct is_db_join<DbJoin<JT>> : std::true_type {};
    template <typename T>
    constexpr bool is_db_join_v = is_db_join<T>::value;

    template <typename T> concept IsDbJoin = is_db_join_v<T>;

} // namespace DbJoinConcepts

// ============================================================ //
//                         JoinEntry                            //
// ============================================================ //

/*!
 * \brief Bundles a join type and a projection into one template argument.
 *
 * Without JoinEntry, DbJoinQuery would need two separate parameter packs
 * (one for projections, one for join types), which C++ cannot deduce
 * simultaneously.  JoinEntry solves the ambiguity and makes the type alias
 * much more readable:
 *
 * \code
 * // Clear: each JoinEntry says "this table with this join type"
 * using MyQuery = DbJoinQuery<OrderProj,
 *     JoinEntry<DbSql::JoinType::Inner, OrderItemProj>,
 *     JoinEntry<DbSql::JoinType::Left,  ProductProj>>;
 * \endcode
 */
template <DbSql::JoinType JoinT_, typename ProjectionT>
    requires DbTableProjectionConcepts::IsDbTableProjection<ProjectionT>
struct JoinEntry {
    static constexpr DbSql::JoinType joinType = JoinT_;
    using Projection = ProjectionT;
    DbJoin<JoinT_> join;
};

namespace DbJoinConcepts {

    template <typename T> struct is_join_entry : std::false_type {};
    template <DbSql::JoinType JT, typename PT>
    struct is_join_entry<JoinEntry<JT, PT>> : std::true_type {};
    template <typename T>
    constexpr bool is_join_entry_v = is_join_entry<T>::value;

    template <typename T>  concept IsJoinEntry    = is_join_entry_v<T>;
    template <typename ...Ts> concept AllJoinEntries = (IsJoinEntry<Ts> && ...);

} // namespace DbJoinConcepts

// ============================================================ //
//                       DbJoinQuery                            //
// ============================================================ //

/*!
 * \brief Type-safe container for a SELECT query spanning multiple JOIN tables.
 *
 * \tparam MainProjection  DbTableProjection for the FROM table (alias t1)
 * \tparam JoinEntries     JoinEntry<JoinType, Projection> for each joined table
 *
 * Alias assignment is automatic:
 *   t1 = MainProjection, t2 = first JoinEntry, t3 = second JoinEntry, …
 *
 * Column index computation is fully at compile time:
 *   columnIndex<Table, Col>() returns the 0-based position of Col in the
 *   query result set, so query.value(idx) is never called with a magic number.
 *
 * Typical use:
 * \code
 * // Goal:
 * //   SELECT t1.id, t1.total_price, t3.name
 * //   FROM   orders         t1
 * //   INNER JOIN order_items t2 ON t1.id = t2.order_id
 * //   INNER JOIN products    t3 ON t2.product_id = t3.id
 * //   WHERE t1.id = ?
 *
 * using OE  = OrderEntity;      using OE_P  = OE::Parameter;
 * using OIE = OrderItemEntity;  using OIE_P = OIE::Parameter;
 * using PE  = ProductEntity;    using PE_P  = PE::Parameter;
 * constexpr auto Inner = DbSql::JoinType::Inner;
 *
 * using OrderProj    = DbTableProjection<OE,  OE_P::Id, OE_P::TotalPrice>;
 * using OrderItemProj= DbTableProjection<OIE>;             // bridge only
 * using ProductProj  = DbTableProjection<PE,  PE_P::Name>;
 *
 * auto j1 = DbJoin<Inner>::make<0,1, OE_P::Id, OE, OIE_P::OrderId,    OIE>();
 * auto j2 = DbJoin<Inner>::make<1,2, OIE_P::ProductId, OIE, PE_P::Id, PE>();
 *
 * auto where = DbCondition::basicCondition(
 *     DbJoinNs::qualifiedColumn<OE, OE_P::Id, 0>(),
 *     DbSql::CompareOperation::Equal, orderId);
 *
 * using Query = DbJoinQuery<OrderProj,
 *     JoinEntry<Inner, OrderItemProj>,
 *     JoinEntry<Inner, ProductProj>>;
 *
 * QSqlQuery result = Query::make(j1, j2).withWhere(where).build();
 *
 * while (result.next()) {
 *     int     id    = result.value(Query::columnIndex<OE, OE_P::Id>()).toInt();
 *     QString name  = result.value(Query::columnIndex<PE, PE_P::Name>()).toString();
 * }
 * \endcode
 */
template <typename MainProjection, typename ...JoinEntries>
    requires (DbTableProjectionConcepts::IsDbTableProjection<MainProjection>
           && DbJoinConcepts::AllJoinEntries<JoinEntries...>)
struct DbJoinQuery {

    static constexpr std::size_t JoinCount = sizeof...(JoinEntries);

    // Each element is DbJoin<JoinT_> matching the JoinEntry's declared type.
    std::tuple<DbJoin<JoinEntries::joinType>...> joins;
    std::optional<DbCondition> whereCondition;

    // ── Factory ───────────────────────────────────────────────

    [[nodiscard]] static DbJoinQuery make(DbJoin<JoinEntries::joinType>... args) noexcept {
        return DbJoinQuery{std::make_tuple(std::move(args)...), std::nullopt};
    }

    [[nodiscard]] DbJoinQuery withWhere(DbCondition cond) noexcept {
        whereCondition = std::move(cond);
        return *this;
    }

    // ── Compile-time column index computation ─────────────────

    /*!
     * \brief 0-based index of Col (belonging to TargetTable) in the SELECT result.
     *
     * Combines tableIndexOf<TargetTable>() + columnOffset<idx>() + indexOf<Col>()
     * so callers never do the arithmetic manually.
     *
     * \code
     * // Both indices computed at compile time — no magic numbers.
     * constexpr auto idIdx   = Query::columnIndex<OE,  OE_P::Id>();
     * constexpr auto nameIdx = Query::columnIndex<PE,  PE_P::Name>();
     * \endcode
     */
    template <typename TargetTable, auto Col>
        requires DbGenericConceptsNs::IsTableColumn<TargetTable, Col>
    static constexpr std::size_t columnIndex() noexcept {
        constexpr std::size_t tIdx = tableIndexOf<TargetTable>();
        return columnOffset<tIdx>() + projectionIndexOf<tIdx, Col>();
    }

    /*!
     * \brief Sum of column counts for all projections before position TableIdx.
     *
     * Projection at Idx 0 → offset 0; if it has 2 columns, Idx 1 starts at 2; etc.
     */
    template <std::size_t TableIdx>
    static constexpr std::size_t columnOffset() noexcept {
        if constexpr (TableIdx == 0) { return 0; }
        else { return columnOffsetImpl(std::make_index_sequence<TableIdx>{}); }
    }

    // ── SQL query builder ─────────────────────────────────────

    /*!
     * \brief Produces a prepared QSqlQuery with placeholders bound.
     *
     * Generates the full SELECT … FROM … JOIN … WHERE … string and calls
     * query.prepare() + addBindValue() for each WHERE parameter.
     * Execution is left to the caller so it can be wrapped in a transaction.
     */
    [[nodiscard]] QSqlQuery build() const noexcept {
        using KW = DbSql::KeyWord;
        using SP = DbUtilsNs::SpacePosition;
        constexpr std::size_t MainIdx = 0;

        QString sql;

        // SELECT columns
        QStringList cols;
        auto mainCols = buildColumnsForProjection<MainProjection, MainIdx>(
            std::make_index_sequence<MainProjection::columns.size()>{});
        if (!mainCols.isEmpty()) { cols << mainCols; }
        collectJoinedColumns(cols, std::index_sequence_for<JoinEntries...>{});

        static_assert(
            (MainProjection::columns.size() > 0)
                || ((JoinEntries::Projection::columns.size() > 0) || ... || false),
            "DbJoinQuery: at least one projection must specify columns to SELECT. "
            "Use DbTableProjection<T> with no columns only for bridge tables.");

        DbUtilsNs::appendWithSpaces<SP::Right>(DbSql::toString(KW::Select), sql);
        sql += cols.join(QLatin1String(", "));

        // FROM main_table t1
        DbUtilsNs::appendWithSpaces<SP::Both>(DbSql::toString(KW::From), sql);
        constexpr auto MainTableName = MainProjection::Table::tableName();
        DbUtilsNs::appendWithSpaces<SP::Right>(MainTableName, sql);
        sql += ConversionTypesNs::Qt_::toQString(DbJoinNs::tableAlias<MainIdx>());

        // JOIN clauses
        buildJoins(sql, std::index_sequence_for<JoinEntries...>{});

        // WHERE clause
        if (whereCondition.has_value() && whereCondition->isValid()) {
            DbUtilsNs::appendWithSpaces<SP::Both>(DbSql::toString(KW::Where), sql);
            sql += whereCondition->condition();
        }

        QSqlQuery query;
        query.prepare(sql);
        if (whereCondition.has_value()) {
            for (const QVariant &v : whereCondition->values()) { query.addBindValue(v); }
        }

        return query;
    }

private:

    // ── Table index lookup ────────────────────────────────────

    template <typename TargetTable>
    static constexpr std::size_t tableIndexOf() noexcept {
        if constexpr (std::is_same_v<typename MainProjection::Table, TargetTable>) { return 0; }
        else { return tableIndexOfInJoins<TargetTable>(std::index_sequence_for<JoinEntries...>{}); }
    }

    template <typename TargetTable, std::size_t ...Is>
    static constexpr std::size_t tableIndexOfInJoins(std::index_sequence<Is...>) noexcept {
        std::size_t found = std::numeric_limits<std::size_t>::max();
        ((std::is_same_v<
              typename std::tuple_element_t<Is, std::tuple<JoinEntries...>>::Projection::Table,
              TargetTable>
          && (found = Is + 1, true)) || ...);
        return found;
    }

    // ── Projection index lookup ───────────────────────────────

    template <std::size_t TableIdx, auto Col>
    static constexpr std::size_t projectionIndexOf() noexcept {
        if constexpr (TableIdx == 0) { return MainProjection::template indexOf<Col>(); }
        else {
            using Proj = typename std::tuple_element_t<
                TableIdx - 1, std::tuple<JoinEntries...>>::Projection;
            return Proj::template indexOf<Col>();
        }
    }

    // ── Column offset helpers ─────────────────────────────────

    template <std::size_t ...Is>
    static constexpr std::size_t columnOffsetImpl(std::index_sequence<Is...>) noexcept
    { return (projectionSize<Is>() + ... + 0); }

    template <std::size_t Is>
    static constexpr std::size_t projectionSize() noexcept {
        if constexpr (Is == 0) { return MainProjection::columns.size(); }
        else { return std::tuple_element_t<Is - 1, std::tuple<JoinEntries...>>::Projection::columns.size(); }
    }

    // ── SQL string builders ───────────────────────────────────

    template <typename Projection, std::size_t TableIdx, std::size_t ...ColIdx>
    [[nodiscard]] static QString buildColumnsForProjection(
        std::index_sequence<ColIdx...>) noexcept
    {
        if constexpr (sizeof...(ColIdx) == 0) { return {}; }
        const QString alias = ConversionTypesNs::Qt_::toQString(DbJoinNs::tableAlias<TableIdx>());
        QStringList   cols;
        ((cols << DbJoinNs::qualifiedColumn<
              typename Projection::Table,
              Projection::columns[ColIdx]>(alias)), ...);
        return cols.join(QLatin1String(", "));
    }

    template <std::size_t ...Is>
    void collectJoinedColumns(QStringList &cols,
                              std::index_sequence<Is...>) const noexcept {
        ([&] {
            using Entry = std::tuple_element_t<Is, std::tuple<JoinEntries...>>;
            using Proj  = typename Entry::Projection;
            constexpr std::size_t N = Proj::columns.size();
            if constexpr (N > 0) {
                auto projCols = buildColumnsForProjection<Proj, Is + 1>(
                    std::make_index_sequence<N>{});
                if (!projCols.isEmpty()) { cols << projCols; }
            }
        }(), ...);
    }

    template <std::size_t ...Is>
    void buildJoins(QString &sql, std::index_sequence<Is...>) const noexcept {
        ([&] {
            using SP    = DbUtilsNs::SpacePosition;
            using Entry = std::tuple_element_t<Is, std::tuple<JoinEntries...>>;
            using Proj  = typename Entry::Projection;
            const auto &j = std::get<Is>(joins);
            DbUtilsNs::appendWithSpaces<SP::Both>(DbSql::toString(j.type), sql);
            constexpr auto TableName = Proj::Table::tableName();
            DbUtilsNs::appendWithSpaces<SP::Right>(TableName, sql);
            sql += ConversionTypesNs::Qt_::toQString(DbJoinNs::tableAlias<Is + 1>());
            DbUtilsNs::appendWithSpaces<SP::Both>(DbSql::toString(DbSql::KeyWord::On), sql);
            sql += j.onCondition.condition();
        }(), ...);
    }
};

namespace DbJoinQueryConcepts {
    template <typename T> struct is_db_join_query : std::false_type {};
    template <typename MP, typename ...JEs>
    struct is_db_join_query<DbJoinQuery<MP, JEs...>> : std::true_type {};
    template <typename T>
    constexpr bool is_db_join_query_v = is_db_join_query<T>::value;
    template <typename T>
    concept IsDbJoinQuery = is_db_join_query_v<T>;
} // namespace DbJoinQueryConcepts
