// An interpreter of the orthography2ipa IR v1 (docs/ir/o2i-ir-v1.md).
// It reads one canonical IR document and turns text into IPA. All language
// data comes from the IR.
#pragma once

#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace o2i::ir {

class Impl;
class Interpreter;

// An error of the IR or of the interpreter; the message text is the
// reference interpreter's.
class Error : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

// The donor of a contact entry (section 3.5.1): its interpreter and its
// word map (key -> IPA, UTF-8), by donor code.
struct Donor {
  std::shared_ptr<const Interpreter> interpreter;
  std::map<std::string, std::string> words;
};
using Donors = std::map<std::string, Donor>;

class Interpreter {
 public:
  explicit Interpreter(const std::string& ir_json, const Donors& donors = {});
  // Takes a built interpreter state (src/impl.hpp).
  explicit Interpreter(std::unique_ptr<Impl> impl);
  ~Interpreter();
  Interpreter(const Interpreter&) = delete;
  Interpreter& operator=(const Interpreter&) = delete;

  std::string transcribe(const std::string& utf8_text, int width = 1) const;
  // The chars of the unknown and digit tokens of the text: what the transcription drops.
  std::vector<std::string> unmapped(const std::string& utf8_text) const;
  // Run-time lexicon pairs (word, IPA); keys are lowercase NFC, a later pair wins.
  void set_lexicon(const std::vector<std::pair<std::string, std::string>>& entries);
  // The written syllables of one word (S5).
  std::vector<std::string> syllables(const std::string& word) const;
  // The prepared text with "." between syllables, and the 0-based stressed
  // syllable of each word (-1: no stress). mode is "written" or "phonological".
  std::pair<std::string, std::vector<int>> syllabify_text(const std::string& text,
                                                          const std::string& mode = "written") const;

  // The same entries on codepoint arrays.
  std::u32string transcribe(const std::u32string& text, int width = 1) const;
  std::vector<std::u32string> syllables(const std::u32string& word) const;
  std::pair<std::u32string, std::vector<int>> syllabify_text(const std::u32string& text,
                                                             const std::string& mode = "written") const;

  const Impl& impl() const { return *impl_; }

 private:
  std::unique_ptr<Impl> impl_;
};

}  // namespace o2i::ir
