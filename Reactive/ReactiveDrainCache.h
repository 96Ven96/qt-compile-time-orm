#pragma once

// std
#include <concepts>
#include <optional>
#include <tuple>
#include <type_traits>
#include <utility>

// Qt
#include <QHash>
#include <QObject>   // emit, Q_ASSERT, Q_UNUSED and the signal machinery

// External dependency: TemplateHelper (cpp-template-toolkit)
#include <template_defines.h>

/*!
 * \file ReactiveDrainCache.h
 * \brief Generic reactive cache that sits in front of a data source ("drain") and emits Qt signals.
 *
 * The cache is fully decoupled from the data: it is parametrised on (a) the owner QObject and the
 * pointer-to-member Qt signals to emit on change, and (b) the drain class plus a pointer-to-member
 * getter that fetches the value. Introspection traits deduce the key and value types straight from
 * the getter's signature, so a cache instance needs almost no hand-written type information.
 *
 * Three strategies share the same building blocks (SignalEmitter + ValBase):
 *   - RequiredList   : a single cached collection, refreshed on demand via a "needs sync" flag;
 *   - CachedByKey    : a single value cached for one key at a time (re-fetch when the key changes);
 *   - CachedMultiKey : a map key -> value, each entry fetched and invalidated independently.
 *
 * A signal slot may be NullTpPar (nullptr) to mean "no signal here"; emitIfDefined* then compiles
 * the emission out entirely, so callers pay nothing for signals they don't want.
 *
 * Type introspection (signature of the getter / of the signals) is provided by the external
 * TemplateHelper toolkit: FunctionTraitsNs (CallableFn::*, optional_value_t, is_std_optional_v),
 * QtConceptNs_ (QtSignalLike, IsAContainer) and QtSupportHelperNs (assign_if_diff).
 */
namespace ReactiveDrainCacheNs {

    using NullTpParT = std::nullptr_t;
    constexpr NullTpParT NullTpPar = nullptr; //!< Pass as a signal template argument to disable that emission.

    // ─── Concepts ─────────────────────────────────────────────────────────────
    template <typename ParT>
    concept IsNullTpPar = std::is_same_v<FunctionTraitsNs::remove_cvref_t<ParT>, NullTpParT>;

    template <typename SignalT, typename OwnerT>
    concept IsQtSignalLikeOpt = IsNullTpPar<SignalT> || QtConceptNs_::QtSignalLike<SignalT, OwnerT>;

    // ─── SignalEmitter ─────────────────────────────────────────────────────────
    /*!
     * \brief Single responsibility: emit "about-to-change" / "changed" Qt signals on the owner.
     *
     * Holds no application data and knows nothing about the drain. Each signal slot may be
     * NullTpPar to disable it; emitIfDefined<>() then becomes a no-op at compile time.
     * emitIfDefinedWithKeyOpt<>() additionally inspects the signal's signature to decide whether
     * to pass the key argument or call the parameterless overload.
     */
    template <typename SignalOwner, auto AboutValChangedSignal, auto ValChangedSignal>
    struct SignalEmitter {
        static_assert(!std::is_const_v<SignalOwner>,
                      "SignalOwner must be non-const");
        static_assert(IsQtSignalLikeOpt<decltype(AboutValChangedSignal), SignalOwner>,
                      "AboutValChangedSignal must be a Qt signal of SignalOwner");
        static_assert(IsQtSignalLikeOpt<decltype(ValChangedSignal), SignalOwner>,
                      "ValChangedSignal must be a Qt signal of SignalOwner");

        SignalOwner & owner;

        explicit SignalEmitter(SignalOwner & owner_) : owner{owner_} {}

        template <auto Signal>
        void emitIfDefined() noexcept {
            if constexpr (!IsNullTpPar<decltype(Signal)>) {
                emit (owner.*Signal)();
            }
        }
        template <auto Signal, typename T>
        void emitIfDefined(T && val) noexcept {
            if constexpr (!IsNullTpPar<decltype(Signal)>) {
                emit (owner.*Signal)(std::forward<T>(val));
            } else {
                Q_UNUSED(val);
            }
        }

