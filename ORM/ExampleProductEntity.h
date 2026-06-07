#pragma once

// std
#include <array>
#include <optional>

// Core
#include "../Core/DbEntry.h"
#include "../Core/DbGenericConcepts.h"
#include "../Core/DbType.h"

// ORM
#include "CommonTableFunctions.h"

// ============================================================ //
//     EXAMPLE ENTITY — demonstrating the SqlTable ORM pattern  //
// ============================================================ //

/*!
 * \brief Example entity class following the compile-time ORM contract.
 *
 * This class is intentionally domain-neutral (a "product" in a catalogue)
 * to demonstrate the structural pattern without any project-specific context.
 *
 * In a real project there would be many such classes (User, Order, Invoice, …)
 * all following the identical structure.  Because the ORM machinery is entirely
 * generic, adding a new entity class requires no changes to any shared code.
 *
 * What each static member provides:
 *
 *  tableName()
 *    Compile-time string identifying the DB table.  Returns std::array<char,N>
 *    so it satisfies IsStringViewCompatible and costs nothing at runtime.
 *
 *  Parameter (enum class)
 *    Strongly-typed column identifier.  Every column has exactly one enum
 *    value; using an int or a raw string elsewhere is a compile error.
 *
 *  tableColSequence()
 *    Returns the canonical ordered array of Parameter values.
 *    is_valid_col_sequence() asserts at compile time that the sequence
 *    is 0-based, sorted, and contiguous (no gaps).
 *
 *  parameterToStr<Par>()
 *    Maps a Parameter value to its SQL column name at compile time.
 *    The return type is std::array<char,N>, compatible with string_view,
 *    so no heap allocation is needed for any string operation.
 *
 *  parameter<Par>()
 *    Returns the pointer-to-member for Par.
 *    CommonTableFunctions::getPar / setPar use this to read and write
 *    member variables generically without the entity class knowing about
 *    the ORM internals.
 *
 *  identifierColumns()
 *    The columns that form the unique "logical key" of a row (distinct
 *    from the auto-increment primary key).  Used by the duplicate
 *    detector and the RETURNING clause generator.
 *
 *  asInsertTuple(entity)
 *    Produces a std::tuple<InsertScheme<T1>, InsertScheme<T2>, …> — one
 *    element per non-PK column — which the ORM engine unfolds at compile
 *    time to build VALUES(?,?,…) with no runtime reflection.
 *
 * Static assertions guarantee correctness at compile time:
 *  - is_valid_col_sequence  ensures the enum sequence has no gaps.
 *  - static_assert(IsSqlTable<ProductEntity>) verifies the full contract.
 */
class ProductEntity {

public:

    // ── Column identifier enum ────────────────────────────────

    enum class Parameter {
        Id            = 0,
        Name          = 1,
        Category      = 2,
        PriceEuroCent = 3,   // stored as integer cents to avoid floating-point issues
        Description   = 4,
        StockQuantity = 5,
    };

    // ── Typed column aliases ──────────────────────────────────

    using NameType     = VarChar<255>;
    using CategoryType = VarChar<100>;

    // ── Table metadata ────────────────────────────────────────

    static constexpr const auto tableName() noexcept
    { return std::to_array("products"); }

    static constexpr Parameter g_PrimaryKey          = Parameter::Id;
    static constexpr int       g_PrimaryKeyCardinality = 1;

    // ── Column sequence ───────────────────────────────────────

    [[nodiscard]] static constexpr auto tableColSequence() noexcept {
        constexpr auto seq = std::array{
            Parameter::Id,
            Parameter::Name,
            Parameter::Category,
            Parameter::PriceEuroCent,
            Parameter::Description,
            Parameter::StockQuantity,
        };
        static_assert(CommonTableFunctions::is_valid_col_sequence(seq),
                      "tableColSequence must be 0-based, sorted, and contiguous");
        return seq;
    }

    // ── parameterToStr<Par>() ─────────────────────────────────
    // Maps each Parameter to its SQL column name at compile time.
    // The function is constexpr; std::to_array produces a std::array<char,N>
    // (IsStringViewCompatible) so the compiler can use it in static contexts.

    template <Parameter Par>
    [[nodiscard]] static constexpr auto parameterToStr() noexcept {
        if constexpr      (Par == Parameter::Id)            { return std::to_array("id"); }
        else if constexpr (Par == Parameter::Name)          { return std::to_array("name"); }
        else if constexpr (Par == Parameter::Category)      { return std::to_array("category"); }
        else if constexpr (Par == Parameter::PriceEuroCent) { return std::to_array("price_euro_cent"); }
        else if constexpr (Par == Parameter::Description)   { return std::to_array("description"); }
        else if constexpr (Par == Parameter::StockQuantity) { return std::to_array("stock_quantity"); }
        else { static_assert(false, "Unknown Parameter value"); }
    }

    // ── parameter<Par>() — pointer-to-member dispatch ─────────
    // Returns the pointer-to-member for Par.  The ORM engine calls this
    // to read/write fields generically without any runtime lookup.

    template <Parameter Par>
    [[nodiscard]] static constexpr auto parameter() noexcept {
        if constexpr      (Par == Parameter::Id)            { return &ProductEntity::id; }
        else if constexpr (Par == Parameter::Name)          { return &ProductEntity::name; }
        else if constexpr (Par == Parameter::Category)      { return &ProductEntity::category; }
        else if constexpr (Par == Parameter::PriceEuroCent) { return &ProductEntity::priceEuroCent; }
        else if constexpr (Par == Parameter::Description)   { return &ProductEntity::description; }
        else if constexpr (Par == Parameter::StockQuantity) { return &ProductEntity::stockQuantity; }
        else { static_assert(false, "Unknown Parameter value"); }
    }

