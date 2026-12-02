//
// SmallBank (Alomari et al., ICDE 2008; H-Store / OLTP-Bench variant).
//

#pragma once

#include "common/ClassOf.h"
#include "common/FixedString.h"
#include "common/Hash.h"
#include "common/Serialization.h"
#include "core/SchemaDef.h"

// table definition for smallbank
namespace aria {
namespace smallbank {
static constexpr std::size_t __BASE_COUNTER__ = __COUNTER__ + 1;
static constexpr auto SMALLBANK_NAME_SIZE = 64;
} // namespace smallbank
} // namespace aria

#undef NAMESPACE_FIELDS
#define NAMESPACE_FIELDS(x) x(aria) x(smallbank)

// Balances are in cents, so that every transaction's arithmetic is exact and
// the final database does not depend on floating-point rounding.

#define ACCOUNTS_KEY_FIELDS(x, y) x(int32_t, A_CUSTID)
#define ACCOUNTS_VALUE_FIELDS(x, y) x(FixedString<SMALLBANK_NAME_SIZE>, A_NAME)

DO_STRUCT(accounts, ACCOUNTS_KEY_FIELDS, ACCOUNTS_VALUE_FIELDS,
          NAMESPACE_FIELDS)

#define SAVINGS_KEY_FIELDS(x, y) x(int32_t, S_CUSTID)
#define SAVINGS_VALUE_FIELDS(x, y) x(int64_t, S_BAL)

DO_STRUCT(savings, SAVINGS_KEY_FIELDS, SAVINGS_VALUE_FIELDS, NAMESPACE_FIELDS)

#define CHECKING_KEY_FIELDS(x, y) x(int32_t, C_CUSTID)
#define CHECKING_VALUE_FIELDS(x, y) x(int64_t, C_BAL)

DO_STRUCT(checking, CHECKING_KEY_FIELDS, CHECKING_VALUE_FIELDS,
          NAMESPACE_FIELDS)
