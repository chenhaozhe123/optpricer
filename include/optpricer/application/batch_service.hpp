#pragma once
#include "optpricer/application/pricing_service.hpp"
#include "optpricer/infrastructure/sqlite_repository.hpp"
#include <cstddef>
#include <memory>
#include <string>

namespace optpricer::application {

enum class BatchMode { Price, ImpliedVol };

struct BatchStats {
    std::size_t processed{0};
    std::size_t errors{0};
};

class BatchService {
public:
    BatchService(std::shared_ptr<PricingService> pricing,
                 std::shared_ptr<infrastructure::SqliteRepository> repo);
    BatchStats process_csv(const std::string& path,
                           bool persist,
                           BatchMode mode = BatchMode::Price,
                           std::size_t threads = 0);

private:
    std::shared_ptr<PricingService> pricing_;
    std::shared_ptr<infrastructure::SqliteRepository> repo_;
};

}  // namespace optpricer::application
