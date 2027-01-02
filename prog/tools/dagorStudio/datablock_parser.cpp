#include "datablock_parser.h"

#include <cctype>
#include <fstream>
#include <sstream>

namespace {
class Parser {
public:
  Parser(const std::string &source, std::string &error)
      : source_(source), error_(error) {}

  bool parse(DataBlockDocument &document) {
    DataBlockNode root;
    root.name = "Root";
    skip_space();
    while (!end()) {
      const int item_line = line_;
      std::string name;
      if (!read_name(name)) return false;
      skip_space();
      if (peek() == '{') {
        DataBlockNode block;
        block.name = std::move(name);
        block.line = item_line;
        take();
        if (!parse_contents(block)) return false;
        root.children.push_back(std::move(block));
      } else if (peek() == ':') {
        take();
        std::string type;
        while (!end() && peek() != '=' && !std::isspace(static_cast<unsigned char>(peek()))) type += take();
        skip_space();
        if (peek() != '=') return fail("expected '=' after typed parameter '" + name + "'");
        take();
        DataBlockValue value{name, type, {}, item_line};
        if (!read_value(value.value)) return false;
        root.values.push_back(std::move(value));
      } else if (peek() == '=') {
        take();
        DataBlockValue value{name, "", {}, item_line};
        if (!read_value(value.value)) return false;
        root.values.push_back(std::move(value));
      } else return fail("expected '{' or ':' after '" + name + "'");
      skip_space();
      if (!error_.empty()) return false;
    }
    if (!error_.empty()) return false;
    document.blocks = std::move(root.children);
    if (!root.values.empty()) document.blocks.insert(document.blocks.begin(), std::move(root));
    return true;
  }

private:
  const std::string &source_;
  std::string &error_;
  size_t at_ = 0;
  int line_ = 1;

  bool end() const { return at_ >= source_.size(); }
  char peek() const { return end() ? '\0' : source_[at_]; }
  char take() {
    if (end()) return '\0';
    char value = source_[at_++];
    if (value == '\n') ++line_;
    return value;
  }
  bool fail(const std::string &message) {
    error_ = "line " + std::to_string(line_) + ": " + message;
    return false;
  }
  void skip_space() {
    for (;;) {
      while (std::isspace(static_cast<unsigned char>(peek()))) take();
      if (peek() == '/' && at_ + 1 < source_.size() && source_[at_ + 1] == '/') {
        while (!end() && take() != '\n') {}
        continue;
      }
      if (peek() == '/' && at_ + 1 < source_.size() && source_[at_ + 1] == '*') {
        take(); take();
        while (!end() && !(peek() == '*' && at_ + 1 < source_.size() && source_[at_ + 1] == '/')) take();
        if (end()) { fail("unterminated block comment"); return; }
        take(); take();
        continue;
      }
      break;
    }
  }
  bool read_name(std::string &name) {
    skip_space();
    if (peek() == '"') {
      take();
      while (!end() && peek() != '"') {
        if (peek() == '\\' && at_ + 1 < source_.size()) { take(); name += take(); }
        else name += take();
      }
      if (peek() != '"') return fail("unterminated quoted name");
      take();
      return !name.empty() || fail("empty name");
    }
    while (!end()) {
      char c = peek();
      if (std::isspace(static_cast<unsigned char>(c)) || c == '{' || c == '}' || c == '=' || c == ';' || c == ':') break;
      name += take();
    }
    return !name.empty() || fail("expected a block or parameter name");
  }
  bool read_value(std::string &value) {
    skip_space();
    bool quoted = false;
    int square = 0, round = 0;
    while (!end()) {
      char c = peek();
      if (c == '"') quoted = !quoted;
      if (!quoted) {
        if (c == '[') ++square;
        if (c == ']') --square;
        if (c == '(') ++round;
        if (c == ')') --round;
        if (square <= 0 && round <= 0 && (c == ';' || c == '\n' || c == '}' || c == '\r')) break;
        if (c == '/' && at_ + 1 < source_.size() && source_[at_ + 1] == '/') break;
      }
      if (c == '\\' && quoted && at_ + 1 < source_.size()) { value += take(); value += take(); }
      else value += take();
    }
    while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) value.pop_back();
    if (quoted || square != 0 || round != 0) return fail("unterminated string or value group");
    if (peek() == ';') take();
    return !value.empty() || fail("expected a value");
  }
  bool parse_contents(DataBlockNode &block) {
    skip_space();
    while (!end() && peek() != '}') {
      const int item_line = line_;
      std::string name;
      if (!read_name(name)) return false;
      skip_space();
      if (peek() == '{') {
        DataBlockNode child;
        child.name = std::move(name);
        child.line = item_line;
        take();
        if (!parse_contents(child)) return false;
        block.children.push_back(std::move(child));
      } else if (peek() == ':') {
        take();
        std::string type;
        while (!end() && peek() != '=' && !std::isspace(static_cast<unsigned char>(peek()))) type += take();
        skip_space();
        if (peek() != '=') return fail("expected '=' after typed parameter '" + name + "'");
        take();
        DataBlockValue value{name, type, {}, item_line};
        if (!read_value(value.value)) return false;
        block.values.push_back(std::move(value));
      } else if (peek() == '=') {
        take();
        DataBlockValue value{name, "", {}, item_line};
        if (!read_value(value.value)) return false;
        block.values.push_back(std::move(value));
      } else return fail("expected '{' or ':' after '" + name + "'");
      skip_space();
    }
    if (peek() != '}') return fail("missing '}' for block '" + block.name + "'");
    take();
    return true;
  }
};
}

bool parse_data_block(const std::string &source, DataBlockDocument &document,
                      std::string &error) {
  document = {};
  error.clear();
  return Parser(source, error).parse(document);
}

bool load_data_block(const std::string &path, DataBlockDocument &document,
                     std::string &error) {
  std::ifstream input(path, std::ios::binary);
  if (!input) { error = "cannot open " + path; return false; }
  std::ostringstream contents;
  contents << input.rdbuf();
  return parse_data_block(contents.str(), document, error);
}
