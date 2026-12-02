//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "benchmark/smallbank/Context.h"
#include "benchmark/smallbank/Database.h"
#include "benchmark/smallbank/Random.h"
#include "benchmark/smallbank/Storage.h"
#include "benchmark/smallbank/Transaction.h"
#include "core/Partitioner.h"

namespace aria {

namespace smallbank {

template <class Transaction> class Workload {
public:
  using TransactionType = Transaction;
  using DatabaseType = Database;
  using ContextType = Context;
  using RandomType = Random;
  using StorageType = Storage;

  Workload(std::size_t coordinator_id, DatabaseType &db, RandomType &random,
           Partitioner &partitioner)
      : coordinator_id(coordinator_id), db(db), random(random),
        partitioner(partitioner) {}

  std::unique_ptr<TransactionType> next_transaction(const ContextType &context,
                                                    std::size_t partition_id,
                                                    StorageType &storage) {

    switch (next_transaction_type(context, random)) {
    case SmallBankTransactionType::AMALGAMATE:
      return make<Amalgamate<Transaction>>(context, partition_id, storage);
    case SmallBankTransactionType::BALANCE:
      return make<Balance<Transaction>>(context, partition_id, storage);
    case SmallBankTransactionType::DEPOSIT_CHECKING:
      return make<DepositChecking<Transaction>>(context, partition_id, storage);
    case SmallBankTransactionType::SEND_PAYMENT:
      return make<SendPayment<Transaction>>(context, partition_id, storage);
    case SmallBankTransactionType::TRANSACT_SAVINGS:
      return make<TransactSavings<Transaction>>(context, partition_id, storage);
    case SmallBankTransactionType::WRITE_CHECK:
      return make<WriteCheck<Transaction>>(context, partition_id, storage);
    default:
      CHECK(false);
      return nullptr;
    }
  }

private:
  template <class T>
  std::unique_ptr<TransactionType> make(const ContextType &context,
                                        std::size_t partition_id,
                                        StorageType &storage) {
    return std::make_unique<T>(coordinator_id, partition_id, db, context,
                               random, partitioner, storage);
  }

private:
  std::size_t coordinator_id;
  DatabaseType &db;
  RandomType &random;
  Partitioner &partitioner;
};

} // namespace smallbank
} // namespace aria
