// QtTest
#include <QtTest>
#include <QSignalSpy>

// Qt
#include <QObject>
#include <QString>
#include <QList>

// std
#include <optional>
#include <type_traits>

// Unit under test
#include "Reactive/ReactiveDrainCache.h"

// ============================================================ //
//   Tests for ReactiveDrainCache                                //
//                                                               //
//   A fake "drain" (member getters returning std::optional) and //
//   an "owner" QObject with signals exercise the cache: state    //
//   (cached value, needs-sync), return values and — via          //
//   QSignalSpy — the Qt signals the cache emits on change.       //
// ============================================================ //

// A fake data source. Its getters are non-static members returning std::optional,
// exactly the shape the cache requires (the key/value types are deduced from them).
class FakeDrain {
public:
    static constexpr int MissingKey = -1;

    // CachedByKey getter: a single value addressed by an int key.
    std::optional<QString> fetchByKey(int key) {
        ++byKeyCalls;
        if (key == MissingKey) { return std::nullopt; }
        return QString("v%1").arg(key);
    }

    // RequiredList getter: a whole collection (no key).
    std::optional<QList<QString>> fetchAll() {
        ++fetchAllCalls;
        if (returnEmpty) { return QList<QString>{}; }
        return QList<QString>{QStringLiteral("a"), QStringLiteral("b")};
    }

    int  byKeyCalls    = 0;
    int  fetchAllCalls = 0;
    bool returnEmpty   = false;
};

// The owner whose signals the cache emits. All parameterless (the cache calls
// them with no arguments in these strategies).
class Owner : public QObject {
    Q_OBJECT
signals:
    void aboutToChange();
    void changed();
    void syncKeyChanged();
    void syncChanged();
};

namespace RDC = ReactiveDrainCacheNs;

class TestReactiveDrainCache : public QObject {
    Q_OBJECT

    using ByKey = RDC::CachedByKey<Owner, &Owner::syncKeyChanged,
                                   &Owner::aboutToChange, &Owner::changed,
                                   FakeDrain, &FakeDrain::fetchByKey>;

    using List  = RDC::RequiredList<Owner, &Owner::syncChanged,
                                    &Owner::aboutToChange, &Owner::changed,
                                    FakeDrain, &FakeDrain::fetchAll>;

private slots:

    // ── Key/value types are deduced from the getter's signature ──
    void cachedByKeyDeducesTypes() {
        static_assert(std::is_same_v<ByKey::KeyT, int>);
        static_assert(std::is_same_v<typename ByKey::ValBaseT::ValT, QString>);
        QVERIFY(true);
    }

    // ── First sync fetches, caches, and emits the change signals ──
    void cachedByKeyFirstSync() {
        Owner owner; FakeDrain drain;
        ByKey cache{owner, drain};

        QSignalSpy aboutSpy  (&owner, &Owner::aboutToChange);
        QSignalSpy changedSpy(&owner, &Owner::changed);
        QSignalSpy keySpy    (&owner, &Owner::syncKeyChanged);

        QVERIFY(cache.needsSync(1));
        QVERIFY(cache.syncWithDb(1));

        QCOMPARE(cache.values(), QString("v1"));
        QCOMPARE(drain.byKeyCalls, 1);
        QVERIFY(!cache.needsSync(1));   // same key is now cached
        QVERIFY( cache.needsSync(2));   // a different key still needs a sync

        QCOMPARE(aboutSpy.count(),   1);
        QCOMPARE(changedSpy.count(), 1);
        QCOMPARE(keySpy.count(),     1);
    }

    // ── Requesting a different key re-fetches and re-caches ───
    void cachedByKeySwitchKey() {
        Owner owner; FakeDrain drain;
        ByKey cache{owner, drain};

        QVERIFY(cache.syncWithDb(1));
        QVERIFY(cache.syncWithDb(2));   // needsSync(2) held before the call
        QCOMPARE(cache.values(), QString("v2"));
        QCOMPARE(drain.byKeyCalls, 2);
        QVERIFY(cache.needsSync(1));    // 1 is no longer the cached key
    }

    // ── A missing value (drain returns nullopt) leaves state untouched ──
    void cachedByKeyMissingValue() {
        Owner owner; FakeDrain drain;
        ByKey cache{owner, drain};

        QSignalSpy changedSpy(&owner, &Owner::changed);
        QVERIFY(!cache.syncWithDb(FakeDrain::MissingKey));  // nullopt → false
        QVERIFY(cache.values().isEmpty());
        QCOMPARE(changedSpy.count(), 0);                    // nothing changed → no signal
    }

    // ── RequiredList: sync populates the collection and clears the dirty flag ──
    void requiredListSync() {
        Owner owner; FakeDrain drain;
        List cache{owner, drain};

        QSignalSpy syncSpy(&owner, &Owner::syncChanged);

        QVERIFY(cache.needsSync());
        QVERIFY(cache.syncWithDb());
        QCOMPARE(cache.values(), (QList<QString>{QStringLiteral("a"), QStringLiteral("b")}));
        QVERIFY(!cache.needsSync());
        QCOMPARE(syncSpy.count(), 1);   // requireSync went true → false
    }

    // ── RequiredList: marking dirty again resets the cached data ──
    void requiredListResetOnDirty() {
        Owner owner; FakeDrain drain;
        List cache{owner, drain};

        QVERIFY(cache.syncWithDb());
        QVERIFY(!cache.values().isEmpty());

        cache.setRequireDbSync(true);   // false → true → resets the cached collection
        QVERIFY(cache.needsSync());
        QVERIFY(cache.values().isEmpty());
    }

    // ── NullTpPar disables a signal slot: it compiles out, nothing is emitted ──
    void nullSignalsCompileOut() {
        using SilentByKey = RDC::CachedByKey<Owner, RDC::NullTpPar,
                                             RDC::NullTpPar, RDC::NullTpPar,
                                             FakeDrain, &FakeDrain::fetchByKey>;
        Owner owner; FakeDrain drain;
        SilentByKey cache{owner, drain};

        QSignalSpy changedSpy(&owner, &Owner::changed);
        QVERIFY(cache.syncWithDb(1));
        QCOMPARE(cache.values(), QString("v1"));   // caching still works
        QCOMPARE(changedSpy.count(), 0);           // no signal wired → none emitted
    }
};

QTEST_GUILESS_MAIN(TestReactiveDrainCache)
#include "tst_reactivedraincache.moc"
