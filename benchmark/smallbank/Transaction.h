//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//
// Every transaction registers the same writes whatever it reads: Calvin, Bohm
// and AriaFB collect read/write sets by running execute() before the data is
// read. So where H-Store rolls back on insufficient funds (SendPayment), the
// transaction here commits and writes the balances back unchanged.
//

#pragma once

#include "glog/logging.h"

#include "benchmark/smallbank/Database.h"
#include "benchmark/smallbank/Query.h"
#include "benchmark/smallbank/Schema.h"
#include "benchmark/smallbank/Storage.h"
#include "common/Operation.h"
#include "core/Defs.h"
#include "core/Partitioner.h"
#include "core/Table.h"

namespace aria {
namespace smallbank {

// The rows of customer i (0 or 1) of the query, read into storage slot i.
template <class Transaction> class SmallBankTransaction : public Transaction {
public:
  using DatabaseType = Database;
  using ContextType = typename DatabaseType::ContextType;
  using RandomType = typename DatabaseType::RandomType;
  using StorageType = Storage;

  SmallBankTransaction(std::size_t coordinator_id, std::size_t partition_id,
                       DatabaseType &db, const ContextType &context,
                       RandomType &random, Partitioner &partitioner,
                       Storage &storage, std::size_t customers)
      : Transaction(coordinator_id, partition_id, partitioner), db(db),
        context(context), random(random), storage(storage),
        partition_id(partition_id), customers(customers),
        query(makeSmallBankQuery()(context, partition_id, random, customers)) {
  }

  void reset_query() override {
    query = makeSmallBankQuery()(context, partition_id, random, customers);
  }

protected:
  std::size_t customer_partition(int i) const {
    return context.getPartitionID(query.CUST_ID[i]);
  }

  // The account row is only checked to exist, as H-Store looks customers up
  // in it.
  void read_account(int i) {
    storage.accounts_keys[i] = accounts::key(query.CUST_ID[i]);
    this->search_for_read(accounts::tableID, customer_partition(i),
                          storage.accounts_keys[i], storage.accounts_values[i]);
  }

  void read_savings(int i, bool for_update) {
    storage.savings_keys[i] = savings::key(query.CUST_ID[i]);
    if (for_update) {
      this->search_for_update(savings::tableID, customer_partition(i),
                              storage.savings_keys[i],
                              storage.savings_values[i]);
    } else {
      this->search_for_read(savings::tableID, customer_partition(i),
                            storage.savings_keys[i], storage.savings_values[i]);
    }
  }

  void read_checking(int i, bool for_update) {
    storage.checking_keys[i] = checking::key(query.CUST_ID[i]);
    if (for_update) {
      this->search_for_update(checking::tableID, customer_partition(i),
                              storage.checking_keys[i],
                              storage.checking_values[i]);
    } else {
      this->search_for_read(checking::tableID, customer_partition(i),
                            storage.checking_keys[i],
                            storage.checking_values[i]);
    }
  }

  void write_savings(int i) {
    this->update(savings::tableID, customer_partition(i),
                 storage.savings_keys[i], storage.savings_values[i]);
  }

  void write_checking(int i) {
    this->update(checking::tableID, customer_partition(i),
                 storage.checking_keys[i], storage.checking_values[i]);
  }

protected:
  DatabaseType &db;
  const ContextType &context;
  RandomType &random;
  Storage &storage;
  std::size_t partition_id;
  std::size_t customers;
  SmallBankQuery query;
};

// Moves all of customer 0's money into customer 1's checking account.
template <class Transaction>
class Amalgamate : public SmallBankTransaction<Transaction> {
public:
  using Base = SmallBankTransaction<Transaction>;
  template <class... Args>
  Amalgamate(Args &&...args) : Base(std::forward<Args>(args)..., 2) {}

  TransactionResult execute(std::size_t worker_id) override {
    auto &storage = this->storage;

    this->read_account(0);
    this->read_account(1);
    this->read_savings(0, true);
    this->read_checking(0, true);
    this->read_checking(1, true);

    if (this->process_requests(worker_id)) {
      return TransactionResult::ABORT;
    }

    int64_t total =
        storage.savings_values[0].S_BAL + storage.checking_values[0].C_BAL;
    storage.savings_values[0].S_BAL = 0;
    storage.checking_values[0].C_BAL = 0;
    storage.checking_values[1].C_BAL += total;

    this->write_savings(0);
    this->write_checking(0);
    this->write_checking(1);

    return TransactionResult::READY_TO_COMMIT;
  }
};

// Reads a customer's total balance.
template <class Transaction>
class Balance : public SmallBankTransaction<Transaction> {
public:
  using Base = SmallBankTransaction<Transaction>;
  template <class... Args>
  Balance(Args &&...args) : Base(std::forward<Args>(args)..., 1) {}