    // ── Unique identifier columns (excluding primary key) ─────
    // Used by the duplicate detector and to generate the RETURNING clause.

    [[nodiscard]] static consteval auto identifierColumns() noexcept {
        return std::array{Parameter::Id, Parameter::Name};
    }

    // ── ORM boilerplate delegated to CommonTableFunctions ─────

    [[nodiscard]] static auto dbKeyGetValTuple() noexcept
    { return CommonTableFunctions::dbKeyGetValTuple<ProductEntity>(); }

    [[nodiscard]] static QStringList primaryKeyList() noexcept {
        return {ConversionTypesNs::Qt_::toQString(parameterToStr<g_PrimaryKey>())};
    }

    // ── INSERT payload builder ─────────────────────────────────
    // Returns a tuple of InsertScheme elements (one per non-PK column).
    // The ORM engine unfolds this tuple at compile time to generate
    // INSERT INTO products (name, category, …) VALUES (?, ?, …).

    [[nodiscard]] static auto asInsertTuple(const ProductEntity &e) noexcept {
        Q_ASSERT_X(!e.name.isEmpty(),     Q_FUNC_INFO, "name must not be empty");
        Q_ASSERT_X(!e.category.isEmpty(), Q_FUNC_INFO, "category must not be empty");

        namespace F = DbEntry::Factory;
        return std::make_tuple(
            F::insertScheme<Parameter::Name>(e),
            F::insertScheme<Parameter::Category>(e),
            F::insertScheme<Parameter::PriceEuroCent>(e),
            F::insertScheme<Parameter::Description>(e),
            F::insertScheme<Parameter::StockQuantity>(e)
        );
    }

    // ── Data members ──────────────────────────────────────────
    // std::optional<int> id — nullopt before INSERT (auto-assigned by DB)

    std::optional<int> id;
    NameType           name;
    CategoryType       category;
    std::optional<int> priceEuroCent;   // nullopt → NULL in the database
    LongText           description;
    int                stockQuantity = 0;
};

// Verify the contract at compile time — will produce a clear error
// if any required static member is missing or has the wrong signature.
static_assert(DbGenericConceptsNs::IsSqlTable<ProductEntity>,
              "ProductEntity must satisfy the IsSqlTable concept");

// ============================================================ //
//                     USAGE EXAMPLES                           //
// ============================================================ //

/*
 * ── Example 1: building a WHERE condition ────────────────────
 *
 *   using PE  = ProductEntity;
 *   using P   = PE::Parameter;
 *   using Cmp = DbSql::CompareOperation;
 *
 *   // Find in-stock products in the "electronics" category priced below €50
 *   auto where =
 *       DbCondition::basicCondition("category", Cmp::Equal, QString("electronics"))
 *    && DbCondition::basicCondition("price_euro_cent", Cmp::Lesser, 5000)
 *    && DbCondition::basicCondition("stock_quantity",  Cmp::Greater, 0);
 *   // → "category = ? AND price_euro_cent < ? AND stock_quantity > ?"
 *
 *
 * ── Example 2: type-safe JOIN with ProductEntity ─────────────
 *
 *   // Suppose we have an OrderItemEntity with columns:
 *   //   Id, OrderId, ProductId, Quantity
 *   //
 *   // Goal:
 *   //   SELECT t1.name, t1.price_euro_cent, t2.quantity
 *   //   FROM   products    t1
 *   //   INNER JOIN order_items t2 ON t1.id = t2.product_id
 *   //   WHERE  t2.order_id = ?
 *
 *   using PE   = ProductEntity;   using PE_P  = PE::Parameter;
 *   using OIE  = OrderItemEntity; using OIE_P = OIE::Parameter;
 *   constexpr auto Inner = DbSql::JoinType::Inner;
 *
 *   using ProductProj   = DbTableProjection<PE,
 *                             PE_P::Name, PE_P::PriceEuroCent>;           // t1
 *   using OrderItemProj = DbTableProjection<OIE,
 *                             OIE_P::Quantity>;                            // t2
 *
 *   auto join = DbJoin<Inner>::make<
 *       0, 1,                                               // t1 ON t2
 *       PE_P::Id, PE, OIE_P::ProductId, OIE>();
 *
 *   auto where = DbCondition::basicCondition(
 *       DbJoinNs::qualifiedColumn<OIE, OIE_P::OrderId, 1>(),  // "t2.order_id"
 *       DbSql::CompareOperation::Equal, orderId);
 *
 *   using Query = DbJoinQuery<ProductProj,
 *       JoinEntry<Inner, OrderItemProj>>;
 *
 *   QSqlQuery result = Query::make(join).withWhere(where).build();
 *
 *   struct LineItem { QString name; int priceCent; int qty; };
 *   QList<LineItem> items;
 *   while (result.next()) {
 *       items.append({
 *           result.value(Query::columnIndex<PE,  PE_P::Name>()).toString(),
 *           result.value(Query::columnIndex<PE,  PE_P::PriceEuroCent>()).toInt(),
 *           result.value(Query::columnIndex<OIE, OIE_P::Quantity>()).toInt()
 *       });
 *   }
 *
 *
 * ── Example 3: generic read / write via getPar / setPar ──────
 *
 *   ProductEntity p;
 *   CommonTableFunctions::setPar<PE_P::Name>(p, QString("Wireless Mouse"));
 *   CommonTableFunctions::setPar<PE_P::StockQuantity>(p, 42);
 *
 *   const auto &name = CommonTableFunctions::getPar<PE_P::Name>(p);
 *   // name is const NameType & — no runtime string lookup, no cast
 */
