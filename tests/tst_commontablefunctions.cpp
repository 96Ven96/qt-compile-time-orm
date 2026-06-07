// QtTest
#include <QtTest>

// Units under test
#include "ORM/CommonTableFunctions.h"
#include "ORM/ExampleProductEntity.h"

// ============================================================ //
//   Tests for CommonTableFunctions + the entity contract       //
// ============================================================ //

class TestCommonTableFunctions : public QObject {
    Q_OBJECT

    using PE  = ProductEntity;
    using P   = ProductEntity::Parameter;

private slots:

    // ── is_valid_col_sequence: compile-time invariants ────────
    void columnSequenceValidation() {
        namespace C = CommonTableFunctions;
        enum class E { A = 0, B = 1, C = 2 };

        // Valid: 0-based, sorted, contiguous
        static_assert(C::is_valid_col_sequence(std::array{E::A, E::B, E::C}));
        // Invalid: does not start at 0
        static_assert(!C::is_valid_col_sequence(std::array{E::B, E::C}));
        // Invalid: gap (not contiguous)
        static_assert(!C::is_valid_col_sequence(std::array{E::A, E::C}));
        // Invalid: not sorted
        static_assert(!C::is_valid_col_sequence(std::array{E::B, E::A}));

        QVERIFY(true); // all checks above are compile-time
    }

    // ── getPar: read a member via Parameter enum ──────────────
    void getParReadsMember() {
        PE p;
        p.stockQuantity = 7;
        p.name = PE::NameType{QString("Mouse")};

        QCOMPARE(CommonTableFunctions::getPar<P::StockQuantity>(p), 7);
        QCOMPARE(CommonTableFunctions::getPar<P::Name>(p).cText(), QString("Mouse"));
    }

    // ── setPar: write a member with automatic coercion ────────
    void setParWritesMember() {
        PE p;
        // plain int field
        CommonTableFunctions::setPar<P::StockQuantity>(p, 42);
        QCOMPARE(p.stockQuantity, 42);

        // VarChar field constructed from QString
        CommonTableFunctions::setPar<P::Name>(p, QString("Keyboard"));
        QCOMPARE(p.name.cText(), QString("Keyboard"));

        // optional<int> field
        CommonTableFunctions::setPar<P::PriceEuroCent>(p, 1999);
        QVERIFY(p.priceEuroCent.has_value());
        QCOMPARE(p.priceEuroCent.value(), 1999);
    }

    // ── getPar works through a pointer transparently ──────────
    void getParThroughPointer() {
        PE p;
        p.stockQuantity = 5;
        PE *ptr = &p;
        QCOMPARE(CommonTableFunctions::getPar<P::StockQuantity>(ptr), 5);
    }

    // ── duplicate detection on identifier columns ─────────────
    void duplicateDetection() {
        PE a; a.id = 1; a.name = PE::NameType{QString("X")};
        PE b; b.id = 2; b.name = PE::NameType{QString("Y")};
        PE c; c.id = 3; c.name = PE::NameType{QString("X")}; // same name as a

        // a, b differ on the Name identifier column → no redundancy
        QVERIFY(CommonTableFunctions::checkForNotRedundantRowsForInsert(QList<PE>{a, b}));
        // a, c share the Name identifier column → redundancy detected
        QVERIFY(!CommonTableFunctions::checkForNotRedundantRowsForInsert(QList<PE>{a, c}));
    }

    // ── the entity satisfies the structural concept ───────────
    void entitySatisfiesConcept() {
        static_assert(DbGenericConceptsNs::IsSqlTable<ProductEntity>);
        static_assert(DbGenericConceptsNs::IsTableColumn<ProductEntity, P::Name>);
        QVERIFY(true);
    }
};

QTEST_APPLESS_MAIN(TestCommonTableFunctions)
#include "tst_commontablefunctions.moc"
