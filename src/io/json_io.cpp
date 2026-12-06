#include "yubi/io/json_io.hpp"

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>

#include <nlohmann/json.hpp>

namespace yubi::io {
namespace {

using json = nlohmann::ordered_json;

enum class Field { Missing, Ok, Bad };

bool key_allowed(const std::string& key, std::initializer_list<const char*> allowed) {
  for (const char* a : allowed) {
    if (key == a) return true;
  }
  return false;
}

// Rejects unknown keys (typos must not be silently ignored).
bool check_keys(const json& obj, std::initializer_list<const char*> allowed, const std::string& where,
                std::string* err) {
  for (auto it = obj.begin(); it != obj.end(); ++it) {
    if (!key_allowed(it.key(), allowed)) {
      *err = where + ": unknown field \"" + it.key() + "\"";
      return false;
    }
  }
  return true;
}

Field get_number(const json& obj, const char* key, double* out, const std::string& where, std::string* err) {
  if (!obj.contains(key)) return Field::Missing;
  const json& v = obj[key];
  if (!v.is_number()) {
    *err = where + "." + key + " must be a number";
    return Field::Bad;
  }
  *out = v.get<double>();
  return Field::Ok;
}

Field get_integer(const json& obj, const char* key, int* out, const std::string& where, std::string* err) {
  if (!obj.contains(key)) return Field::Missing;
  const json& v = obj[key];
  if (!v.is_number_integer()) {
    *err = where + "." + key + " must be an integer";
    return Field::Bad;
  }
  const std::int64_t n = v.get<std::int64_t>();
  if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max()) {
    *err = where + "." + key + " is out of range";
    return Field::Bad;
  }
  *out = static_cast<int>(n);
  return Field::Ok;
}

Field get_string(const json& obj, const char* key, std::string* out, const std::string& where, std::string* err) {
  if (!obj.contains(key)) return Field::Missing;
  const json& v = obj[key];
  if (!v.is_string()) {
    *err = where + "." + key + " must be a string";
    return Field::Bad;
  }
  *out = v.get<std::string>();
  return Field::Ok;
}

// Required-field wrappers: Missing is an error.
bool need_number(const json& o, const char* k, double* out, const std::string& w, std::string* err) {
  const Field f = get_number(o, k, out, w, err);
  if (f == Field::Missing) *err = w + "." + k + " is required";
  return f == Field::Ok;
}
bool need_integer(const json& o, const char* k, int* out, const std::string& w, std::string* err) {
  const Field f = get_integer(o, k, out, w, err);
  if (f == Field::Missing) *err = w + "." + k + " is required";
  return f == Field::Ok;
}
bool need_string(const json& o, const char* k, std::string* out, const std::string& w, std::string* err) {
  const Field f = get_string(o, k, out, w, err);
  if (f == Field::Missing) *err = w + "." + k + " is required";
  return f == Field::Ok;
}

// Strict "YYYY-MM-DD" shape only. Calendar validity is checked by validation.
bool parse_date_text(const std::string& s, CivilDate* out) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (i == 4 || i == 7) continue;
    if (s[i] < '0' || s[i] > '9') return false;
  }
  out->year = std::stoi(s.substr(0, 4));
  out->month = std::stoi(s.substr(5, 2));
  out->day = std::stoi(s.substr(8, 2));
  return true;
}

bool need_date(const json& o, const char* k, CivilDate* out, const std::string& w, std::string* err) {
  std::string text;
  if (!need_string(o, k, &text, w, err)) return false;
  if (!parse_date_text(text, out)) {
    *err = w + "." + k + " must be a date formatted YYYY-MM-DD";
    return false;
  }
  return true;
}

bool parse_day_count(const std::string& s, DayCount* out) {
  if (s == "ACT/365F") *out = DayCount::Act365F;
  else if (s == "ACT/360") *out = DayCount::Act360;
  else if (s == "ACT/ACT ISDA") *out = DayCount::ActActIsda;
  else if (s == "30/360 US") *out = DayCount::Thirty360US;
  else if (s == "30E/360") *out = DayCount::Thirty360E;
  else return false;
  return true;
}

