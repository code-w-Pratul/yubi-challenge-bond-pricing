// yubi_cli: reads a JSON file of pricing requests, prints result JSON to stdout.
//
// Usage:   yubi_cli <input.json>
// Exit codes:
//   0  every request was priced successfully
//   1  the file was read and results were printed, but at least one request failed
//      (invalid request, validation error, or solver failure; see each result's "error")
//   2  fatal: wrong usage, unreadable file, or invalid top-level JSON (nothing priced;
//      message on stderr)
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "yubi/engine/engine.hpp"
#include "yubi/io/json_io.hpp"

int main(int argc, char** argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: %s <input.json>\n", argc > 0 ? argv[0] : "yubi_cli");
    return 2;
  }
  std::ifstream in(argv[1], std::ios::binary);
  if (!in) {
    std::fprintf(stderr, "error: cannot open input file '%s'\n", argv[1]);
    return 2;
  }
  std::stringstream buffer;
  buffer << in.rdbuf();

  const auto parsed = yubi::io::parse_requests(buffer.str());
  if (!parsed.ok()) {
    std::fprintf(stderr, "error: %s\n", parsed.error().message.c_str());
    return 2;
  }

  std::vector<yubi::Evaluation> results;
  results.reserve(parsed.value().size());
  bool any_failed = false;
  for (const auto& pr : parsed.value()) {
    if (pr.request) {
      results.push_back(yubi::evaluate(*pr.request));
    } else {
      yubi::Evaluation ev;
      ev.id = pr.id;
      ev.error = pr.error;
      results.push_back(std::move(ev));
    }
    if (results.back().error) any_failed = true;
  }

  std::cout << yubi::io::render_results(results);
  return any_failed ? 1 : 0;
}
