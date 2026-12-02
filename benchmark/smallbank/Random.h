//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "common/Random.h"

namespace aria {
namespace smallbank {
class Random : public aria::Random {
public:
  using aria::Random::Random;
};
} // namespace smallbank
} // namespace aria