        template <auto Signal, typename T> requires (IsQtSignalLikeOpt<decltype(Signal), SignalOwner>)
        void emitIfDefinedWithKeyOpt(const T & key) noexcept {
            using SignalT = decltype(Signal);
            if constexpr (!IsNullTpPar<SignalT>) {
                namespace TDT = FunctionTraitsNs;
                using InputTupleT = TDT::CallableFn::input_t<SignalT>;
                constexpr std::size_t FirstIdx = 0;
                using SignalInputT = TDT::CallableFn::tuple_element_safe_t<InputTupleT, FirstIdx>;
                using SignalInputTClean = std::remove_cvref_t<SignalInputT>;

                if constexpr (std::is_same_v<T, SignalInputTClean>) {
                    emit (owner.*Signal)(key);
                } else {
                    emit (owner.*Signal)();
                }
            }
        }

        void emitAboutToChange() noexcept { emitIfDefined<AboutValChangedSignal>(); }
        void emitChanged()       noexcept { emitIfDefined<ValChangedSignal>();      }
    };

    // ─── ValBase ───────────────────────────────────────────────────────────────
    /*!
     * \brief Storage + emitter + drain reference shared by the cache strategies (composition, not inheritance).
     *
     * Deduces the value type from the getter's return (unwrapping the std::optional the getter must
     * return). reset() clears the value and emits change signals only if it was non-empty;
     * fetchFromDrain() invokes the getter on the drain. The getter must be a pointer-to-member of
     * DrainClass returning std::optional<...> — all enforced by static_asserts.
     */
    template <typename SignalOwner, auto AboutValChangedSignal, auto ValChangedSignal,
             typename DrainClass, auto GetValFromDrainFn>
    struct ValBase {
        using GetValFromDrainT   = decltype(GetValFromDrainFn);
        using NoCVRefDrainClassT = std::remove_cvref_t<DrainClass>;
        using ReturnT            = FunctionTraitsNs::CallableFn::member_return_t<GetValFromDrainFn>;
        using ValT               = FunctionTraitsNs::optional_value_t<ReturnT>;
        using Emitter            = SignalEmitter<SignalOwner, AboutValChangedSignal, ValChangedSignal>;
        static constexpr bool IsAContainer = QtConceptNs_::IsAContainer<ValT>;

        static_assert(std::is_member_function_pointer_v<GetValFromDrainT>,
                      "GetValFromDrainFn must be a member function pointer");
        static_assert(std::is_same_v<FunctionTraitsNs::CallableFn::member_class_t<GetValFromDrainFn>,
                                     NoCVRefDrainClassT>,
                      "GetValFromDrainFn must be a member of DrainClass");
        static_assert(FunctionTraitsNs::is_std_optional_v<ReturnT>,
                      "GetValFromDrainFn must return a std::optional");

        Emitter      emitter;
        DrainClass & drain_;
        ValT         values{};

        explicit ValBase(SignalOwner & owner_, DrainClass & drain)
            : emitter{owner_}, drain_{drain} {}

        void reset() noexcept {
            ValT empty{};
            bool alreadyEmpty;
            if constexpr (IsAContainer) {
                alreadyEmpty = values.isEmpty();
            } else {
                alreadyEmpty = values == empty;
            }
            if (alreadyEmpty) { return; }
            emitter.emitAboutToChange();
            values = std::move(empty);
            emitter.emitChanged();
        }

        template <typename... Args>
        [[nodiscard]] auto fetchFromDrain(Args &&... args) noexcept {
            return std::invoke(GetValFromDrainFn, drain_, std::forward<Args>(args)...);
        }
    };

    // ─── RequiredList ──────────────────────────────────────────────────────────
    /*!
     * \brief Caches a single collection, refreshed on demand via a "needs sync" flag.
     *
     * needsSync() reports whether a refresh is due; syncWithDb() fetches from the drain and (if a
     * non-empty result arrives) swaps it in with change signals, then clears the flag. Marking it
     * dirty again (setRequireDbSync(true)) resets the cached data and emits the sync-changed signal.
     */
    template <typename SignalOwner, auto SyncChangedSignal,
             auto AboutValChangedSignal, auto ValChangedSignal,
             typename DrainClass, auto GetValFromDrainFn>
    struct RequiredList {
        using ValBaseT = ValBase<SignalOwner, AboutValChangedSignal, ValChangedSignal,
                                 DrainClass, GetValFromDrainFn>;
        using ValT     = typename ValBaseT::ValT;

        static_assert(IsQtSignalLikeOpt<decltype(SyncChangedSignal), SignalOwner>,
                      "SyncChangedSignal must be a Qt signal of SignalOwner");

