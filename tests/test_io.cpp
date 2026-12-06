// JSON parsing/rendering tests. Expected rounding values are hand-derived decimals.
#include <gtest/gtest.h>

#include <string>

#include <nlohmann/json.hpp>

#include "test_util.hpp"
#include "yubi/io/json_io.hpp"

namespace {
using json = nlohmann::json;
using yubi::io::parse_requests;

// A complete, valid request; tests mutate copies of it.
json ValidRequest() {
  return json::parse(R"({
    "id": "r1",
    "bond": {"type": "fixed", "face_value": 100, "coupon_rate": 0.05, "frequency": 2,
             "issue_date": "2020-01-15", "maturity_date": "2025-01-15",
             "day_count": "30/360 US", "currency": "USD"},
    "settlement_date": "2023-03-15",
    "yield": 0.06
  })");
}

std::string File(const json& request) { return json{{"requests", json::array({request})}}.dump(); }

// Parses a one-request file and returns the first ParsedRequest (asserting the file itself parsed).
yubi::io::ParsedRequest ParseOne(const json& request) {
  auto r = parse_requests(File(request));
  EXPECT_TRUE(r.ok()) << (r.ok() ? "" : r.error().message);
  return r.value().front();
}

void ExpectRequestError(const json& request, const std::string& must_contain) {
  const auto p = ParseOne(request);
  ASSERT_FALSE(p.request.has_value()) << "request was accepted: " << request.dump();
  ASSERT_TRUE(p.error.has_value());
  EXPECT_EQ(p.error->code, "InvalidRequest");
  EXPECT_NE(p.error->message.find(must_contain), std::string::npos) << p.error->message;
}
}  // namespace

TEST(IoParse, ValidFixedRequestWithYield) {
  const auto p = ParseOne(ValidRequest());
  ASSERT_TRUE(p.request.has_value()) << (p.error ? p.error->message : "");
  const auto& r = *p.request;
  EXPECT_EQ(r.id, "r1");
  EXPECT_EQ(r.bond.kind, yubi::BondKind::FixedBullet);
  EXPECT_NEAR(r.bond.face_value, 100.0, 1e-12);
  EXPECT_NEAR(r.bond.coupon_rate, 0.05, 1e-15);
  EXPECT_EQ(r.bond.frequency, 2);
  EXPECT_EQ(r.bond.issue.year, 2020);
  EXPECT_EQ(r.bond.maturity.day, 15);
  EXPECT_EQ(r.bond.day_count, yubi::DayCount::Thirty360US);
  EXPECT_EQ(r.bond.currency, "USD");
  EXPECT_EQ(r.settlement.month, 3);
  ASSERT_TRUE(r.yield.has_value());
  EXPECT_NEAR(*r.yield, 0.06, 1e-15);
  EXPECT_FALSE(r.price.has_value());
}

TEST(IoParse, PriceRequestAndSolverOptions) {
  json j = ValidRequest();
  j.erase("yield");
  j["price"] = {{"value", 98.5}, {"kind", "dirty"}};
  j["solver"] = {{"max_iterations", 7}, {"price_tolerance", 1e-9}, {"max_upper_yield", 500.0}};
  const auto p = ParseOne(j);
  ASSERT_TRUE(p.request.has_value()) << (p.error ? p.error->message : "");
  ASSERT_TRUE(p.request->price.has_value());
  EXPECT_NEAR(p.request->price->value, 98.5, 1e-12);
  EXPECT_EQ(p.request->price->kind, yubi::PriceKind::Dirty);
  EXPECT_EQ(p.request->solver.max_iterations, 7);
  EXPECT_NEAR(p.request->solver.price_tolerance, 1e-9, 1e-20);
  EXPECT_NEAR(p.request->solver.max_upper_yield, 500.0, 1e-12);
  EXPECT_NEAR(p.request->solver.yield_tolerance, 1e-14, 1e-26);  // untouched default
  j["price"]["kind"] = "clean";
  EXPECT_EQ(ParseOne(j).request->price->kind, yubi::PriceKind::Clean);
}