bool parse_bond(const json& j, const std::string& w, RawBondTerms* bond, std::string* err) {
  if (!j.is_object()) {
    *err = w + " must be an object";
    return false;
  }
  if (!check_keys(j, {"type", "face_value", "coupon_rate", "frequency", "issue_date", "maturity_date",
                      "day_count", "currency"}, w, err)) {
    return false;
  }
  std::string type;
  if (!need_string(j, "type", &type, w, err)) return false;
  if (type == "fixed") bond->kind = BondKind::FixedBullet;
  else if (type == "zero_coupon") bond->kind = BondKind::ZeroCoupon;
  else {
    *err = w + ".type must be \"fixed\" or \"zero_coupon\"";
    return false;
  }
  if (!need_number(j, "face_value", &bond->face_value, w, err)) return false;
  if (bond->kind == BondKind::FixedBullet) {
    if (!need_number(j, "coupon_rate", &bond->coupon_rate, w, err)) return false;
  } else {
    bond->coupon_rate = 0.0;
    if (get_number(j, "coupon_rate", &bond->coupon_rate, w, err) == Field::Bad) return false;
  }
  if (!need_integer(j, "frequency", &bond->frequency, w, err)) return false;
  if (!need_date(j, "issue_date", &bond->issue, w, err)) return false;
  if (!need_date(j, "maturity_date", &bond->maturity, w, err)) return false;
  std::string dc;
  if (!need_string(j, "day_count", &dc, w, err)) return false;
  if (!parse_day_count(dc, &bond->day_count)) {
    *err = w + ".day_count must be one of \"ACT/365F\", \"ACT/360\", \"ACT/ACT ISDA\", \"30/360 US\", \"30E/360\"";
    return false;
  }
  return need_string(j, "currency", &bond->currency, w, err);
}

bool parse_solver_options(const json& j, const std::string& w, SolverOptions* o, std::string* err) {
  if (!j.is_object()) {
    *err = w + " must be an object";
    return false;
  }
  if (!check_keys(j, {"lower_fraction", "initial_upper_yield", "max_upper_yield", "min_discount_base",
                      "price_tolerance", "yield_tolerance", "max_iterations"}, w, err)) {
    return false;
  }
  if (get_number(j, "lower_fraction", &o->lower_fraction, w, err) == Field::Bad) return false;
  if (get_number(j, "initial_upper_yield", &o->initial_upper_yield, w, err) == Field::Bad) return false;
  if (get_number(j, "max_upper_yield", &o->max_upper_yield, w, err) == Field::Bad) return false;
  if (get_number(j, "min_discount_base", &o->min_discount_base, w, err) == Field::Bad) return false;
  if (get_number(j, "price_tolerance", &o->price_tolerance, w, err) == Field::Bad) return false;
  if (get_number(j, "yield_tolerance", &o->yield_tolerance, w, err) == Field::Bad) return false;
  if (get_integer(j, "max_iterations", &o->max_iterations, w, err) == Field::Bad) return false;
  return true;  // value ranges are validated by the solver (InvalidInput)
}

bool parse_request(const json& j, const std::string& w, Request* req, std::string* err) {
  if (!j.is_object()) {
    *err = w + " must be an object";
    return false;
  }
  if (!check_keys(j, {"id", "bond", "settlement_date", "yield", "price", "solver"}, w, err)) return false;
  if (!j.contains("bond")) {
    *err = w + ".bond is required";
    return false;
  }
  if (!parse_bond(j["bond"], w + ".bond", &req->bond, err)) return false;
  if (!need_date(j, "settlement_date", &req->settlement, w, err)) return false;

  const bool has_yield = j.contains("yield");
  const bool has_price = j.contains("price");
  if (has_yield == has_price) {
    *err = w + " must contain exactly one of \"yield\" or \"price\"";
    return false;
  }
  if (has_yield) {
    double y = 0.0;
    if (get_number(j, "yield", &y, w, err) != Field::Ok) return false;
    req->yield = y;
  } else {
    const json& p = j["price"];
    const std::string pw = w + ".price";
    if (!p.is_object()) {
      *err = pw + " must be an object";
      return false;
    }
    if (!check_keys(p, {"value", "kind"}, pw, err)) return false;
    MarketPrice mp;
    std::string kind;
    if (!need_number(p, "value", &mp.value, pw, err)) return false;
    if (!need_string(p, "kind", &kind, pw, err)) return false;
    if (kind == "clean") mp.kind = PriceKind::Clean;
    else if (kind == "dirty") mp.kind = PriceKind::Dirty;
    else {
      *err = pw + ".kind must be \"clean\" or \"dirty\"";
      return false;
    }
    req->price = mp;
  }
  if (j.contains("solver") && !parse_solver_options(j["solver"], w + ".solver", &req->solver, err)) {
    return false;
  }
  return true;
}