        ValBaseT base;
        bool     requireSync = true;

        explicit RequiredList(SignalOwner & owner_, DrainClass & drain_)
            : base{owner_, drain_} {}

        // Convenience accessors
        SignalOwner & owner() noexcept { return base.emitter.owner; }
        const SignalOwner & owner() const noexcept { return base.emitter.owner; }
        ValT & values() noexcept { return base.values; }
        const ValT & values() const noexcept { return base.values; }

        [[nodiscard]] bool needsSync() const noexcept { return requireSync; }
        void setRequireDbSync(bool val) noexcept {
            if (QtSupportHelperNs::assign_if_diff(val, requireSync)) {
                base.emitter.template emitIfDefined<SyncChangedSignal>();
                if (requireSync) { base.reset(); }
            }
        }

        [[nodiscard]] bool syncWithDb() noexcept {
            Q_ASSERT(requireSync);
            auto opt = base.fetchFromDrain();
            if (!opt.has_value()) { return false; }
            if (!opt->isEmpty()) {
                base.emitter.emitAboutToChange();
                base.values = std::move(*opt);
                base.emitter.emitChanged();
            }
            setRequireDbSync(false);
            return true;
        }
    };

    // ─── CachedByKey ───────────────────────────────────────────────────────────
    /*!
     * \brief Caches the value for one key at a time; re-fetches when a different key is requested.
     *
     * The key type is deduced as the getter's first parameter. needsSync(key) is true when no key
     * is cached or the cached key differs; syncWithDb(key) fetches, swaps in with change signals,
     * stores the new key and emits the key-changed signal.
     */
    template <typename SignalOwner, auto SyncKeyChangedSignal,
             auto AboutValChangedSignal, auto ValChangedSignal,
             typename DrainClass, auto GetValFromDrainFn>
    struct CachedByKey {
        using ValBaseT   = ValBase<SignalOwner, AboutValChangedSignal, ValChangedSignal,
                                 DrainClass, GetValFromDrainFn>;
        using InputTuple = FunctionTraitsNs::CallableFn::member_input_t<GetValFromDrainFn>;
        using KeyT       = std::remove_cvref_t<std::tuple_element_t<0, InputTuple>>;

        static_assert(std::is_invocable_v<decltype(GetValFromDrainFn), DrainClass, KeyT>,
                      "Invalid function for getValue");
        static_assert(IsQtSignalLikeOpt<decltype(SyncKeyChangedSignal), SignalOwner>,
                      "SyncKeyChangedSignal must be a Qt signal of SignalOwner");

        ValBaseT           base;
        std::optional<KeyT> cachedKey{};

        explicit CachedByKey(SignalOwner & owner_, DrainClass & drain_)
            : base{owner_, drain_} {}

        // Convenience accessors
        SignalOwner & owner() noexcept { return base.emitter.owner; }
        const SignalOwner & owner() const noexcept { return base.emitter.owner; }
        auto & values() noexcept { return base.values; }
        const auto & values() const noexcept { return base.values; }


        [[nodiscard]] bool needsSync(const KeyT & key) const noexcept {
            return !cachedKey.has_value() || *cachedKey != key;
        }

        [[nodiscard]] bool syncWithDb(const KeyT & key) noexcept {
            Q_ASSERT(needsSync(key));
            auto opt = base.fetchFromDrain(key);
            if (!opt.has_value()) { return false; }
            base.emitter.emitAboutToChange();
            base.values = std::move(*opt);
            base.emitter.emitChanged();
            cachedKey = key;
            base.emitter.template emitIfDefined<SyncKeyChangedSignal>();
            return true;
        }
    };

    // ─── CachedMultiKey ────────────────────────────────────────────────────────
    /*!
     * \brief Independent key -> value map; each entry is fetched, signalled and invalidated on its own.
     *
     * Unlike the other strategies it keeps its own QHash storage (not a single ValBase value), with
     * separate emitters for per-entry changes and for a full reset. syncWithDb(key) inserts a freshly
     * fetched entry; invalidate(key) removes one entry; reset() clears the whole map. Per-entry
     * signals carry the key when the signal's signature accepts it.
     */
    template <typename SignalOwner,
             auto AboutEntryChangedSignal,  // emitted with key — for syncWithDb() about-to-change
             auto EntryChangedSignal,       // emitted with key — for syncWithDb() changed
             auto AboutToResetEntrySignal,  // emitted with key — for invalidate() about-to-reset
             auto EntryResettedSignal,      // emitted with key — for invalidate() reset
             auto AboutResetSignal,         // emitted without args — for reset()
             auto ResetSignal,              // emitted without args — for reset()
             typename DrainClass, auto GetValFromDrainFn>
    struct CachedMultiKey {

