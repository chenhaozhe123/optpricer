# Architecture

This document describes the layering, dependency rules, key design decisions,
and the roadmap for the ticker-plant extension.

---

## 1. Layering

The project follows Clean Architecture with four layers:

| Layer | Directory | Responsibility | Allowed dependencies |
|---|---|---|---|
| Domain | `include/optpricer/domain/`, `src/domain/` | Pure math, `IPricingEngine`, `OptionInput`, `PricingResult` | C++ standard library only |
| Application | `include/optpricer/application/`, `src/application/` | `PricingService`, `BatchService` orchestration | Domain, Infrastructure interfaces |
| Infrastructure | `include/optpricer/infrastructure/`, `src/infrastructure/` | CSV parser, SQLite repository | Domain, system libs (`sqlite3`) |
| CLI | `src/main.cpp` | CLI11 wiring, stdout/stderr routing | Application, Infrastructure |

### Dependency rule

Dependencies point inward only:

```text
CLI  ──►  Application  ──►  Domain
                │
                ▼
         Infrastructure
