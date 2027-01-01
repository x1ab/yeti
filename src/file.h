// Copyright 2015 Google Inc. All rights reserved
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef FILE_H_
#define FILE_H_

#include <stdint.h>

#include <string>
#include <unordered_map>
#include <vector>

struct Stmt;

class Makefile {
 public:
  explicit Makefile(const std::string& filename);

  const std::string& buf() const { return buf_; }
  const std::string& filename() const { return filename_; }

  // The statements of the lines read so far, for when it's included again. The
  // same line can mean something else then, so the key is its position and how
  // it was read. These are never deleted, as variables and rules use them, too.
  typedef std::unordered_map<size_t, std::vector<Stmt*>> ParsedLines;
  ParsedLines* parsed_lines() const { return &parsed_lines_; }

  bool Exists() const { return exists_; }
  double mtime() const { return mtime_; }

 private:
  std::string buf_;
  double mtime_;
  std::string filename_;
  bool exists_;
  mutable ParsedLines parsed_lines_;
};

#endif  // FILE_H_
