//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "benchmark/smallbank/Context.h"
#include "benchmark/smallbank/Random.h"
#include "common/Zipf.h"

#include <numeric>

namespace aria {
namespace smallbank {

// Draws a transaction type with the weights of context.mix.
inline SmallBankTransactionType next_transaction_type(const Context &context,
                                                      Random &random) {
  int total = std::accumulate(context.mix.begin(), context.mix.end(), 0);
  int x = random.uniform_dist(1, total);
  for (auto i = 0u; i < context.mix.size(); i++) {
    if (x <= context.mix[i]) {
      return static_cast<SmallBankTransactionType>(i);
    }
    x -= context.mix[i];
  }
  CHECK(false);
  return SmallBankTransactionType::NFIELDS;
}

// The customers a transaction touches: CUST_ID[0], and, for Amalgamate and
// SendPayment, a different CUST_ID[1]. Customers are named by id: looking them
// up by name would make the read/write sets depend on the data, which the
// deterministic protocols (Calvin, Bohm, Pwv) cannot handle.
struct SmallBankQuery {
  int32_t CUST_ID[2];
};

class makeSmallBankQuery {
private:
  // a customer of the partition, as a partition-local id
  std::size_t local_customer(const Context &context, Random &random) const {
    if (context.hotAccounts > 0) {
      if (static_cast<int>(random.uniform_dist(1, 100)) <=
          context.hotProbability) {
        return random.uniform_dist(0, context.hotAccounts - 1);
      }
      return random.uniform_dist(context.hotAccounts,
                                 context.accountsPerPartition - 1);
    }
    if (context.isUniform) {
      return random.uniform_dist(0, context.accountsPerPartition - 1);
    }
    return Zipf::globalZipf().value(random.next_double());
  }

public:
  SmallBankQuery operator()(const Context &context, uint32_t partitionID,
                            Random &random, std::size_t customers) const {
    DCHECK(customers == 1 || customers == 2);

    SmallBankQuery query;
    query.CUST_ID[0] =
        context.getGlobalCustID(local_customer(context, random), partitionID);
    query.CUST_ID[1] = query.CUST_ID[0];

    if (customers == 2) {
      auto partition = partitionID;
      int crossPartition = random.uniform_dist(1, 100);
      if (crossPartition <= context.crossPartitionProbability &&
          context.partition_num > 1) {
        while (partition == partitionID) {
          partition = random.uniform_dist(0, context.partition_num - 1);
        }
      }
      while (query.CUST_ID[1] == query.CUST_ID[0]) {
        query.CUST_ID[1] =
            context.getGlobalCustID(local_customer(context, random), partition);
      }
    }
    return query;
  }
};
} // namespace smallbank
} // namespace aria
