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
//   SECOND EXAMPLE ENTITY — used to demonstrate/test JOINs     //
// ============================================================ //

/*!
 * \brief A second domain-neutral entity, bridge between an order and a product.
 *
 * Exists primarily to demonstrate a realistic two-table JOIN with
 * ProductEntity (order_items.product_id → products.id) and to give the
 * test suite something to join against.  Follows the identical IsSqlTable
 * pattern as ProductEntity.
 */
class OrderItemEntity {

public:

    enum class Parameter {
        Id        = 0,
        OrderId   = 1,
        ProductId = 2,
        Quantity  = 3,
    };

    static constexpr const auto tableName() noexcept
    { return std::to_array("order_items"); }

    static constexpr Parameter g_PrimaryKey            = Parameter::Id;
    static constexpr int       g_PrimaryKeyCardinality = 1;

    [[nodiscard]] static constexpr auto tableColSequence() noexcept {
        constexpr auto seq = std::array{
            Parameter::Id, Parameter::OrderId, Parameter::ProductId, Parameter::Quantity,
        };
        static_assert(CommonTableFunctions::is_valid_col_sequence(seq),
                      "tableColSequence must be 0-based, sorted, and contiguous");
        return seq;
    }

    template <Parameter Par>
    [[nodiscard]] static constexpr auto parameterToStr() noexcept {
        if constexpr      (Par == Parameter::Id)        { return std::to_array("id"); }
        else if constexpr (Par == Parameter::OrderId)   { return std::to_array("order_id"); }
        else if constexpr (Par == Parameter::ProductId) { return std::to_array("product_id"); }
        else if constexpr (Par == Parameter::Quantity)  { return std::to_array("quantity"); }
        else { static_assert(false, "Unknown Parameter value"); }
    }

    template <Parameter Par>
    [[nodiscard]] static constexpr auto parameter() noexcept {
        if constexpr      (Par == Parameter::Id)        { return &OrderItemEntity::id; }
        else if constexpr (Par == Parameter::OrderId)   { return &OrderItemEntity::orderId; }
        else if constexpr (Par == Parameter::ProductId) { return &OrderItemEntity::productId; }
        else if constexpr (Par == Parameter::Quantity)  { return &OrderItemEntity::quantity; }
        else { static_assert(false, "Unknown Parameter value"); }
    }

    [[nodiscard]] static consteval auto identifierColumns() noexcept {
        // A product appears at most once per order → (order_id, product_id) is the logical key.
        return std::array{Parameter::Id, Parameter::OrderId, Parameter::ProductId};
    }

    [[nodiscard]] static auto dbKeyGetValTuple() noexcept
    { return CommonTableFunctions::dbKeyGetValTuple<OrderItemEntity>(); }

    [[nodiscard]] static auto asInsertTuple(const OrderItemEntity &e) noexcept {
        namespace F = DbEntry::Factory;
        return std::make_tuple(
            F::insertScheme<Parameter::OrderId>(e),
            F::insertScheme<Parameter::ProductId>(e),
            F::insertScheme<Parameter::Quantity>(e)
        );
    }

    std::optional<int> id;
    int                orderId   = 0;
    int                productId = 0;
    int                quantity  = 1;
};

static_assert(DbGenericConceptsNs::IsSqlTable<OrderItemEntity>,
              "OrderItemEntity must satisfy the IsSqlTable concept");
