#include "catalog_loader.h"

#include <cctype>
#include <cstdlib>
#include <map>
#include <sstream>

namespace convoy {
namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string strip_comment(const std::string& s) {
    const size_t semi = s.find(';');
    if (semi != std::string::npos) return trim(s.substr(0, semi));
    return trim(s);
}

uint64_t parse_hex64(const std::string& s) {
    const std::string t = trim(s);
    if (t.empty()) return 0;
    return std::strtoull(t.c_str(), nullptr, 0);
}

} // namespace

size_t parse_custom_catalog_txt(const std::string& text, std::vector<CustomCatalogEntry>& out) {
    out.clear();
    std::map<std::string, size_t> count_by_cat;
    std::istringstream is(text);
    std::string line;
    while (std::getline(is, line)) {
        const std::string s = strip_comment(line);
        if (s.empty() || s.front() == '#') continue;

        const size_t p1 = s.find('|');
        if (p1 == std::string::npos) continue;
        const size_t p2 = s.find('|', p1 + 1);

        CustomCatalogEntry e;
        e.category = trim(s.substr(0, p1));
        if (e.category.empty()) e.category = "Other";
        if (p2 == std::string::npos) {
            e.model_name = trim(s.substr(p1 + 1));
            e.key = 0;
        } else {
            e.model_name = trim(s.substr(p1 + 1, p2 - p1 - 1));
            e.key = parse_hex64(s.substr(p2 + 1));
        }
        if (e.model_name.empty()) continue;

        size_t& cat_count = count_by_cat[e.category];
        if (cat_count >= kMaxCustomEntries) continue;
        ++cat_count;
        out.push_back(std::move(e));
    }
    return out.size();
}

} // namespace convoy
