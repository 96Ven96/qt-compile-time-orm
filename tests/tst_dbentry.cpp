// QtTest
#include <QtTest>

// std
#include <optional>

// Units under test
#include "Core/DbEntry.h"
#include "Core/DbType.h"
#include "Core/DbSql.h"
#include "Core/DbCondition.h"

// ============================================================ //
//   Tests for DbEntry — schema (DDL) and INSERT descriptors     //
//                                                               //
//   This is the other half of "query generation": the SQL       //
//   produced for CREATE TABLE columns (EntryScheme /             //
//   PrimaryKeyScheme::asQueryString) and the values carried      //
//   into INSERT statements (InsertScheme).                       //
// ============================================================ //

class TestDbEntry : public QObject {
    Q_OBJECT

private slots:

    // ── A plain column: "name TYPE" ───────────────────────────
    void plainColumn() {
        DbEntry::EntryScheme<int> e{QString("age")};
        QCOMPARE(e.asQueryString(), QString("age INTEGER"));
    }

    // ── NOT NULL qualifier ────────────────────────────────────
    void notNullQualifier() {
        DbEntry::EntryScheme<int> e{QString("age"), DbSql::Qualifier::NotNull};
        QCOMPARE(e.asQueryString(), QString("age INTEGER NOT NULL"));
    }

    // ── Combined qualifiers, emitted in bit order (NOT NULL, then UNIQUE) ──
    void combinedQualifiers() {
        DbEntry::EntryScheme<VarChar<64>> e{
            QString("name"), DbSql::Qualifier::NotNull | DbSql::Qualifier::Unique};
        QCOMPARE(e.asQueryString(), QString("name VARCHAR(64) NOT NULL UNIQUE"));
    }

    // ── DEFAULT <value> (value rendered via DbType::toDbValue) ─
    void defaultValue() {
        DbEntry::EntryScheme<int, 42> e{QString("score"), DbSql::Qualifier::NotNull};
        QCOMPARE(e.asQueryString(), QString("score INTEGER NOT NULL DEFAULT 42"));
    }

    // ── DEFAULT NULL (the NullAsDefault sentinel) ─────────────
    void defaultNull() {
        DbEntry::EntryScheme<int, DbEntry::NullAsDefault> e{QString("note")};
        QCOMPARE(e.asQueryString(), QString("note INTEGER DEFAULT NULL"));
    }

    // ── CHECK constraint from a DbCondition, with the value inlined ──
    void checkConstraint() {
        auto positive = DbCondition::basicCondition(
            QString("age"), DbSql::CompareOperation::Greater, 0);
        DbEntry::EntryScheme<int> e{QString("age"), DbSql::Qualifier::None, positive};
        QCOMPARE(e.asQueryString(), QString("age INTEGER CHECK(age > 0)"));
    }

    // ── Primary key, with and without AUTOINCREMENT ───────────
    void primaryKey() {
        DbEntry::PrimaryKeyScheme<int> pk{QString("id")};            // autoIncrement = true (default)
        QCOMPARE(pk.asQueryString(), QString("id INTEGER PRIMARY KEY AUTOINCREMENT"));

        DbEntry::PrimaryKeyScheme<int> pkNoAuto{QString("id"), false};
        QCOMPARE(pkNoAuto.asQueryString(), QString("id INTEGER PRIMARY KEY"));
    }

    // ── InsertScheme: value present ───────────────────────────
    void insertWithValue() {
        DbEntry::InsertScheme<int> ins{QString("score"), 42};
        QCOMPARE(ins.name(), QString("score"));
        QVERIFY(ins.hasValue());
        QCOMPARE(ins.value(), 42);
    }

    // ── InsertScheme: value absent → the NoValueOption applies ─
    void insertWithoutValue() {
        DbEntry::InsertScheme<int> ins{
            QString("score"), std::optional<int>{}, DbSql::NoValueOption::Null};
        QVERIFY(!ins.hasValue());
        QCOMPARE(static_cast<int>(ins.noValueOption()),
                 static_cast<int>(DbSql::NoValueOption::Null));
    }

    // ── InsertScheme<VarChar>: value() yields the inner QString ──
    void insertVarCharValue() {
        DbEntry::InsertScheme<VarChar<32>> ins{QString("name"), VarChar<32>{QString("Mouse")}};
        QVERIFY(ins.hasValue());
        QCOMPARE(ins.value(), QString("Mouse"));
    }

    // ── InsertScheme<enum>: value() yields the underlying integer ──
    void insertEnumValue() {
        enum class Color : int { Red = 0, Green = 5, Blue = 9 };
        DbEntry::InsertScheme<Color> ins{QString("color"), Color::Green};
        QVERIFY(ins.hasValue());
        QCOMPARE(ins.value(), 5);
    }
};

QTEST_APPLESS_MAIN(TestDbEntry)
#include "tst_dbentry.moc"
