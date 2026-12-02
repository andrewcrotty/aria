//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "benchmark/smallbank/Schema.h"

namespace aria {
namespace smallbank {
// A transaction touches at most two customers.
struct Storage {
  accounts::key accounts_keys[2];
  accounts::value accounts_values[2];

  savings::key savings_keys[2];
  savings::value savings_values[2];

  checking::key checking_keys[2];
  checking::value checking_values[2];
};
} // namespace smallbank
} // namespace aria