TEST(IoParse, AllDayCountNames) {
  const std::pair<const char*, yubi::DayCount> names[] = {
      {"ACT/365F", yubi::DayCount::Act365F}, {"ACT/360", yubi::DayCount::Act360},
      {"ACT/ACT ISDA", yubi::DayCount::ActActIsda}, {"30/360 US", yubi::DayCount::Thirty360US},
      {"30E/360", yubi::DayCount::Thirty360E}};
  for (const auto& [name, want] : names) {
    json j = ValidRequest();
    j["bond"]["day_count"] = name;
    const auto p = ParseOne(j);
    ASSERT_TRUE(p.request.has_value()) << name;
    EXPECT_EQ(p.request->bond.day_count, want) << name;
  }
}

TEST(IoParse, ZeroCouponDoesNotNeedCouponRate) {
  json j = ValidRequest();
  j["bond"]["type"] = "zero_coupon";
  j["bond"].erase("coupon_rate");
  const auto p = ParseOne(j);
  ASSERT_TRUE(p.request.has_value()) << (p.error ? p.error->message : "");
  EXPECT_EQ(p.request->bond.kind, yubi::BondKind::ZeroCoupon);
  EXPECT_NEAR(p.request->bond.coupon_rate, 0.0, 1e-300);
}

TEST(IoParse, DefaultIdsAreOneBased) {
  json a = ValidRequest(), b = ValidRequest();
  a.erase("id");
  b.erase("id");
  auto r = parse_requests(json{{"requests", json::array({a, b})}}.dump());
  ASSERT_TRUE(r.ok());
  EXPECT_EQ(r.value()[0].id, "request-1");
  EXPECT_EQ(r.value()[1].id, "request-2");
}

TEST(IoParse, RejectsMissingRequiredFields) {
  for (const char* key : {"face_value", "coupon_rate", "frequency", "issue_date", "maturity_date", "day_count",
                          "currency", "type"}) {
    json j = ValidRequest();
    j["bond"].erase(key);
    ExpectRequestError(j, key);
  }
  json no_bond = ValidRequest();
  no_bond.erase("bond");
  ExpectRequestError(no_bond, "bond");
  json no_settle = ValidRequest();
  no_settle.erase("settlement_date");
  ExpectRequestError(no_settle, "settlement_date");
}

TEST(IoParse, RejectsUnknownFieldsEverywhere) {
  json a = ValidRequest(); a["colour"] = 1; ExpectRequestError(a, "colour");
  json b = ValidRequest(); b["bond"]["coupon"] = 0.05; ExpectRequestError(b, "coupon");  // typo of coupon_rate
  json c = ValidRequest(); c["solver"] = {{"tolerance", 1e-9}}; ExpectRequestError(c, "tolerance");
  json d = ValidRequest(); d.erase("yield"); d["price"] = {{"value", 99}, {"kind", "clean"}, {"x", 1}};
  ExpectRequestError(d, "x");
}

TEST(IoParse, RejectsWrongTypes) {
  json a = ValidRequest(); a["bond"]["face_value"] = "100"; ExpectRequestError(a, "face_value");
  json b = ValidRequest(); b["bond"]["frequency"] = 2.5; ExpectRequestError(b, "frequency");
  json c = ValidRequest(); c["bond"]["frequency"] = "2"; ExpectRequestError(c, "frequency");
  json d = ValidRequest(); d["yield"] = "0.06"; ExpectRequestError(d, "yield");
  json e = ValidRequest(); e["yield"] = nullptr; ExpectRequestError(e, "yield");
  json f = ValidRequest(); f["bond"]["currency"] = 5; ExpectRequestError(f, "currency");
  json g = ValidRequest(); g["bond"] = 5; ExpectRequestError(g, "bond");
  json h = ValidRequest(); h["bond"]["face_value"] = true; ExpectRequestError(h, "face_value");
  json i = ValidRequest(); i["solver"] = {{"max_iterations", 2.5}}; ExpectRequestError(i, "max_iterations");
}

