// QtTest
#include <QtTest>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>

// std
#include <string_view>

// Units under test
#include "Query/DbJoin.h"
#include "ORM/ExampleProductEntity.h"
#include "ORM/ExampleOrderItemEntity.h"

// ============================================================ //
//   Tests for DbJoin / DbJoinQuery                              //
//                                                              //
//   Two layers are exercised:                                  //
//     1. compile-time column index computation (static_assert) //
//     2. the generated SQL string, verified by preparing the   //
//        query against an in-memory SQLite database and        //
//        reading back query.lastQuery().                       //
// ============================================================ //

class TestDbJoin : public QObject {
    Q_OBJECT

    using PE   = ProductEntity;     using PE_P  = PE::Parameter;
    using OIE  = OrderItemEntity;   using OIE_P = OIE::Parameter;

    // Projections reused across tests
    using ProductProj   = DbTableProjection<PE,  PE_P::Id, PE_P::Name>;
    using OrderItemProj = DbTableProjection<OIE, OIE_P::Quantity>;
    using Query         = DbJoinQuery<ProductProj,
                              JoinEntry<DbSql::JoinType::Inner, OrderItemProj>>;

private slots:

    // An in-memory DB must exist so QSqlQuery::prepare() succeeds and
    // lastQuery() returns the generated SQL string.
    void initTestCase() {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
        db.setDatabaseName(":memory:");
        QVERIFY2(db.open(), "Could not open in-memory SQLite database");
    }

    void cleanupTestCase() {
        QSqlDatabase::database().close();
        QSqlDatabase::removeDatabase(QSqlDatabase::defaultConnection);
    }

    // ── columnIndex is computed entirely at compile time ──────
    void compileTimeColumnIndices() {
        // ProductProj contributes 2 columns (indices 0,1);
        // OrderItemProj's single column follows at index 2.
        static_assert(Query::columnIndex<PE,  PE_P::Id>()      == 0);
        static_assert(Query::columnIndex<PE,  PE_P::Name>()    == 1);
        static_assert(Query::columnIndex<OIE, OIE_P::Quantity>() == 2);
        QVERIFY(true);
    }

    // ── indexOf within a single projection ────────────────────
    void projectionIndexOf() {
        static_assert(ProductProj::indexOf<PE_P::Id>()   == 0);
        static_assert(ProductProj::indexOf<PE_P::Name>() == 1);
        QVERIFY(true);
    }

    // ── qualifiedColumn builds "alias.column" ─────────────────
    void qualifiedColumnFormatting() {

        QCOMPARE((DbJoinNs::qualifiedColumn<PE, PE_P::Id>(QString("t1"))),
                 QStringLiteral("t1.id"));
        constexpr std::size_t Table2Ix = 1;
        QCOMPARE((DbJoinNs::qualifiedColumn<OIE, OIE_P::Quantity, Table2Ix>()),
                 QStringLiteral("t2.quantity"));
    }

    // ── tableAlias is computed at compile time (consteval) ────
    // Regression guard for the consteval refactor: the alias is built from the
    // template index via the toolkit's to_array_from_int + join, with no runtime
    // QString. The multi-digit case (t10) also exercises the int→array conversion.
    void tableAliasComputedAtCompileTime() {
        static_assert(ConstexprHelperNs::stringViewFromConstexpr(DbJoinNs::tableAlias<0>())
                          == std::string_view{"t1"});
        static_assert(ConstexprHelperNs::stringViewFromConstexpr(DbJoinNs::tableAlias<1>())
                          == std::string_view{"t2"});
        static_assert(ConstexprHelperNs::stringViewFromConstexpr(DbJoinNs::tableAlias<9>())
                          == std::string_view{"t10"});
        QVERIFY(true);
    }

    // ── Generated SQL of a two-table INNER JOIN ───────────────
    void generatedJoinSql() {
        auto join = DbJoin<DbSql::JoinType::Inner>::make<
            0, 1,
            PE_P::Id, PE, OIE_P::ProductId, OIE>();

        auto where = DbCondition::basicCondition(
            DbJoinNs::qualifiedColumn<OIE, OIE_P::OrderId, 1>(),
            DbSql::CompareOperation::Equal, 42);

        QSqlQuery q = Query::make(join).withWhere(where).build();
        const QString sql = q.lastQuery();

        // Verify the salient structural pieces of the generated query.
        QVERIFY2(sql.contains("SELECT t1.id, t1.name, t2.quantity"),
                 qPrintable("Unexpected SELECT clause: " + sql));
        QVERIFY2(sql.contains("FROM products t1"),
                 qPrintable("Unexpected FROM clause: " + sql));
        QVERIFY2(sql.contains("INNER JOIN order_items t2 ON t1.id = t2.product_id"),
                 qPrintable("Unexpected JOIN clause: " + sql));
        QVERIFY2(sql.contains("WHERE t2.order_id = ?"),
                 qPrintable("Unexpected WHERE clause: " + sql));
    }

    // ── A CROSS JOIN renders the CROSS keyword (regression) ───
    void crossJoinKeyword() {
        using CrossQuery = DbJoinQuery<ProductProj,
            JoinEntry<DbSql::JoinType::Cross, OrderItemProj>>;

        auto join = DbJoin<DbSql::JoinType::Cross>::make<
            0, 1,
            PE_P::Id, PE, OIE_P::ProductId, OIE>();

        QSqlQuery q = CrossQuery::make(join).build();
        QVERIFY2(q.lastQuery().contains("CROSS JOIN order_items t2"),
                 qPrintable("CROSS JOIN not rendered: " + q.lastQuery()));
    }

    // ── End-to-end: create tables, insert, run the real join ──
    void endToEndExecution() {
        QSqlQuery ddl;
        QVERIFY(ddl.exec("CREATE TABLE products ("
                         "id INTEGER PRIMARY KEY, name TEXT, category TEXT, "
                         "price_euro_cent INTEGER, description TEXT, stock_quantity INTEGER)"));
        QVERIFY(ddl.exec("CREATE TABLE order_items ("
                         "id INTEGER PRIMARY KEY, order_id INTEGER, "
                         "product_id INTEGER, quantity INTEGER)"));

        QVERIFY(ddl.exec("INSERT INTO products (id, name) VALUES (100, 'Mouse')"));
        QVERIFY(ddl.exec("INSERT INTO order_items (id, order_id, product_id, quantity) "
                         "VALUES (1, 42, 100, 3)"));

        auto join = DbJoin<DbSql::JoinType::Inner>::make<
            0, 1, PE_P::Id, PE, OIE_P::ProductId, OIE>();
        auto where = DbCondition::basicCondition(
            DbJoinNs::qualifiedColumn<OIE, OIE_P::OrderId, 1>(),
            DbSql::CompareOperation::Equal, 42);

        QSqlQuery q = Query::make(join).withWhere(where).build();
        QVERIFY2(q.exec(), qPrintable(q.lastError().text()));
        QVERIFY(q.next());

        QCOMPARE(q.value(Query::columnIndex<PE,  PE_P::Id>()).toInt(),       100);
        QCOMPARE(q.value(Query::columnIndex<PE,  PE_P::Name>()).toString(),  QString("Mouse"));
        QCOMPARE(q.value(Query::columnIndex<OIE, OIE_P::Quantity>()).toInt(), 3);
    }
};

QTEST_GUILESS_MAIN(TestDbJoin)
#include "tst_dbjoin.moc"
