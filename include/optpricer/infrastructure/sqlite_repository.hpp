#pragma once
#include "optpricer/domain/option_input.hpp"
#include "optpricer/domain/pricing_result.hpp"
#include <memory>
#include <string>
#include <vector>

struct sqlite3;

namespace optpricer::infrastructure {

class SqliteRepository {
public:
    explicit SqliteRepository(const std::string& db_path);
    ~SqliteRepository();

    SqliteRepository(const SqliteRepository&) = delete;
    SqliteRepository& operator=(const SqliteRepository&) = delete;

    void init_schema();
    void begin();
    void commit();
    void rollback();

    void save_result(const domain::OptionInput& input,
                     const domain::PricingResult& result);

    std::vector<domain::PricingResult> query_by_instrument(
        const std::string& instrument) const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace optpricer::infrastructure