TEST(IoParse, RejectsBadEnumsAndDateShapes) {
  json a = ValidRequest(); a["bond"]["type"] = "floating"; ExpectRequestError(a, "type");
  json b = ValidRequest(); b["bond"]["day_count"] = "30/360"; ExpectRequestError(b, "day_count");
  json c = ValidRequest(); c.erase("yield"); c["price"] = {{"value", 99}, {"kind", "net"}};
  ExpectRequestError(c, "kind");
  for (const char* bad : {"2023-3-15", "15/03/2023", "2023-03-15T00:00", "20230315", "2023-03-1a", "", " 2023-03-15"}) {
    json d = ValidRequest();
    d["settlement_date"] = bad;
    ExpectRequestError(d, "YYYY-MM-DD");
  }
}

TEST(IoParse, YieldXorPrice) {
  json both = ValidRequest();
  both["price"] = {{"value", 99}, {"kind", "clean"}};
  ExpectRequestError(both, "exactly one");
  json neither = ValidRequest();
  neither.erase("yield");
  ExpectRequestError(neither, "exactly one");
}

TEST(IoParse, SyntacticallyValidButCalendarInvalidDateIsLeftToValidation) {
  json j = ValidRequest();
  j["settlement_date"] = "2023-02-29";
  const auto p = ParseOne(j);
  ASSERT_TRUE(p.request.has_value());  // shape is fine; validation::validate_settlement rejects it
  EXPECT_EQ(p.request->settlement.day, 29);
}

TEST(IoParse, OneBadRequestDoesNotHideTheOthers) {
  json bad = ValidRequest();
  bad["bond"].erase("currency");
  auto r = parse_requests(json{{"requests", json::array({ValidRequest(), bad, ValidRequest()})}}.dump());
  ASSERT_TRUE(r.ok());
  ASSERT_EQ(r.value().size(), 3u);
  EXPECT_TRUE(r.value()[0].request.has_value());
  EXPECT_FALSE(r.value()[1].request.has_value());
  EXPECT_TRUE(r.value()[2].request.has_value());
}

TEST(IoParse, NonStringIdIsARequestError) {
  json j = ValidRequest();
  j["id"] = 7;
  ExpectRequestError(j, "id");
}

TEST(IoParse, FatalFileErrors) {
  EXPECT_FALSE(parse_requests("").ok());
  EXPECT_FALSE(parse_requests("{not json").ok());
  EXPECT_FALSE(parse_requests("[]").ok());
  EXPECT_FALSE(parse_requests("42").ok());
  EXPECT_FALSE(parse_requests("{}").ok());
  EXPECT_FALSE(parse_requests(R"({"requests": []})").ok());
  EXPECT_FALSE(parse_requests(R"({"requests": {}})").ok());
  EXPECT_FALSE(parse_requests(R"({"requests": [], "extra": 1})").ok());
  EXPECT_FALSE(parse_requests(R"({"requests": [{"yield": NaN}]})").ok());  // NaN is not JSON
  for (const char* text : {"", "{not json", "[]"}) {
    EXPECT_EQ(parse_requests(text).error().code, yubi::ErrorCode::InvalidInput);
  }
}

// ---------------------------------------------------------------- rendering
TEST(IoRender, RoundsOnlyAtOutputWithDocumentedDecimals) {
  yubi::Evaluation ev;
  ev.id = "x";
  ev.currency = "USD";
  ev.settlement = "2023-03-15";
  ev.cash_flow_count = 4;
  yubi::Price p;
  p.dirty = 98.123456785;       // -> 8 dp: 98.12345679 (half away from zero on the double)
  p.accrued = 0.833333333333;   // -> 0.83333333
  p.clean = 97.290123452;       // -> 97.29012345
  p.w = 0.666666666666666;      // -> 12 dp: 0.666666666667
  ev.price = p;
  ev.yield = 0.06123456789123;  // -> 10 dp: 0.0612345679
  const auto out = json::parse(yubi::io::render_results({ev}));
  const auto& r = out["results"][0];
  EXPECT_EQ(r["status"], "ok");
  EXPECT_NEAR(r["pricing"]["dirty"].get<double>(), 98.12345679, 1e-12);
  EXPECT_NEAR(r["pricing"]["accrued"].get<double>(), 0.83333333, 1e-12);
  EXPECT_NEAR(r["pricing"]["clean"].get<double>(), 97.29012345, 1e-12);
  EXPECT_NEAR(r["pricing"]["w"].get<double>(), 0.666666666667, 1e-15);
  EXPECT_NEAR(r["yield"]["value"].get<double>(), 0.0612345679, 1e-15);
  EXPECT_EQ(r["yield"]["source"], "input");
  EXPECT_EQ(r["cash_flow_count"], 4);
  EXPECT_FALSE(r.contains("solver"));
  EXPECT_EQ(out["summary"]["total"], 1);
  EXPECT_EQ(out["summary"]["ok"], 1);
  EXPECT_EQ(out["summary"]["failed"], 0);
}

