#pragma once

// std
#include <string_view>

// Qt
#include <QString>
#include <QSqlDatabase>

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>
// Core
#include "../Core/DbType.h"

// ============================================================ //
//               DATABASE UTILITY FUNCTIONS                     //
// ============================================================ //

namespace DbUtilsNs {

    // Controls where spaces are injected when appending tokens to a
    // growing SQL query string. Using a template parameter keeps the
    // decision at compile time with zero overhead.
    enum class SpacePosition { Left, Right, Both, None };

    // appendWithSpaces<SP>(token, dst)
    //   Appends 'token' to 'dst', inserting spaces according to SP.
    //   Accepts std::string_view, std::array<char,N>, or QString so
    //   callers never need to convert before passing.
    template <SpacePosition SP_, typename StrT>
    inline QString &appendWithSpaces(const StrT &str, QString &dst) noexcept
    {
        if constexpr (SP_ == SpacePosition::Left || SP_ == SpacePosition::Both) { dst += QLatin1String(" "); }

        if constexpr (std::is_convertible_v<StrT, std::string_view>) {
            dst += QLatin1String(str.data(), static_cast<qsizetype>(str.size()));
        } else if constexpr (FunctionTraitsNs::is_std_array_char_v<StrT>) {
            dst += QLatin1String(str.data(), static_cast<qsizetype>(str.size() - 1));
        } else if constexpr (std::is_same_v<std::decay_t<StrT>, QString>) {
            dst += str;
        } else {
            static_assert(sizeof(StrT) == 0,
                "appendWithSpaces: unsupported string type — add an explicit branch.");
        }

        if constexpr (SP_ == SpacePosition::Right || SP_ == SpacePosition::Both) { dst += QLatin1String(" "); }

        return dst;
    }

    // assertCompatibleWithCol<ColType, InputType>()
    //   Compile-time assertion that InputType is assignment-compatible
    //   with ColType, taking into account optionals, enums, and custom
    //   string wrappers (VarChar / LongText).
    //   Triggered at the point of use so errors appear where the
    //   incompatibility is introduced, not inside the ORM internals.
    template <typename ColType, typename InputT>
    static consteval void assertCompatibleWithCol() noexcept
    {
        namespace TDT = FunctionTraitsNs;
        using InnerCol   = TDT::optional_value_t<ColType>;
        using InnerInput = TDT::optional_value_t<InputT>;

        if constexpr (std::is_enum_v<InnerInput> && std::is_enum_v<InnerCol>) {
            static_assert(std::is_same_v<InnerInput, InnerCol>, "Enum type mismatch");
        } else if constexpr (std::is_enum_v<InnerInput>) {
            static_assert(std::is_convertible_v<InnerCol, std::underlying_type_t<InnerInput>>,
                          "Column type not convertible to enum underlying type");
        } else if constexpr (std::is_enum_v<InnerCol>) {
            static_assert(std::is_convertible_v<std::underlying_type_t<InnerCol>, InnerInput>,
                          "Enum underlying type not convertible to requested type");
        } else if constexpr (DbTypeUtility::is_db_string_type_v<InnerCol>) {
            static_assert(std::is_same_v<InnerInput, QString>,
                          "DB string types (VarChar/LongText) map to QString only");
        } else {
            static_assert(std::is_convertible_v<InnerInput, InnerCol>, "Incompatible types");
        }
    }

    // runInTransaction(callable)
    //   RAII-style transaction wrapper: commits on success, rolls back on failure.
    //   callable must be invocable with no arguments and return bool.
    template <typename Callable>
        requires (std::is_invocable_r_v<bool, std::remove_cvref_t<Callable>>)
    [[nodiscard]] bool runInTransaction(Callable &&operation) noexcept
    {
        QSqlDatabase db = QSqlDatabase::database();
        if (!db.transaction()) {
            qCritical() << "Failed to start transaction";
            return false;
        }
        bool success = std::invoke(std::forward<Callable>(operation));
        if (success) {
            if (!db.commit()) {
                qCritical() << "Failed to commit transaction";
                db.rollback();
                return false;
            }
        } else {
            db.rollback();
        }
        return success;
    }

} // namespace DbUtilsNs
