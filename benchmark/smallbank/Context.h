//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "core/Context.h"

#include <glog/logging.h>

#include <array>

namespace aria {
namespace smallbank {

enum class SmallBankTransactionType {
  AMALGAMATE,
  BALANCE,
  DEPOSIT_CHECKING,
  SEND_PAYMENT,
  TRANSACT_SAVINGS,
  WRITE_CHECK,
  NFIELDS
};

class Context : public aria::Context {
public:
  // Customers are spread over the partitions round-robin, as in YCSB.
  std::size_t getPartitionID(std::size_t custID) const {
    DCHECK(custID < partition_num * accountsPerPartition);
    return custID % partition_num;
  }

  std::size_t getGlobalCustID(std::size_t custID,
                              std::size_t partitionID) const {
    DCHECK(custID < accountsPerPartition && partitionID < partition_num);
    return custID * partition_num + partitionID;
  }

  Context get_single_partition_context() const {
    Context c = *this;
    c.crossPartitionProbability = 0;
    c.operation_replication = this->operation_replication;
    c.star_sync_in_single_master_phase = false;
    return c;
  }

  Context get_cross_partition_context() const {
    Context c = *this;
    c.crossPartitionProbability = 100;
    c.operation_replication = false;
    c.star_sync_in_single_master_phase = this->star_sync_in_single_master_phase;
    return c;
  }

public:
  // Weights of Amalgamate, Balance, DepositChecking, SendPayment,
  // TransactSavings and WriteCheck (OLTP-Bench's default mix).
  std::array<int, static_cast<std::size_t>(SmallBankTransactionType::NFIELDS)>
      mix = {15, 15, 15, 25, 15, 15};

  std::size_t accountsPerPartition = 100000;

  // chance (out of 100) that the second customer of Amalgamate and
  // SendPayment is in another partition
  int crossPartitionProbability = 0;

  // skew: hotAccounts > 0 sends hotProbability% of accesses to the first
  // hotAccounts customers of a partition; zipf (isUniform false) draws them
  // from Zipf::globalZipf() over the partition's customers.
  std::size_t hotAccounts = 0;
  int hotProbability = 90; // out of 100
  bool isUniform = true;

  // OLTP-Bench's parameters, in cents
  int64_t minBalance = 1000000, maxBalance = 5000000;
  int64_t depositCheckingAmount = 130;
  int64_t transactSavingsAmount = 2020;
  int64_t sendPaymentAmount = 500;
  int64_t writeCheckAmount = 500;
};
} // namespace smallbank
} // namespace aria
