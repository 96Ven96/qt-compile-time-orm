# Type-Safe C++ ORM Layer — Portfolio Extract

A compile-time, header-only database abstraction layer written in **C++20** with **Qt/SQLite**.  
Extracted and anonymised from a production project to demonstrate software engineering and architecture skills.

---

## What this is

A lightweight ORM framework designed around one core principle:  
**every SQL operation that can be verified at compile time, is.**

No code generation. No macros. No reflection. Only templates, concepts, and `constexpr`.

---

## Skills demonstrated

| Area | Evidence in this code |
|---|---|
| **C++20 Concepts** | `IsSqlTable`, `IsTableColumn`, `IsDbJoin`, `AllJoinEntries` — structural contracts enforced at instantiation |
| **Template metaprogramming** | Variadic packs, fold expressions, `if constexpr`, index sequences, pointer-to-member dispatch |
| **`constexpr` / `consteval`** | Column index computation, string joining, sequence validation — zero runtime cost |
| **Operator overloading** | `DbCondition::operator&&`, `operator||`, `operator!` — fluent Boolean algebra on SQL conditions |
| **Policy-based design** | `EntryScheme<T, DefaultValue>`, `InsertScheme<T>` — behaviour selected via template parameters |
| **RAII & value semantics** | `VarChar<N>`, `LongText` — strongly typed wrappers that prevent silent truncation and implicit conversion |
| **Separation of concerns** | Core types / Query builder / ORM functions are independent layers with unidirectional dependencies |
| **Generic programming** | `CommonTableFunctions` works on any entity that satisfies `IsSqlTable` without any base class |
| **Qt integration** | `QSqlQuery`, `QVariant`, `QString`, `Q_DECLARE_FLAGS` — idiomatic Qt patterns throughout |

---

## Architecture

```
portfolio_orm/
│
├── Support/
│   └── DbUtils.h             # appendWithSpaces<SP>(), runInTransaction(), type compat assert
│                             #   (template-metaprogramming utilities come from the external
│                             #    TemplateHelper toolkit — see CMake dependency below)
│
├── Core/
│   ├── DbSql.h               # Enum system: Qualifier, Operation, JoinType, KeyWord
│   │                         #   + bidirectional convert<From,To>() + toString<T>()
│   ├── DbType.h              # C++ → SQL type mapping: VarChar<N>, LongText, DbType,
│   │                         #   DbTypeUtility traits (is_var_char_v, is_db_string_type_v)
│   ├── DbCondition.h         # Fluent WHERE builder: &&, ||, !, factory functions
│   ├── DbEntry.h             # Schema DDL: EntryScheme, PrimaryKeyScheme, InsertScheme
│   └── DbGenericConcepts.h   # IsSqlTable, IsTableColumn concepts
│
├── Query/
│   ├── DbJoin.h              # Type-safe multi-table JOIN:
│   │                         #   DbTableProjection, DbJoin, JoinEntry, DbJoinQuery
│   │                         #   → compile-time column index computation
│   └── DbInsert.h           # INSERT builder: columns/placeholders from asInsertTuple,
│                             #   compile-time fallback to "DEFAULT VALUES" for PK-only tables
│
├── ORM/
│   ├── CommonTableFunctions.h  # Generic CRUD helpers: getPar, setPar, dbKeyGetValTuple,
│   │                           #   checkForNotRedundantRowsForInsert, insertElemetsQuery
│   ├── ExampleProductEntity.h   # Concrete entity showing the full pattern (domain-neutral)
│   ├── ExampleOrderItemEntity.h # Second entity, used to demonstrate/test JOINs
│   └── ExampleTagEntity.h       # PK-only entity (no asInsertTuple) → exercises DEFAULT VALUES
│
└── Reactive/
    └── ReactiveDrainCache.h   # Generic reactive cache in front of a data source ("drain"):
                               #   RequiredList / CachedByKey / CachedMultiKey + Qt signal emission
                               #   → signal-signature introspection, composition over inheritance
```

