// yubi/validation/validation.hpp
//
// CONTRACT
//   Every input check lives here. Functions return the first violation found
//   (they do not collect all errors). They never throw and never repair input.
//
//   INVALID-INPUT MATRIX (input -> ErrorCode)
//     NaN / +-inf face value or coupon rate ........ NonFinite
//     face value <= 0 .............................. InvalidFaceValue
//     coupon rate < 0 .............................. InvalidCouponRate
//     frequency not in {1, 2, 4, 12} ............... InvalidFrequency
//     issue or maturity not a real date / year range  InvalidDate
//     maturity <= issue ............................ InvalidDateOrder
//     currency empty, > 8 chars, non-alphanumeric .. InvalidCurrency
//     ZeroCoupon with coupon rate != 0 ............. InconsistentBondType
//     unknown BondKind or DayCount value ........... InvalidInput
//     settlement not a real date ................... InvalidDate
//     settlement < issue ........................... SettlementBeforeIssue
//     settlement >= maturity ....................... MaturedBond
//     price NaN / inf .............................. NonFinite
//     price <= 0 ................................... InvalidPrice
//     yield NaN / inf .............................. NonFinite
//     yield with 1 + y/m <= 0 ...................... InvalidYield
//   Checks run in the order listed in make_bond's implementation (kind and
//   day-count enums, finiteness, face, coupon, frequency, dates, order,
//   currency, bond-type consistency).
//
//   ASSUMPTIONS (documented, not guessed silently)
//     * Matured bond: settlement on or after maturity is an ERROR (MaturedBond),
//       because no cash flow remains after the exclusion rule "flows on or
//       before settlement are excluded". Settlement exactly ON maturity is
//       therefore also rejected.
//     * Settlement before the issue date is an error (no when-issued trading).
//     * No upper bound is placed on coupon rate. A rate entered as 5 instead of
//       0.05 (500%) is accepted; the caller owns the decimal convention.
#pragma once

#include "yubi/domain/bond.hpp"
#include "yubi/domain/date.hpp"
#include "yubi/domain/result.hpp"

namespace yubi::validation {

Result<Bond> make_bond(const RawBondTerms& raw);

// Returns the validated settlement Date (see matrix above).
Result<Date> validate_settlement(const Bond& bond, const CivilDate& settlement);

// Returns the price unchanged when valid (finite and > 0).
Result<double> validate_price(double price);

// Returns the yield unchanged when valid: finite and 1 + y/m > 0, i.e. y > -m.
// Precondition on frequency: same as for bonds, else InvalidFrequency.
Result<double> validate_yield(double yield, int frequency);

}  // namespace yubi::validation