TEST(IoRender, AnalyticsBlockIsRoundedToEightDecimalsAndOmittedWhenAbsent) {
  yubi::Evaluation ev;
  ev.id = "a";
  ev.currency = "USD";
  ev.settlement = "2023-03-15";
  ev.price = yubi::Price{};
  ev.yield = 0.05;
  EXPECT_FALSE(json::parse(yubi::io::render_results({ev}))["results"][0].contains("analytics"));
  ev.analytics = yubi::Analytics{1.9272361234567, 1.8711030987654, 4.4849140123456};
  const auto r = json::parse(yubi::io::render_results({ev}))["results"][0];
  EXPECT_NEAR(r["analytics"]["macaulay_duration"].get<double>(), 1.92723612, 1e-12);
  EXPECT_NEAR(r["analytics"]["modified_duration"].get<double>(), 1.8711031, 1e-12);
  EXPECT_NEAR(r["analytics"]["convexity"].get<double>(), 4.48491401, 1e-12);
}

TEST(IoRender, ErrorResultHasCodeAndNoPricing) {
  yubi::Evaluation ev;
  ev.id = "bad";
  ev.error = yubi::EvalError{"MaturedBond", "settlement is on or after maturity"};
  const auto out = json::parse(yubi::io::render_results({ev}));
  const auto& r = out["results"][0];
  EXPECT_EQ(r["status"], "error");
  EXPECT_EQ(r["error"]["code"], "MaturedBond");
  EXPECT_FALSE(r.contains("pricing"));
  EXPECT_EQ(out["summary"]["failed"], 1);
}

TEST(IoRender, KeyOrderIsFixedAndOutputEndsWithNewline) {
  yubi::Evaluation ev;
  ev.id = "x";
  ev.currency = "USD";
  ev.settlement = "2023-03-15";
  ev.price = yubi::Price{};
  ev.yield = 0.05;
  const std::string text = yubi::io::render_results({ev});
  EXPECT_EQ(text.back(), '\n');
  const auto pos = [&](const char* k) { return text.find(k); };
  EXPECT_LT(pos("\"id\""), pos("\"status\""));
  EXPECT_LT(pos("\"status\""), pos("\"currency\""));
  EXPECT_LT(pos("\"cash_flow_count\""), pos("\"pricing\""));
  EXPECT_LT(pos("\"dirty\""), pos("\"accrued\""));
  EXPECT_LT(pos("\"accrued\""), pos("\"clean\""));
  EXPECT_LT(pos("\"results\""), pos("\"summary\""));
}

TEST(IoRender, SolverBlockAppearsWhenSolved) {
  yubi::Evaluation ev;
  ev.id = "s";
  ev.currency = "USD";
  ev.settlement = "2023-03-15";
  ev.price = yubi::Price{};
  ev.yield = 0.05;
  ev.yield_was_solved = true;
  ev.solver.status = yubi::SolverStatus::Converged;
  ev.solver.iterations = 42;
  ev.solver.expansions = 1;
  ev.solver.residual = 1.5e-12;
  const auto out = json::parse(yubi::io::render_results({ev}));
  const auto& r = out["results"][0];
  EXPECT_EQ(r["yield"]["source"], "solved");
  EXPECT_EQ(r["solver"]["status"], "Converged");
  EXPECT_EQ(r["solver"]["iterations"], 42);
  EXPECT_EQ(r["solver"]["expansions"], 1);
  EXPECT_NEAR(r["solver"]["residual"].get<double>(), 1.5e-12, 1e-24);
}
