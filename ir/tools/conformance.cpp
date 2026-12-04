// o2i-ir-conformance FILE.jsonl...: runs the IR conformance vectors (section 8.4).
//
// A "donor" record holds the donor IR and words of a contact entry (3.5.1),
// an "ir" record the IR of the records after it. A "case" record is a
// transcription at width 1, a "syllables" record the written syllables of one
// word, and a "syllable_text" record the syllabified text with the stressed
// syllable of each word. Exit status 1 when a record fails or none ran.
#include <chrono>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "impl.hpp"
#include "json.hpp"
#include "utf.hpp"

using namespace o2i::ir;

namespace {

S cps(const Value& list) {
  S out;
  for (size_t k = 0; k < list.size(); ++k) out += static_cast<char32_t>(list[k].num());
  return out;
}

std::string show(const S& s) {
  std::string out;
  for (size_t k = 0; k < s.size(); ++k) out += (k ? " " : "") + std::to_string(static_cast<uint32_t>(s[k]));
  return out;
}

struct Tally {
  long in = 0, pass = 0;
  void add(bool ok) {
    ++in;
    pass += ok;
  }
  std::string text() const {
    return "N in " + std::to_string(in) + ", N pass " + std::to_string(pass) + ", N fail " + std::to_string(in - pass);
  }
};

constexpr int SHOWN_FAILURES = 5;

}  // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::cerr << "usage: o2i-ir-conformance FILE.jsonl...\n";
    return 2;
  }
  auto t0 = std::chrono::steady_clock::now();
  Tally total;
  std::map<std::string, Tally> by_kind;
  int files = 0;
  for (int a = 1; a < argc; ++a) {
    std::ifstream in(argv[a], std::ios::binary);
    if (!in) {
      std::cerr << "cannot read " << argv[a] << "\n";
      return 2;
    }
    ++files;
    Tally tally;
    int shown = 0;
    bool contact = false;
    Donors donors;
    std::unique_ptr<Interpreter> it;
    std::string load_error;
    std::string line;
    while (std::getline(in, line)) {
      if (line.empty()) continue;
      Value rec = parse_json(line);
      const Value& kind = rec.get("kind");
      if (kind.is("donor")) {
        contact = true;
        auto donor_it = std::make_shared<Interpreter>(std::make_unique<Impl>(rec.get("ir"), Donors{}));
        Donor d{donor_it, {}};
        const Value& words = rec.get("words");
        for (size_t k = 0; k < words.size(); ++k) d.words[to_utf8(cps(words[k][0]))] = to_utf8(cps(words[k][1]));
        donors[to_utf8(rec.get("lang").text())] = std::move(d);
        continue;
      }
      if (kind.is("ir")) {
        it.reset();
        load_error.clear();
        try {
          it = std::make_unique<Interpreter>(std::make_unique<Impl>(rec.get("ir"), donors));
        } catch (const std::exception& e) {
          load_error = e.what();
        }
        continue;
      }
      S input = cps(rec.get("input"));
      std::string label = kind.is("syllables") ? "syllables" : kind.is("syllable_text") ? "syllable_text" : "case";
      bool expect_error = !rec.get("expect_error").null();
      if (expect_error) label = "error case";
      bool ok = false;
      std::string got, error;
      try {
        if (!it) throw Error(load_error);
        if (!kind.is("case") && !kind.is("syllables") && !kind.is("syllable_text")) throw Error("unknown record kind");
        if (!expect_error && rec.get("expect").null()) throw Error("the record has no expect");
        if (kind.is("syllables")) {
          std::vector<S> sylls = it->syllables(input);
          const Value& expect = rec.get("expect");
          ok = sylls.size() == expect.size();
          for (size_t k = 0; ok && k < sylls.size(); ++k) ok = sylls[k] == cps(expect[k]);
          for (size_t k = 0; k < sylls.size(); ++k) got += (k ? " | " : "") + show(sylls[k]);
        } else if (kind.is("syllable_text")) {
          std::string mode = rec.get("mode").null() ? "written" : to_utf8(rec.get("mode").text());
          auto [text, stressed] = it->syllabify_text(input, mode);
          const Value& want = rec.get("stressed");
          ok = text == cps(rec.get("expect")) && stressed.size() == want.size();
          for (size_t k = 0; ok && k < stressed.size(); ++k) ok = stressed[k] == want[k].num();
          got = show(text) + " |";
          for (int s : stressed) got += " " + std::to_string(s);
        } else {
          S out = it->transcribe(input, 1);
          ok = out == cps(rec.get("expect"));
          got = show(out);
        }
        if (expect_error) ok = false;
      } catch (const std::exception& e) {
        error = e.what();
        ok = expect_error && error.find(to_utf8(rec.get("expect_error").text())) != std::string::npos;
      }
      tally.add(ok);
      by_kind[label].add(ok);
      if (contact) by_kind["contact file"].add(ok);
      if (!ok && shown++ < SHOWN_FAILURES) {
        std::string want;
        if (expect_error) {
          want = "error containing \"" + to_utf8(rec.get("expect_error").text()) + "\"";
        } else if (kind.is("syllables")) {
          for (size_t k = 0; k < rec.get("expect").size(); ++k) want += (k ? " | " : "") + show(cps(rec.get("expect")[k]));
        } else {
          want = show(cps(rec.get("expect")));
          if (kind.is("syllable_text")) {
            want += " |";
            for (size_t k = 0; k < rec.get("stressed").size(); ++k) want += " " + std::to_string(rec.get("stressed")[k].num());
          }
        }
        std::cout << "  FAIL " << argv[a] << " " << label << " " << tally.in << ": input [" << show(input) << "] got "
                  << (error.empty() ? "[" + got + "]" : "error " + error) << " expected [" << want << "]\n";
      }
    }
    std::cout << argv[a] << ": " << tally.text() << "\n";
    total.in += tally.in;
    total.pass += tally.pass;
  }
  double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  for (const auto& [kind, t] : by_kind) std::cout << "kind " << kind << ": " << t.text() << "\n";
  std::cout << "total: files " << files << ", " << total.text() << " (" << secs << " s)\n";
  return (total.in > 0 && total.pass == total.in) ? 0 : 1;
}
