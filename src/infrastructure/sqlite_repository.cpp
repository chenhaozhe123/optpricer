#include "optpricer/infrastructure/sqlite_repository.hpp"
#include <sqlite3.h>
#include <stdexcept>
#include <string>

namespace optpricer::infrastructure {

struct SqliteRepository::Impl {
    sqlite3* db{nullptr};
    sqlite3_stmt* insert_stmt{nullptr};

    ~Impl() {
        if (insert_stmt) sqlite3_finalize(insert_stmt);
        if (db) sqlite3_close(db);
    }
    static void check(int rc, sqlite3* db) {
        if (rc != SQLITE_OK) {
            const char* msg = db ? sqlite3_errmsg(db) : "unknown";
            throw std::runtime_error(std::string("sqlite: ") + msg);
        }
    }
};

SqliteRepository::SqliteRepository(const std::string& db_path)
    : impl_(std::make_unique<Impl>()) {
    Impl::check(sqlite3_open(db_path.c_str(), &impl_->db), impl_->db);
    Impl::check(sqlite3_exec(impl_->db, "PRAGMA journal_mode=WAL;", nullptr, nullptr, nullptr),
                impl_->db);
    Impl::check(sqlite3_exec(impl_->db, "PRAGMA synchronous=NORMAL;", nullptr, nullptr, nullptr),
                impl_->db);
}

SqliteRepository::~SqliteRepository() = default;

void SqliteRepository::init_schema() {
    const char* sql = R"SQL(
        CREATE TABLE IF NOT EXISTS pricing_results (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            instrument TEXT NOT NULL,
            option_type TEXT NOT NULL,
            spot REAL NOT NULL,
            strike REAL NOT NULL,
            time_to_maturity REAL NOT NULL,
            risk_free_rate REAL NOT NULL,
            volatility REAL NOT NULL,
            price REAL NOT NULL,
            delta REAL NOT NULL,
            gamma REAL NOT NULL,
            vega REAL NOT NULL,
            theta REAL NOT NULL,
            rho REAL NOT NULL,
            created_at TEXT NOT NULL DEFAULT (datetime('now'))
        );
        CREATE INDEX IF NOT EXISTS idx_pricing_instrument_created
            ON pricing_results(instrument, created_at DESC, id DESC);
    )SQL";
    Impl::check(sqlite3_exec(impl_->db, sql, nullptr, nullptr, nullptr), impl_->db);
}

void SqliteRepository::begin() {
    Impl::check(sqlite3_exec(impl_->db, "BEGIN TRANSACTION;", nullptr, nullptr, nullptr),
                impl_->db);
}

void SqliteRepository::commit() {
    Impl::check(sqlite3_exec(impl_->db, "COMMIT;", nullptr, nullptr, nullptr), impl_->db);
}

void SqliteRepository::rollback() {
    sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
}

void SqliteRepository::save_result(const domain::OptionInput& input,
                                   const domain::PricingResult& result) {
    if (!impl_->insert_stmt) {
        const char* sql = R"SQL(
            INSERT INTO pricing_results
                (instrument, option_type, spot, strike, time_to_maturity,
                 risk_free_rate, volatility, price, delta, gamma, vega, theta, rho)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?);
        )SQL";
        Impl::check(sqlite3_prepare_v2(impl_->db, sql, -1, &impl_->insert_stmt, nullptr),
                    impl_->db);
    }
    
    // FIX: Use pointer directly instead of dereferencing it
    sqlite3_stmt* st = impl_->insert_stmt;
    
    sqlite3_reset(st);
    sqlite3_clear_bindings(st);
    const char* type = (input.type == domain::OptionType::Call) ? "C" : "P";
    sqlite3_bind_text(st, 1, input.instrument.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(st, 2, type, -1, SQLITE_STATIC);
    sqlite3_bind_double(st, 3, input.spot);
    sqlite3_bind_double(st, 4, input.strike);
    sqlite3_bind_double(st, 5, input.time_to_maturity);
    sqlite3_bind_double(st, 6, input.risk_free_rate);
    sqlite3_bind_double(st, 7, input.volatility);
    sqlite3_bind_double(st, 8, result.price);
    sqlite3_bind_double(st, 9, result.greeks.delta);
    sqlite3_bind_double(st, 10, result.greeks.gamma);
    sqlite3_bind_double(st, 11, result.greeks.vega);
    sqlite3_bind_double(st, 12, result.greeks.theta);
    sqlite3_bind_double(st, 13, result.greeks.rho);
    
    const int rc = sqlite3_step(st);
    if (rc != SQLITE_DONE) Impl::check(rc, impl_->db);
}

std::vector<domain::PricingResult> SqliteRepository::query_by_instrument(
    const std::string& instrument) const {
    const char* sql = R"SQL(
        SELECT instrument, price, delta, gamma, vega, theta, rho
        FROM pricing_results WHERE instrument = ?
        ORDER BY created_at DESC, id DESC LIMIT 100;
    )SQL";
    sqlite3_stmt* st = nullptr;
    Impl::check(sqlite3_prepare_v2(impl_->db, sql, -1, &st, nullptr), impl_->db);
    sqlite3_bind_text(st, 1, instrument.c_str(), -1, SQLITE_TRANSIENT);

    std::vector<domain::PricingResult> out;
    while (sqlite3_step(st) == SQLITE_ROW) {
        domain::PricingResult r;
        const auto* name = reinterpret_cast<const char*>(sqlite3_column_text(st, 0));
        r.instrument = name ? name : "";
        r.price = sqlite3_column_double(st, 1);
        r.greeks.delta = sqlite3_column_double(st, 2);
        r.greeks.gamma = sqlite3_column_double(st, 3);
        r.greeks.vega = sqlite3_column_double(st, 4);
        r.greeks.theta = sqlite3_column_double(st, 5);
        r.greeks.rho = sqlite3_column_double(st, 6);
        out.push_back(std::move(r));
    }
    sqlite3_finalize(st);
    return out;
}

}  // namespace optpricer::infrastructure
