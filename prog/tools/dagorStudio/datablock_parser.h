#pragma once

#include <string>
#include <vector>

struct DataBlockValue {
  std::string name;
  std::string type;
  std::string value;
  int line = 1;
};

struct DataBlockNode {
  std::string name;
  int line = 1;
  std::vector<DataBlockValue> values;
  std::vector<DataBlockNode> children;
};

struct DataBlockDocument {
  std::vector<DataBlockNode> blocks;
};

bool parse_data_block(const std::string &source, DataBlockDocument &document,
                      std::string &error);
bool load_data_block(const std::string &path, DataBlockDocument &document,
                     std::string &error);