        using EntryEmitter = SignalEmitter<SignalOwner, AboutEntryChangedSignal, EntryChangedSignal>;
        using ResetEmitter = SignalEmitter<SignalOwner, AboutResetSignal, ResetSignal>;


        using ReturnT    = FunctionTraitsNs::CallableFn::member_return_t<GetValFromDrainFn>;
        using SingleValT = FunctionTraitsNs::optional_value_t<ReturnT>;
        using InputTuple = FunctionTraitsNs::CallableFn::member_input_t<GetValFromDrainFn>;
        using KeyT       = std::remove_cvref_t<std::tuple_element_t<0, InputTuple>>;
        using MapT       = QHash<KeyT, SingleValT>;
        using GetValFromDrainFnT    = decltype(GetValFromDrainFn);

        static_assert(FunctionTraitsNs::is_std_optional_v<ReturnT>,
                      "GetValFromDrainFn must return a std::optional");
        static_assert(std::is_member_function_pointer_v<GetValFromDrainFnT>,
                      "GetValFromDrainFn must be a member function pointer");

        EntryEmitter entryEmitter;
        ResetEmitter resetEmitter;
        DrainClass & drain_;
        MapT         values{};

        explicit CachedMultiKey(SignalOwner & owner_, DrainClass & drain)
            : entryEmitter{owner_}, resetEmitter{owner_}, drain_{drain} {}

        [[nodiscard]] bool needsSync(const KeyT & key) const noexcept {
            return !values.contains(key);
        }

        [[nodiscard]] bool syncWithDb(const KeyT & key) noexcept {
            Q_ASSERT(needsSync(key));
            auto opt = std::invoke(GetValFromDrainFn, drain_, key);
            if (!opt.has_value()) { return false; }
            entryEmitter.template emitIfDefinedWithKeyOpt<AboutEntryChangedSignal>(key);
            values.insert(key, std::move(*opt));
            entryEmitter.template emitIfDefinedWithKeyOpt<EntryChangedSignal>(key);
            return true;
        }

        void invalidate(const KeyT & key) noexcept {
            if (!values.contains(key)) { return; }
            entryEmitter.template emitIfDefinedWithKeyOpt<AboutToResetEntrySignal>(key);
            values.remove(key);
            entryEmitter.template emitIfDefinedWithKeyOpt<EntryResettedSignal>(key);
        }

        void reset() noexcept {
            if (values.isEmpty()) { return; }
            resetEmitter.emitAboutToChange();
            values.clear();
            resetEmitter.emitChanged();
        }
    };

    // ─── Traits ────────────────────────────────────────────────────────────────
    namespace Traits {
        template <typename T> struct is_required_list : std::false_type {};
        template <typename SO, auto Sc, auto Ab, auto Va, typename D, auto Fn>
        struct is_required_list<RequiredList<SO, Sc, Ab, Va, D, Fn>> : std::true_type {};
        template <typename T> constexpr bool is_required_list_v = is_required_list<T>::value;

        template <typename T> struct is_cached_by_key : std::false_type {};
        template <typename SO, auto Sc, auto Ab, auto Va, typename D, auto Fn>
        struct is_cached_by_key<CachedByKey<SO, Sc, Ab, Va, D, Fn>> : std::true_type {};
        template <typename T> constexpr bool is_cached_by_key_v = is_cached_by_key<T>::value;

        template <typename T> struct is_cached_multi_key : std::false_type {};
        template <typename SO, auto AbE, auto E, auto AbRE, auto RE, auto AbR, auto R, typename D, auto Fn>
        struct is_cached_multi_key<CachedMultiKey<SO, AbE, E, AbRE, RE, AbR, R, D, Fn>> : std::true_type {};
        template <typename T> constexpr bool is_cached_multi_key_v = is_cached_multi_key<T>::value;

        template <typename T> concept IsRequiredList   = is_required_list_v<T>;
        template <typename T> concept IsCachedByKey    = is_cached_by_key_v<T>;
        template <typename T> concept IsCachedMultiKey = is_cached_multi_key_v<T>;
    }

} // namespace ReactiveDrainCacheNs
