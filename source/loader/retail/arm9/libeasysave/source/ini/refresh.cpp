// libeasysave

/*
MIT License

Copyright (c) 2019 Jonathan Archer

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#include "easysave/ini.hpp"

using namespace easysave;

static std::string trimmed(const std::string &text) {
  const size_t start = text.find_first_not_of(' ');
  return start == std::string::npos ? "" : text.substr(start, text.find_last_not_of(' ') + 1 - start);
}

/// Reloads INI file contents from disk. Returns non-zero on fail.
size_t ini::refresh() {
  FILE *file = fopen(m_filename.c_str(), "r");

  if (!file)
    return 1;

  // Clear out our variables
  m_sections.clear();
  m_keys.clear();

  // Default section
  m_sections.push_back("default");
  int index = m_sections.size() - 1;

  // Loop through every line. No settings file has more than this of anything:
  // another file of that name must not take all the memory, or minutes
  enum { Bytes = 0x20000, Line = 0x1000, Sections = 256, Keys = 4096 };
  std::vector<char> cline(Line);
  size_t bytes = 0;
  bool cut = false;
  while (bytes < Bytes && m_sections.size() < Sections && m_keys.size() < Keys && fgets(cline.data(), Line, file)) {
    std::string line(cline.data());
    bytes += line.empty() ? Line : line.size();
    // What is left of a line that is too long
    const bool rest = cut;
    cut = line.empty() || line[line.size() - 1] != '\n';
    if (rest)
      continue;
    // Ensure there is no carriage return or line feed
    line = line.substr(0, line.find_last_not_of("\r\n") + 1);

    // Ignore if comment
    if (line.empty() || line[0] == ';')
      continue;

    // Check if section
    if (line[0] == '[' && line.find(']') != std::string::npos) {
      // Append if not a duplicate
      const std::string name = line.substr(1, line.find(']') - 1);
      bool is_duplicate = false;
      for (size_t i = 0; i < m_sections.size(); i++)
        if (m_sections[i] == name) {
          is_duplicate = true;
          index = i;
        }
      // Otherwise add
      if (!is_duplicate) {
        m_sections.push_back(name);
        index = m_sections.size() - 1;
      }
    }

    // Check if valid key, then append if it is
    if (line.find('=') != std::string::npos) {
      // Without leading and trailing whitespace
      const size_t at = line.find('=');
      m_keys.push_back((m_ini_key_t){index, trimmed(line.substr(0, at)), trimmed(line.substr(at + 1))});
    }
  }

  fclose(file);
  return 0;
}