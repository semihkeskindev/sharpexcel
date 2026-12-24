// Interpreting text typed by the user as a number, date, percentage or amount of money.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sharpexcel/number_format.hpp"

namespace sharpexcel::detail {

struct ParsedInput {
    double value = 0;
    std::string format;  ///< number format that suits the input; empty for a plain number
};

/// options: separators and (unless the language is English) day/month order
std::optional<ParsedInput> parseInput(std::string_view text, const FormatOptions& options, bool dates = true);

/// "true"/"false" and their names in the given language ("WAHR"/"FALSCH"); case does not matter.
std::optional<bool> parseBoolean(std::string_view text, std::string_view language);

/// "00123" and numbers longer than 15 digits are identifiers; converting them to numbers would damage them.
bool looksLikeCode(std::string_view text) noexcept;

bool hasWildcard(std::string_view pattern) noexcept;

/// Case-insensitive pattern with the wildcards * and ?. ~ makes the next wildcard literal.
/// The pattern is parsed once and can be compared with hundreds of thousands of cells.
class Wildcard {
public:
    explicit Wildcard(std::string_view pattern);
    /// Does the whole text match the pattern?
    bool matches(std::string_view text) const;
    /// First place the pattern matches, starting at the (character) position from; npos if none.
    std::size_t search(std::string_view text, std::size_t from) const;
    static constexpr std::size_t npos = static_cast<std::size_t>(-1);

private:
    static constexpr char32_t kAny = 0xFFFFFFFF;  ///< '?'
    static std::u32string fold(std::string_view text);
    static bool fits(const std::u32string& part, const std::u32string& text, std::size_t at) noexcept;
    static std::size_t locate(const std::u32string& part, const std::u32string& text, std::size_t from);
    std::vector<std::u32string> parts_;  ///< the parts between the '*' signs
};

}  // namespace sharpexcel::detail
