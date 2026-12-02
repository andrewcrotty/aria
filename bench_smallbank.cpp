#include "benchmark/smallbank/Database.h"
#include "core/Coordinator.h"
#include "core/Macros.h"

#include <boost/algorithm/string/split.hpp>
#include <numeric>

DEFINE_int32(accounts, 100000, "customers in a partition.");
DEFINE_string(mix, "15,15,15,25,15,15",
              "weights of Amalgamate, Balance, DepositChecking, SendPayment, "
              "TransactSavings and WriteCheck");
DEFINE_int32(cross_ratio, 0,
             "chance (out of 100) that Amalgamate / SendPayment's second "
             "customer is in another partition");
DEFINE_int32(hot_accounts, 0,
             "hotspot: customers in a partition's hot set (0: no hotspot)");
DEFINE_int32(hot_ratio, 90, "hotspot: accesses (out of 100) to the hot set");
DEFINE_double(zipf, 0, "skew factor of customer ids in a partition");

int main(int argc, char *argv[]) {

  google::InitGoogleLogging(argv[0]);
  google::InstallFailureSignalHandler();
  google::ParseCommandLineFlags(&argc, &argv, true);

  aria::smallbank::Context context;
  SETUP_CONTEXT(context);

  std::vector<std::string> weights;
  boost::algorithm::split(weights, FLAGS_mix, boost::is_any_of(","));
  CHECK(weights.size() == context.mix.size())
      << "--mix needs " << context.mix.size() << " weights.";
  for (auto i = 0u; i < weights.size(); i++) {
    context.mix[i] = std::stoi(weights[i]);
    CHECK(context.mix[i] >= 0) << "--mix weights must not be negative.";
  }
  CHECK(std::accumulate(context.mix.begin(), context.mix.end(), 0) > 0)
      << "--mix needs a positive weight.";

  context.accountsPerPartition = FLAGS_accounts;
  context.crossPartitionProbability = FLAGS_cross_ratio;
  context.hotAccounts = FLAGS_hot_accounts;
  context.hotProbability = FLAGS_hot_ratio;
  CHECK(context.accountsPerPartition >= 2) << "--accounts must be at least 2.";
  CHECK(context.hotAccounts < context.accountsPerPartition)
      << "--hot_accounts must be less than --accounts.";
  CHECK(context.hotAccounts == 0 || FLAGS_zipf == 0)
      << "--hot_accounts and --zipf are exclusive.";

  if (FLAGS_zipf > 0) {
    context.isUniform = false;
    aria::Zipf::globalZipf().init(context.accountsPerPartition, FLAGS_zipf);
  }

  aria::smallbank::Database db;
  db.initialize(context);
  bool deterministic = context.batches > 0 || context.commits > 0;
  // every partition is on this node
  bool balance = context.coordinator_num == 1;
  if (balance) {
    LOG(INFO) << "load total balance: " << db.total_balance(context);
  }

  aria::Coordinator c(FLAGS_id, db, context);
  c.connectToPeers();
  c.start();
  if (deterministic) {
    LOG(INFO) << "db checksum: " << std::hex << db.checksum();
  }
  if (balance) {
    LOG(INFO) << "total balance: " << db.total_balance(context);
  }
  return 0;
}