**Dependency direction:** `ORM → Core → Support` (never the reverse).  
`Query/DbJoin.h` depends on `Core/` and `Support/` only.
`Reactive/ReactiveDrainCache.h` is standalone — it depends only on the external toolkit
(`FunctionTraitsNs`, `QtConceptNs_`, `QtSupportHelperNs`), not on the ORM layers, and can be
reused in front of any data source, not just this ORM.

**External dependency:** the template-metaprogramming utilities live in a separate,
published toolkit — [cpp-template-toolkit](https://github.com/96Ven96/cpp-template-toolkit)
(CMake target `TemplateHelper::Qt`) — rather than being vendored here. The top-level
CMake resolves it automatically: it reuses a parent project's copy if one exists, then a
local checkout (`-DTEMPLATEHELPER_DIR=…`), otherwise it fetches it via `FetchContent`.

---

## The entity pattern

Every entity class follows the same structural contract (`IsSqlTable`):

```cpp
class ProductEntity {
public:
    enum class Parameter { Id = 0, Name, Category, PriceEuroCent, Description, StockQuantity };

    static constexpr auto tableName() noexcept { return std::to_array("products"); }
    static constexpr Parameter g_PrimaryKey = Parameter::Id;

    // Canonical column order (validated at compile time)
    static constexpr auto tableColSequence() noexcept {
        constexpr auto seq = std::array{ Parameter::Id, Parameter::Name, /* … */ };
        static_assert(CommonTableFunctions::is_valid_col_sequence(seq));
        return seq;
    }

    // Column name at compile time (returns std::array<char,N> — zero allocation)
    template <Parameter Par>
    static constexpr auto parameterToStr() noexcept {
        if constexpr (Par == Parameter::Id)   return std::to_array("id");
        else if constexpr (Par == Parameter::Name) return std::to_array("name");
        // …
    }

    // Pointer-to-member dispatch (resolved by the compiler, not at runtime)
    template <Parameter Par>
    static constexpr auto parameter() noexcept {
        if constexpr (Par == Parameter::Id)   return &ProductEntity::id;
        else if constexpr (Par == Parameter::Name) return &ProductEntity::name;
        // …
    }

    // Data members
    std::optional<int> id;
    VarChar<255>       name;
    // …
};

static_assert(DbGenericConceptsNs::IsSqlTable<ProductEntity>); // verified at compile time
```

Adding a new entity class requires **zero changes** to any shared ORM code.

---

## Why it matters: before / after

The two example entities above (`ProductEntity`, `OrderItemEntity`) are deliberately
"dumb" — a product catalogue, nothing domain-specific. That's the point: the same
three snippets below work for *any* pair of entities that satisfy `IsSqlTable`,
and each one removes a class of bug that is otherwise only caught at runtime
(or not at all).

**1 — SELECT / WHERE: no string concatenation, no magic-number column indices**

```cpp
// ❌ Without the ORM — hand-built SQL, nothing checked until it runs:
QSqlQuery q;
q.prepare("SELECT name, price_euro_cent FROM products "
          "WHERE category = ? AND price_euro_cent < ?");
//                ^^^^^^^^ a typo here compiles fine and fails silently at runtime
q.addBindValue("electronics");
q.addBindValue(5000);
q.exec();
int price = q.value(1).toInt();
//                  ^ magic number — breaks the moment the SELECT list changes order

// ✅ With the ORM — column names come from the enum, indices from the compiler:
using PE = ProductEntity; using PE_P = PE::Parameter; using Cmp = DbSql::CompareOperation;

auto where = DbCondition::basicCondition(PE::parameterToStr<PE_P::Category>(),      Cmp::Equal,   QString("electronics"))
          && DbCondition::basicCondition(PE::parameterToStr<PE_P::PriceEuroCent>(), Cmp::Lesser,  5000);

auto query = Query::make(...).withWhere(where).build();
int  price = query.value(Query::columnIndex<PE, PE_P::PriceEuroCent>()).toInt();
//                       ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^ computed at compile time —
//                       passing PE_P::Category here, or a column from the wrong table, won't compile
```

**2 — INSERT: the column list and the placeholder list can never drift apart**

```cpp
// ❌ Without the ORM — two lists maintained by hand, in two different places:
q.prepare("INSERT INTO products (name, category, price_euro_cent, description) "
          "VALUES (?, ?, ?, ?, ?)");      // five placeholders, four columns — compiles, crashes at exec()
q.addBindValue(name);
q.addBindValue(category);
q.addBindValue(priceCent);
// forgot to bind `description` — silently bound as an empty value

// ✅ With the ORM — one source of truth (asInsertTuple), columns and placeholders
//    are generated together and can never go out of sync:
ProductEntity p;
p.name = NameType("Wireless Mouse");
p.category = CategoryType("electronics");
p.priceEuroCent = 1999;
p.description = LongText("2.4 GHz, 3 buttons");

auto insert = DbInsert::make<PE>(p);   // INSERT INTO products (name, category, price_euro_cent, description) VALUES (?, ?, ?, ?)
insert.exec();
```

**3 — JOIN: a column from the wrong table is a compile error, not an empty `QVariant`**

```cpp
// ❌ Without the ORM — the compiler has no idea which table "name" or index 1 belong to:
QSqlQuery r;
r.exec("SELECT t1.name, t2.quantity FROM products t1 "
       "INNER JOIN order_items t2 ON t1.id = t2.product_id");
QString name = r.value(0).toString();
int     qty  = r.value(2).toInt();
//                      ^ wrong index (only 2 columns selected) — returns an invalid QVariant, no warning

// ✅ With the ORM — DbTableProjection<Entity, Columns...> ties each column to its
//    table at the type level; columnIndex<Entity, Column>() is computed at compile time:
using ProductProj   = DbTableProjection<PE,  PE_P::Name>;
using OrderItemProj = DbTableProjection<OIE, OIE_P::Quantity>;
using Query = DbJoinQuery<ProductProj, JoinEntry<DbSql::JoinType::Inner, OrderItemProj>>;

QSqlQuery result = Query::make(join).build();
QString name = result.value(Query::columnIndex<PE,  PE_P::Name>()).toString();
int     qty  = result.value(Query::columnIndex<OIE, OIE_P::Quantity>()).toInt();
// Query::columnIndex<PE, OIE_P::Quantity>() — column from the wrong entity — simply doesn't compile
```

In short: the ORM doesn't just make the code shorter — it **moves entire categories
of mistake (typoed column names, mismatched placeholder counts, stale column
indices, cross-table mix-ups) from "discovered in production" to "rejected by the
compiler"**.

---

## Key patterns explained

### 1 — Fluent condition builder (`DbCondition`)

```cpp
using Cmp = DbSql::CompareOperation;

auto where =
    DbCondition::basicCondition("category",      Cmp::Equal,   QString("electronics"))
 && DbCondition::basicCondition("price_euro_cent", Cmp::Lesser, 5000)
 && !DbCondition::nullCondition("deleted_at", /*isNull=*/false);

// Produces: "category = ? AND price_euro_cent < ? AND NOT (deleted_at IS NULL)"
// with a QVariantList{"electronics", 5000} bound separately — SQL-injection safe.
```

`&&` / `||` handle parenthesisation automatically based on the top-level operator
of each sub-expression, so `(a && b) || c` always generates the correct SQL.

---

### 2 — Type-safe JOIN with compile-time column indexing (`DbJoinQuery`)

```cpp
using PE  = ProductEntity;   using PE_P  = PE::Parameter;
using OIE = OrderItemEntity; using OIE_P = OIE::Parameter;

using ProductProj   = DbTableProjection<PE,  PE_P::Name, PE_P::PriceEuroCent>;
using OrderItemProj = DbTableProjection<OIE, OIE_P::Quantity>;

auto join = DbJoin<DbSql::JoinType::Inner>::make<
    0, 1,                                          // alias t1 ON t2
    PE_P::Id, PE, OIE_P::ProductId, OIE>();

using Query = DbJoinQuery<ProductProj,
    JoinEntry<DbSql::JoinType::Inner, OrderItemProj>>;

QSqlQuery result = Query::make(join).withWhere(where).build();

while (result.next()) {
    // Column indices computed at compile time — no magic numbers
    QString name  = result.value(Query::columnIndex<PE,  PE_P::Name>()).toString();
    int     price = result.value(Query::columnIndex<PE,  PE_P::PriceEuroCent>()).toInt();
    int     qty   = result.value(Query::columnIndex<OIE, OIE_P::Quantity>()).toInt();
}
```

Passing a column from the wrong table is a **compile error**, not a runtime crash.

---

### 3 — Generic member access (`CommonTableFunctions`)

```cpp
ProductEntity p;
CommonTableFunctions::setPar<PE::Parameter::Name>(p, QString("Wireless Mouse"));
CommonTableFunctions::setPar<PE::Parameter::StockQuantity>(p, 42);

const auto &name = CommonTableFunctions::getPar<PE::Parameter::Name>(p);
// name is const VarChar<255>& — resolved entirely at compile time
```

No runtime string lookup, no virtual dispatch, no cast.

---

## Building & running the tests

The ORM is header-only; only the test suite needs compiling. Tests use
**QtTest** (ships with Qt — no external dependency) and an in-memory SQLite
database, so they run anywhere Qt is installed.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

On Windows with MSVC + Qt (e.g. via the Qt installer), point CMake at your kit:

```powershell
cmake -S . -B build -G "Ninja" -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2022_64"
cmake --build build
ctest --test-dir build --output-on-failure
```

### Test coverage

| Suite | What it verifies |
|---|---|
| `tst_dbsql` | Keyword strings, enum `convert<>` round-trips, `constexpr` usability |
| `tst_dbtype` | C++ → SQL type names, value escaping (`'d''Angelo'`), hex BLOBs, `VarChar<N>` |
| `tst_dbcondition` | `&&`/`\|\|`/`!` precedence & parenthesisation, range bounds, `IN`, NULL, optional-drop |
| `tst_commontablefunctions` | `is_valid_col_sequence` (compile-time), `getPar`/`setPar`, duplicate detection |
| `tst_dbjoin` | Compile-time column indices, generated JOIN SQL, **end-to-end** execution on SQLite |

The `tst_dbjoin` suite creates real tables in `:memory:`, inserts rows, runs the
generated join, and reads results back by compile-time column index — an honest
end-to-end check, not just string comparison.

---

## Dependencies

| Dependency | Version | Role |
|---|---|---|
| C++ standard | C++20 | Concepts, `consteval`, scoped-enum constraints |
| Qt | 5.15 / 6.x | `QSqlQuery`, `QVariant`, `QString`, `Q_DECLARE_FLAGS` |
| SQLite | via Qt SQL | Database engine |
| [cpp-template-toolkit](https://github.com/96Ven96/cpp-template-toolkit) | `main` | Template-metaprogramming utilities (`TemplateHelper::Qt`); auto-resolved by CMake (parent target → local dir → FetchContent) |
| CMake | ≥ 3.23 | `FILE_SET HEADERS` so the header-only library shows its sources in IDEs |

### Using it as a submodule

`add_subdirectory(portfolio_orm)` then `target_link_libraries(yourTarget PRIVATE portfolio_orm::orm)`.
When consumed this way the unit tests are not built (they default on only when this is the
top-level project), and if your parent project already provides `TemplateHelper::Qt` the
toolkit is reused instead of being fetched again. The ORM headers appear in the IDE under the
`orm` target thanks to the `FILE_SET`.

---

## What is NOT included here

This extract omits the project-specific layers:

- **Individual entity classes** (18+ tables: User, Prediction, Spectrum, …) — all follow the pattern shown in `ExampleProductEntity.h`
- **`DatabaseManager`** — the top-level facade that composes queries and transforms results into domain objects
- **Linker classes** — glue between domain services (AccountManager, MethodImporter) and the database layer
- **`DbFunctions`** — the full lower-level SQL string builder for DELETE/SELECT and the batch UPDATE matrix (the layer below `CommonTableFunctions`). `Query/DbInsert.h` includes a slimmed INSERT generator extracted from it (with the compile-time DEFAULT VALUES handling for PK-only tables); the rest stays in the original project.