double round_dp(double x, int decimals) {
  const double scale = std::pow(10.0, decimals);
  return std::round(x * scale) / scale;
}

json solver_json(const SolverResult& s) {
  json j = json::object();
  j["status"] = to_string(s.status);
  j["iterations"] = s.iterations;
  j["expansions"] = s.expansions;
  j["residual"] = s.residual;  // diagnostic, deliberately unrounded
  return j;
}

}  // namespace

Result<std::vector<ParsedRequest>> parse_requests(const std::string& text) {
  const json root = json::parse(text, nullptr, /*allow_exceptions=*/false);
  if (root.is_discarded()) return Error{ErrorCode::InvalidInput, "input is not valid JSON"};
  if (!root.is_object()) return Error{ErrorCode::InvalidInput, "top-level JSON value must be an object"};
  std::string err;
  if (!check_keys(root, {"requests"}, "input", &err)) return Error{ErrorCode::InvalidInput, err};
  if (!root.contains("requests") || !root["requests"].is_array() || root["requests"].empty()) {
    return Error{ErrorCode::InvalidInput, "\"requests\" must be a non-empty array"};
  }

  std::vector<ParsedRequest> out;
  std::size_t index = 0;
  for (const json& item : root["requests"]) {
    ++index;
    ParsedRequest pr;
    pr.id = "request-" + std::to_string(index);
    if (item.is_object() && item.contains("id")) {
      if (item["id"].is_string()) {
        pr.id = item["id"].get<std::string>();
      } else {
        pr.error = EvalError{"InvalidRequest", "requests[" + std::to_string(index - 1) + "].id must be a string"};
        out.push_back(std::move(pr));
        continue;
      }
    }
    Request req;
    req.id = pr.id;
    std::string perr;
    if (parse_request(item, "requests[" + std::to_string(index - 1) + "]", &req, &perr)) {
      pr.request = std::move(req);
    } else {
      pr.error = EvalError{"InvalidRequest", perr};
    }
    out.push_back(std::move(pr));
  }
  return out;
}

std::string render_results(const std::vector<Evaluation>& results) {
  json root = json::object();
  json list = json::array();
  std::size_t ok = 0;
  for (const Evaluation& ev : results) {
    json r = json::object();
    r["id"] = ev.id;
    if (ev.error) {
      r["status"] = "error";
      r["error"] = {{"code", ev.error->code}, {"message", ev.error->message}};
    } else {
      ++ok;
      r["status"] = "ok";
      r["currency"] = ev.currency;
      r["settlement_date"] = ev.settlement;
      r["cash_flow_count"] = ev.cash_flow_count;
      json pricing = json::object();
      pricing["w"] = round_dp(ev.price->w, 12);
      pricing["dirty"] = round_dp(ev.price->dirty, 8);
      pricing["accrued"] = round_dp(ev.price->accrued, 8);
      pricing["clean"] = round_dp(ev.price->clean, 8);
      r["pricing"] = pricing;
      json y = json::object();
      y["value"] = round_dp(*ev.yield, 10);
      y["source"] = ev.yield_was_solved ? "solved" : "input";
      r["yield"] = y;
      if (ev.analytics) {
        json an = json::object();
        an["macaulay_duration"] = round_dp(ev.analytics->macaulay, 8);
        an["modified_duration"] = round_dp(ev.analytics->modified, 8);
        an["convexity"] = round_dp(ev.analytics->convexity, 8);
        r["analytics"] = an;
      }
    }
    if (ev.yield_was_solved) r["solver"] = solver_json(ev.solver);
    list.push_back(std::move(r));
  }
  root["results"] = std::move(list);
  root["summary"] = {{"total", results.size()}, {"ok", ok}, {"failed", results.size() - ok}};
  return root.dump(2) + "\n";
}

}  // namespace yubi::io