  TransactionResult execute(std::size_t worker_id) override {
    auto &storage = this->storage;

    this->read_account(0);
    this->read_savings(0, false);
    this->read_checking(0, false);

    if (this->process_requests(worker_id)) {
      return TransactionResult::ABORT;
    }

    int64_t total =
        storage.savings_values[0].S_BAL + storage.checking_values[0].C_BAL;
    (void)total;

    return TransactionResult::READY_TO_COMMIT;
  }
};

// Deposits into a customer's checking account.
template <class Transaction>
class DepositChecking : public SmallBankTransaction<Transaction> {
public:
  using Base = SmallBankTransaction<Transaction>;
  template <class... Args>
  DepositChecking(Args &&...args) : Base(std::forward<Args>(args)..., 1) {}

  TransactionResult execute(std::size_t worker_id) override {
    auto &storage = this->storage;

    this->read_account(0);
    this->read_checking(0, true);

    if (this->process_requests(worker_id)) {
      return TransactionResult::ABORT;
    }

    storage.checking_values[0].C_BAL += this->context.depositCheckingAmount;

    this->write_checking(0);

    return TransactionResult::READY_TO_COMMIT;
  }
};

// Pays from customer 0's checking account into customer 1's, if customer 0
// has the funds.
template <class Transaction>
class SendPayment : public SmallBankTransaction<Transaction> {
public:
  using Base = SmallBankTransaction<Transaction>;
  template <class... Args>
  SendPayment(Args &&...args) : Base(std::forward<Args>(args)..., 2) {}

  TransactionResult execute(std::size_t worker_id) override {
    auto &storage = this->storage;

    this->read_account(0);
    this->read_account(1);
    this->read_checking(0, true);
    this->read_checking(1, true);

    if (this->process_requests(worker_id)) {
      return TransactionResult::ABORT;
    }

    auto amount = this->context.sendPaymentAmount;
    if (storage.checking_values[0].C_BAL >= amount) {
      storage.checking_values[0].C_BAL -= amount;
      storage.checking_values[1].C_BAL += amount;
    }

    this->write_checking(0);
    this->write_checking(1);

    return TransactionResult::READY_TO_COMMIT;
  }
};

// Deposits into a customer's savings account.
template <class Transaction>
class TransactSavings : public SmallBankTransaction<Transaction> {
public:
  using Base = SmallBankTransaction<Transaction>;
  template <class... Args>
  TransactSavings(Args &&...args) : Base(std::forward<Args>(args)..., 1) {}

  TransactionResult execute(std::size_t worker_id) override {
    auto &storage = this->storage;

    this->read_account(0);
    this->read_savings(0, true);

    if (this->process_requests(worker_id)) {
      return TransactionResult::ABORT;
    }

    storage.savings_values[0].S_BAL += this->context.transactSavingsAmount;

    this->write_savings(0);

    return TransactionResult::READY_TO_COMMIT;
  }
};

// Writes a check against a customer's checking account, with a penalty of one
// dollar if it overdraws the customer's total balance.
template <class Transaction>
class WriteCheck : public SmallBankTransaction<Transaction> {
public:
  using Base = SmallBankTransaction<Transaction>;
  template <class... Args>
  WriteCheck(Args &&...args) : Base(std::forward<Args>(args)..., 1) {}

  TransactionResult execute(std::size_t worker_id) override {
    auto &storage = this->storage;

    this->read_account(0);
    this->read_savings(0, false);
    this->read_checking(0, true);

    if (this->process_requests(worker_id)) {
      return TransactionResult::ABORT;
    }

    auto amount = this->context.writeCheckAmount;
    int64_t total =
        storage.savings_values[0].S_BAL + storage.checking_values[0].C_BAL;
    storage.checking_values[0].C_BAL -= total < amount ? amount + 100 : amount;

    this->write_checking(0);

    return TransactionResult::READY_TO_COMMIT;
  }
};

} // namespace smallbank
} // namespace aria
