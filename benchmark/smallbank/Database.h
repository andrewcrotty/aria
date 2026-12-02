//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "benchmark/smallbank/Context.h"
#include "benchmark/smallbank/Random.h"
#include "benchmark/smallbank/Schema.h"
#include "benchmark/smallbank/Storage.h"
#include "common/Operation.h"
#include "core/Partitioner.h"
#include "core/Table.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <glog/logging.h>
#include <limits>
#include <string>
#include <thread>
#include <vector>

namespace aria {
namespace smallbank {
class Database {
public:
  using MetaDataType = std::atomic<uint64_t>;
  using ContextType = Context;
  using RandomType = Random;
  using StorageType = Storage;

  ITable *find_table(std::size_t table_id, std::size_t partition_id) {
    DCHECK(table_id < tbl_vecs.size());
    DCHECK(partition_id < tbl_vecs[table_id].size());
    return tbl_vecs[table_id][partition_id];
  }

  // Hash of every table's rows, independent of order (see ITable::checksum).
  // Also logs each table's share (summed over its partitions), so a mismatch
  // can be traced to a table.
  uint64_t checksum() {
    uint64_t sum = 0;
    for (auto &tables : tbl_vecs) {
      uint64_t table_sum = 0;
      for (auto *table : tables)
        table_sum += mix64(table->checksum() ^
                           (table->tableID() << 32 | table->partitionID()));
      if (!tables.empty())
        LOG(INFO) << "table checksum: " << tables[0]->tableID() << " "
                  << std::hex << table_sum << std::dec;
      sum += table_sum;
    }
    return sum;
  }

  // Sum of every savings and checking balance, in cents. Amalgamate and
  // SendPayment move money between customers, so with only those two in the
  // mix it must not change. Reads each row's newest version (MVCC tables, as
  // in Bohm, keep the older ones until garbage collection).
  int64_t total_balance(const Context &context) {
    constexpr auto newest = std::numeric_limits<uint64_t>::max();
    int64_t total = 0;
    auto customers = context.accountsPerPartition * context.partition_num;
    for (auto custID = 0u; custID < customers; custID++) {
      auto partitionID = context.getPartitionID(custID);
      savings::key s_key(custID);
      checking::key c_key(custID);
      total += static_cast<savings::value *>(
                   find_table(savings::tableID, partitionID)
                       ->search_value_prev(&s_key, newest))
                   ->S_BAL;
      total += static_cast<checking::value *>(
                   find_table(checking::tableID, partitionID)
                       ->search_value_prev(&c_key, newest))
                   ->C_BAL;
    }
    return total;
  }

  template <class InitFunc>
  void initTables(const std::string &name, InitFunc initFunc,
                  std::size_t partitionNum, std::size_t threadsNum,
                  Partitioner *partitioner) {

    std::vector<int> all_parts;

    for (auto i = 0u; i < partitionNum; i++) {
      if (partitioner == nullptr ||
          partitioner->is_partition_replicated_on_me(i)) {
        all_parts.push_back(i);
      }
    }

    std::vector<std::thread> v;
    auto now = std::chrono::steady_clock::now();

    for (auto threadID = 0u; threadID < threadsNum; threadID++) {
      v.emplace_back([=]() {
        for (auto i = threadID; i < all_parts.size(); i += threadsNum) {
          auto partitionID = all_parts[i];
          initFunc(partitionID);
        }
      });
    }
    for (auto &t : v) {
      t.join();
    }
    LOG(INFO) << name << " initialization finished in "
              << std::chrono::duration_cast<std::chrono::milliseconds>(
                     std::chrono::steady_clock::now() - now)
                     .count()
              << " milliseconds.";
  }

  void initialize(const Context &context) {

    std::size_t coordinator_id = context.coordinator_id;
    std::size_t partitionNum = context.partition_num;
    std::size_t threadsNum = context.worker_num;

    auto partitioner = PartitionerFactory::create_partitioner(
        context.partitioner, coordinator_id, context.coordinator_num);

    for (auto partitionID = 0u; partitionID < partitionNum; partitionID++) {
      tbl_accounts_vec.push_back(
          TableFactory::create_table<9973, accounts::key, accounts::value>(
              context, accounts::tableID, partitionID));
      tbl_savings_vec.push_back(
          TableFactory::create_table<9973, savings::key, savings::value>(
              context, savings::tableID, partitionID));
      tbl_checking_vec.push_back(
          TableFactory::create_table<9973, checking::key, checking::value>(
              context, checking::tableID, partitionID));
    }

    // there are 3 tables in smallbank
    tbl_vecs.resize(3);

    auto tFunc = [](std::unique_ptr<ITable> &table) { return table.get(); };

    std::transform(tbl_accounts_vec.begin(), tbl_accounts_vec.end(),
                   std::back_inserter(tbl_vecs[accounts::tableID]), tFunc);
    std::transform(tbl_savings_vec.begin(), tbl_savings_vec.end(),
                   std::back_inserter(tbl_vecs[savings::tableID]), tFunc);
    std::transform(tbl_checking_vec.begin(), tbl_checking_vec.end(),
                   std::back_inserter(tbl_vecs[checking::tableID]), tFunc);

    initTables(
        "smallbank",
        [&context, this](std::size_t partitionID) {
          smallbankInit(context, partitionID);
        },
        partitionNum, threadsNum, partitioner.get());
  }

  void apply_operation(const Operation &operation) {
    CHECK(false); // not supported
  }

private:
  void smallbankInit(const Context &context, std::size_t partitionID) {

    // seeded by partition, so the loaded database is the same in every run
    Random random(partitionID + 1);
    ITable *accountsTable = tbl_accounts_vec[partitionID].get();
    ITable *savingsTable = tbl_savings_vec[partitionID].get();
    ITable *checkingTable = tbl_checking_vec[partitionID].get();

    for (auto i = 0u; i < context.accountsPerPartition; i++) {
      int32_t custID = context.getGlobalCustID(i, partitionID);

      accounts::key a_key(custID);
      accounts::value a_value;
      a_value.A_NAME.assign(std::to_string(custID));
      accountsTable->insert(&a_key, &a_value);

      savings::key s_key(custID);
      savings::value s_value;
      s_value.S_BAL =
          random.uniform_dist(context.minBalance, context.maxBalance);
      savingsTable->insert(&s_key, &s_value);

      checking::key c_key(custID);
      checking::value c_value;
      c_value.C_BAL =
          random.uniform_dist(context.minBalance, context.maxBalance);
      checkingTable->insert(&c_key, &c_value);
    }
  }

private:
  std::vector<std::vector<ITable *>> tbl_vecs;
  std::vector<std::unique_ptr<ITable>> tbl_accounts_vec;
  std::vector<std::unique_ptr<ITable>> tbl_savings_vec;
  std::vector<std::unique_ptr<ITable>> tbl_checking_vec;
};
} // namespace smallbank
} // namespace aria
