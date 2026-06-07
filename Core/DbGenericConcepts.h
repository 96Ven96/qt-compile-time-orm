#pragma once

// std
#include <concepts>

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

// ============================================================ //
//                 C++20 ORM CONCEPTS                           //
// ============================================================ //

/*!
 * \brief Concepts that define the structural contract every SQL entity class must satisfy.
 *
 * These concepts act as the "interface" of the ORM without requiring virtual
 * inheritance.  Any class satisfying IsSqlTable can be used with all generic
 * ORM machinery (CommonTableFunctions, DbJoin, DbTableProjection, …).
 *
 * Required by IsSqlTable:
 *   - static constexpr tableName()  → something convertible to std::string_view
 *   - enum class Parameter          → the strongly-typed column identifier enum
 *
 * Required by IsTableColumn<TableT, Col>:
 *   - IsSqlTable<TableT>            → TableT satisfies the entity contract
 *   - decltype(Col) == TableT::Parameter  → Col is a valid column of TableT
 *
 * Example entity satisfying IsSqlTable:
 * \code
 * class ProductEntity {
 * public:
 *     enum class Parameter { Id = 0, Name, Price };
 *     static constexpr auto tableName() noexcept { return std::to_array("products"); }
 *     // + parameterToStr<Par>(), parameter<Par>(), tableColSequence(), …
 * };
 * static_assert(DbGenericConceptsNs::IsSqlTable<ProductEntity>);
 * \endcode
 */
namespace DbGenericConceptsNs {

    // IsStringViewCompatible — accepts both direct std::string_view convertibles
    // and std::array<char, N> (returned by std::to_array literal arrays) which
    // cannot implicitly convert to std::string_view but can construct one via
    // data() + size().
    template <typename T>
    concept IsStringViewCompatible =
        std::convertible_to<T, std::string_view>
        || requires(T t) { std::string_view{t.data(), t.size()}; };

    // IsSqlTable — structural concept for entity classes.
    // Requires:
    //   1. tableName() returning something string-view-compatible.
    //   2. A nested enum class named Parameter (scoped enum enforced by
    //      StdConceptNs_::IsScopedEnum to prevent accidental use of plain enums).
    template <typename T>
    concept IsSqlTable = requires {
        { T::tableName() } -> IsStringViewCompatible;
        requires std::is_enum_v<typename T::Parameter>;
        requires StdConceptNs_::IsScopedEnum<typename T::Parameter>;
    };

    // IsTableColumn<TableT, Col> — verifies that Col is a member of TableT::Parameter.
    // Used to catch typos and wrong-table columns at compile time when building
    // queries: passing ModelSql::Parameter::Id where a UserSql column is expected
    // fails here with a clear error rather than producing silent wrong SQL.
    template <typename TableT, auto Col>
    concept IsTableColumn =
        IsSqlTable<TableT>
        && std::is_same_v<std::remove_cvref_t<decltype(Col)>, typename TableT::Parameter>;

} // namespace DbGenericConceptsNs
