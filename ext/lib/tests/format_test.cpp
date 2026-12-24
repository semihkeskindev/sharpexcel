// Number formats, dates, addresses and the interpretation of user input.
#include "check.hpp"
#include "core/input.hpp"

using namespace sharpexcel;

namespace { const FormatOptions kGerman = FormatOptions::forLanguage("de"); }

TEST(addresses) {
    EQUAL(columnLetter(1), "A");
    EQUAL(columnLetter(26), "Z");
    EQUAL(columnLetter(27), "AA");
    EQUAL(columnLetter(16384), "XFD");
    for (std::uint32_t c = 1; c <= kMaxColumn; ++c) {
        if (columnIndex(columnLetter(c)) != c) EQUAL(columnIndex(columnLetter(c)), c);
    }
    THROWS(columnIndex("XFE"), Exception);
    THROWS(columnIndex(""), Exception);
    EQUAL(CellAddress::parse("$B$7").toString(), "B7");
    THROWS(CellAddress::parse("B0"), Exception);
    THROWS(CellAddress::parse("A1048577"), Exception);
    EQUAL(CellRange::parse("C5:A1").toString(), "A1:C5");
    CHECK(CellRange::parse("B:D").isWholeColumns());
    CHECK(CellRange::parse("2:4").isWholeRows());
    EQUAL(CellRange::parse("A1:C3").intersection(CellRange::parse("B2:D9"))->toString(), "B2:C3");
    EQUAL(quoteSheetName("Sales 2026"), "'Sales 2026'");
    EQUAL(quoteSheetName("Ann's"), "'Ann''s'");
    EQUAL(quoteSheetName("Data"), "Data");
    EQUAL(quoteSheetName("A1"), "'A1'");
    EQUAL(splitSheetReference("'Ann''s'!B2").first, "Ann's");
}

TEST(unusual_number_formats) {
    const struct {
        double value;
        const char* code;
        const char* expected;
    } cases[] = {{5, "[0", "[5"}, {5, ",0", ",5"}, {1.25, "0.0.0", "1.2.5"}, {5, ".", "."}, {5, "x/0", "x/5"},
        {5, "E+0", "E+5"}, {5, "0\\", "5"}, {5, "0_", "5"}, {12.5, "0.0%%", "125000.0%%"}, {5, ";;;", ""},
        {-5, "0;", ""}, {0, "0;0;", ""},
        // Fractions
        {0.25, "# ?\?/100", " 25/100"}, {0.5, "# ?/10", " 5/10"}, {0.25, "?/4\" l\"", "1/4 l"}, {0.1, "# ?/?", " 1/9"},
        {0.96, "# ?/?", "1    "}, {0, "# ?/?", "0    "}, {3, "# ?/?", "3    "}, {0.5, "# 00/00", " 01/02"},
        {0.5, "# #/#", " 1/2"}, {1234.5, "#,##0 ?/?", "1,234 1/2"}, {0.333, "?\?/?\?", " 1/3 "},
        // Conditions
        {5, "[=5]\"five\";0", "five"}, {5, "[>=5]\"five or more\";0", "five or more"},
        {4, "[<>5]\"not five\";0", "not five"}, {5, "[<>5]\"not five\";0", "5"}, {5, "[<=5]\"small\";0", "small"},
        {5, "[>100]\"a\";[>50]\"b\"", "b"}, {5, "[>100]\"a\"", "5"}, {-5, "[>=100]0;0", "-5"}, {-5, "[>0]0;0", "5"},
        {-1234.5, "General;General", "1234.5"}, {-5, "General\"x\"", "-5x"},
        // Dates
        {0.75, "h:mm a/p", "6:00 p"}, {0.25, "h:mm A/P", "6:00 A"}, {0.5, "AM/PM", "PM"}, {46015, "yyyy0", "20250"},
        {46015, "yyyy#?", "2025"}, {46015, "yyyy,mm", "2025,12"}, {46015, "yyyy/mm.dd", "2025/12.24"},
        {46015, "mmmmm", "D"}, {46015, "bbbb", "2568"}, {1.5, "[ss]", "129600"}, {1.5, "[mm]:ss", "2160:00"},
        {60, "d.m.yyyy", "29.2.1900"}, {-1, "yyyy", "########"}, {2958466, "yyyy", "########"}};
    for (const auto& c : cases)
        check::equal(__FILE__, __LINE__, c.code, NumberFormat::toText(c.value, c.code), c.expected);
    CHECK(NumberFormat::format(5, "[Color5]0").color == Color::blue());
    CHECK(NumberFormat::format(5, "[Color 3]0").color == Color::red());
    CHECK(!NumberFormat::format(5, "[Color57]0").color);
    Formula formula("1+1");
    formula.cached = 2.0;
    EQUAL(NumberFormat::format(CellValue(formula), "0.0").text, "2.0");
    EQUAL(NumberFormat::toText(46015, "mmmmm", FormatOptions::forLanguage("ru")), "д");
}

TEST(number_formats) {
    const struct {
        double value;
        const char* code;
        const char* expected;
    } cases[] = {{1234.5, "0", "1235"}, {1234.5, "#,##0.00", "1,234.50"}, {-1234.5, "#,##0.00", "-1,234.50"},
        {0.5, "#.##", ".5"}, {5, "#.##", "5."}, {0, "#", ""}, {12, "0000", "0012"}, {1234567.891, "#,##0,", "1,235"},
        {1234567.891, "0.0,,\"M\"", "1.2M"}, {0.1234, "0.00%", "12.34%"}, {1.005, "0.00", "1.01"},
        {2.675, "0.00", "2.68"}, {12345, "0.00E+00", "1.23E+04"}, {0.00012345, "0.00E+00", "1.23E-04"},
        {12345, "##0.0E+0", "12.3E+3"}, {999999, "0.0E+0", "1.0E+6"}, {5.25, "# ?/?", "5 1/4"}, {0.5, "# ?/?", " 1/2"},
        {1.5, "?/?", "3/2"}, {0.375, "# ?/8", " 3/8"}, {5, "0;-0;\"zero\"", "5"}, {0, "0;-0;\"zero\"", "zero"},
        {-5, "0;(0)", "(5)"}, {-5, "[Red]0", "-5"}, {5, "[<10]\"few\";\"many\"", "few"},
        {70, "[>100]\"many\";[>50]\"some\";\"few\"", "some"}, {5551234567, "(000) 000-0000", "(555) 123-4567"},
        {1234.5, "_(* #,##0.00_);_(* \\(#,##0.00\\);_(* \"-\"??_);_(@_)", " 1,234.50 "}, {3, "0\" pcs\"", "3 pcs"},
        {1.5, "0.0??", "1.5  "}, {3.14159265358979, "General", "3.141592654"},
        {1234567.891234, "General", "1234567.891"}, {123456789012.0, "General", "1.23457E+11"},
        {0.00001234, "General", "1.234E-05"}, {0.1 + 0.2, "General", "0.3"}, {1e20, "General", "1E+20"},
        {5, "General\" kg\"", "5 kg"}};
    for (const auto& c : cases)
        check::equal(__FILE__, __LINE__, c.code, NumberFormat::toText(c.value, c.code), c.expected);
    EQUAL(NumberFormat::toText(1234.5, NumberFormat::CurrencyEur, kGerman), "1.234,50 €");
    EQUAL(NumberFormat::format("abc", "0;0;0;\"<\"@\">\"").text, "<abc>");
    EQUAL(NumberFormat::format(true, "0.00").text, "TRUE");
    CHECK(NumberFormat::format(-5, "0;[Red]-0").color == Color("FFFF0000"));
    EQUAL(NumberFormat::format(true, "General", kGerman).text, "WAHR");
    EQUAL(NumberFormat::format(ErrorCode::Value, "General", kGerman).text, "#WERT!");
}

TEST(date_formats) {
    const double d = Date::toSerial(2026, 12, 23, 14, 5, 9);
    const struct {
        double value;
        const char* code;
        const char* expected;
    } cases[] = {{d, "dd.mm.yyyy", "23.12.2026"}, {d, "yyyy-mm-dd hh:mm:ss", "2026-12-23 14:05:09"},
        {d, "d mmmm yyyy, dddd", "23 December 2026, Wednesday"},
        {d, "[$-407]d mmmm yyyy, dddd", "23 Dezember 2026, Mittwoch"}, {d, "[$-tr-TR]d mmm ddd", "23 Ara Çar"},
        {d, "[$-416]mmmm", "dezembro"}, {d, "[$-FC19]mmmm", "декабрь"}, {d, "[$-7F]mmmm", "December"},
        {d, "h:mm AM/PM", "2:05 PM"}, {d, "mm/dd/yy", "12/23/26"}, {d, "hh\"h\" mm\"min\"", "14h 05min"},
        {1.5, "[h]:mm:ss", "36:00:00"}, {1.5, "[mm]:ss", "2160:00"}, {0.999999, "h:mm:ss", "0:00:00"},
        {60, "yyyy-mm-dd", "1900-02-29"}, {61, "yyyy-mm-dd", "1900-03-01"}, {2958465, "yyyy-mm-dd", "9999-12-31"}};
    for (const auto& c : cases)
        check::equal(__FILE__, __LINE__, c.code, NumberFormat::toText(c.value, c.code), c.expected);
    EQUAL(NumberFormat::toText(d, "d mmmm dddd", kGerman), "23 Dezember Mittwoch");
    CHECK(NumberFormat::isDate("dd.mm.yyyy"));
    CHECK(NumberFormat::isDate("[h]:mm"));
    CHECK(!NumberFormat::isDate("#,##0.00 \"dm\""));
    CHECK(!NumberFormat::isDate("[Red]0.00"));
}

TEST(dates) {
    EQUAL(Date::toSerial(2026, 14, 1), Date::toSerial(2027, 2, 1));
    EQUAL(Date::weekday(Date::toSerial(2026, 12, 23)), 4);
    EQUAL(Date::fromTimestamp(0), 25569);
    EQUAL(Date::toTimestamp(25569.5), 43200);
    EQUAL(Date::toSerial(1904, 1, 2, 0, 0, 0, true), 1);
    // Round trip for every day Excel knows (60: the fictitious 29 February 1900).
    for (int serial = 1; serial <= 2958465; ++serial) {
        if (serial != 60 && Date::toSerial(Date::fromSerial(serial)) != serial) {
            EQUAL(Date::toSerial(Date::fromSerial(serial)), serial);
            break;
        }
    }
    const double day = Date::toSerial(2026, 12, 23);
    for (const char* s :
        {"2026-12-23", "23.12.2026", "12/23/2026", "23/12/2026", "Dec 23, 2026", "23-Dec-26", "23 december 2026"}) {
        const auto parsed = Date::parse(s);
        CHECK(parsed.has_value());
        if (parsed) check::equal(__FILE__, __LINE__, s, *parsed, day);
    }
    for (const auto& [language, s] : {std::pair("de", "23. Dezember 2026"), std::pair("de", "23. Dec. 2026"),
             std::pair("fr-FR", "23 déc. 2026"), std::pair("tr", "23 aralık 2026")}) {
        const auto parsed = Date::parse(s, true, false, language);
        CHECK(parsed.has_value());
        if (parsed) check::equal(__FILE__, __LINE__, s, *parsed, day);
        CHECK(std::string(s).find("Dec") != std::string::npos || !Date::parse(s).has_value());
    }
    EQUAL(*Date::parse("Dec 2026"), Date::toSerial(2026, 12, 1) * 1.0);
    EQUAL(*Date::parse("2026 Dec"), Date::toSerial(2026, 12, 1));
    EQUAL(*Date::parse("24 Dec"), Date::toSerial(Date::fromSerial(Date::now()).year, 12, 24));
    EQUAL(*Date::parse("2 PM"), 14.0 / 24);
    EQUAL(*Date::parse("12 am"), 0);
    EQUAL(*Date::parse("24.12.26 12:30:15Z"), Date::toSerial(2026, 12, 24, 12, 30, 15));
    EQUAL(*Date::parse("1.2.31"), Date::toSerial(1931, 2, 1));
    // Half a millisecond before midnight is midnight.
    EQUAL(Date::fromSerial(46379.99999999999).day, 24);
    EQUAL(Date::fromSerial(46379.99999999999).hour, 0);
    EQUAL(*Date::parse("3/4/2026"), Date::toSerial(2026, 3, 4));
    EQUAL(*Date::parse("3/4/2026", true), Date::toSerial(2026, 4, 3));
    NEAR(*Date::parse("2:30 PM"), 14.5 / 24);
    for (const char* s : {"abc", "12", "1.5", "32.01.2026", "2026-13-01", "1.2.3.4", "29.02.2025", "12:99"})
        CHECK(!Date::parse(s).has_value());
}

TEST(input_parsing) {
    const struct {
        const char* text;
        double value;
        const char* format;
    } cases[] = {{"1.250,50", 1250.5, "#,##0.00"}, {"%12,5", 0.125, "0.00%"}, {"12,5%", 0.125, "0.00%"},
        {"1250", 1250, ""}, {"-3,5", -3.5, ""}, {"23.12.2026", 46379, "dd.mm.yyyy"}, {"14:30", 14.5 / 24, "hh:mm"}};
    for (const auto& c : cases) {
        const auto r = detail::parseInput(c.text, kGerman);
        CHECK(r.has_value());
        if (!r) continue;
        check::near(__FILE__, __LINE__, c.text, r->value, c.value, 1e-9);
        check::equal(__FILE__, __LINE__, c.text, r->format, c.format);
    }
    const FormatOptions english;
    const struct {
        const FormatOptions& options;
        const char* text;
        double value;
        const char* format;
    } others[] = {{english, "(1,250.50)", -1250.5, "#,##0.00"}, {english, "(5)", -5, ""},
        {english, "1 3/4", 1.75, "# ?/?"}, {english, "-2 5/16", -2.3125, "# ?\?/?\?"},
        {english, "1.5e3", 1500, "0.00E+00"}, {english, "$1,250", 1250, "\"$\"#,##0"},
        {english, "-$5.25", -5.25, "\"$\"#,##0.00"}, {english, "$-5", -5, "\"$\"#,##0"}, {english, "50%", 0.5, "0%"},
        {english, "1/23/25", 45680, "m/d/yyyy"}, {english, "2025-01-23", 45680, "yyyy-mm-dd"},
        {english, "23.1.25", 45680, "dd.mm.yyyy"}, {english, "23-1-2025", 45680, "dd-mm-yyyy"},
        {english, "Jan 23, 2025", 45680, "d mmm yyyy"}, {english, "2 PM", 14.0 / 24, "hh:mm"},
        {english, "1:02:03", 3723.0 / 86400, "hh:mm:ss"},
        {english, "2025-01-23 14:30", 45680 + 14.5 / 24, "yyyy-mm-dd hh:mm"}, {kGerman, "1,5e3", 1500, "0.00E+00"},
        {kGerman, "1.5", 1.5, ""}, {kGerman, "23/1/2025", 45680, "dd/mm/yyyy"}};
    for (const auto& c : others) {
        const auto r = detail::parseInput(c.text, c.options);
        if (!r) {
            check::fail(__FILE__, __LINE__, std::string(c.text) + " is not recognized");
            continue;
        }
        check::near(__FILE__, __LINE__, c.text, r->value, c.value, 1e-9);
        check::equal(__FILE__, __LINE__, c.text, r->format, c.format);
    }
    for (const char* s : {"()", "1 3/0", "1 3/x", "$", "$5%", "1 /4", "$abc"})
        CHECK(!detail::parseInput(s, english).has_value());
    CHECK(!detail::parseInput("2025-01-23", english, false).has_value());
    CHECK(detail::parseInput("₺1.250,00", kGerman).has_value());
    EQUAL(detail::parseInput("125,50 zł", FormatOptions::forLanguage("pl"))->format, "#,##0.00\\ \"zł\"");
    CHECK(!detail::parseInput("125 zł", kGerman).has_value());
    for (const char* s : {"", "abc", "1.2.3", "12,5,3", "5 apples", "0x10", "1e", "--5", "1.25,0"})
        CHECK(!detail::parseInput(s, kGerman).has_value());
    CHECK(detail::Wildcard("apple*").matches("Apple juice"));
    CHECK(detail::Wildcard("?ear").matches("pear"));
    CHECK(detail::Wildcard("a~*b").matches("a*b"));
    CHECK(!detail::Wildcard("a~*b").matches("axb"));
}

TEST(colors) {
    EQUAL(Color("#ff8000").toHex(), "FFFF8000");
    EQUAL(Color("80FF0000").toHex(), "80FF0000");
    THROWS(Color("crimson"), Exception);
    EQUAL(Color::theme(4).toHex(), "FF4F81BD");
    CHECK(Color::theme(0, -0.5).resolve() != Color::theme(0).resolve());
}

TEST(php_notation) {
    // PHPExcel compatibility: General numbers are not squeezed into 11 characters, so barcodes and ID numbers
    // stay intact.
    FormatOptions php;
    php.phpStyle = true;
    const auto text = [&](double v, const char* code = "General") { return NumberFormat::toText(v, code, php); };
    EQUAL(text(8690123456789), "8690123456789");
    EQUAL(NumberFormat::toText(8690123456789, "General"), "8.69012E+12");
    EQUAL(text(-8690123456789), "-8690123456789");
    EQUAL(text(1234567.891234), "1234567.891234");
    EQUAL(text(1.0 / 3), "0.33333333333333");
    EQUAL(text(0.1 + 0.2), "0.3");
    EQUAL(text(99999999999.5), "99999999999.5");
    EQUAL(text(0.0001), "0.0001");
    EQUAL(text(0.00001), "1.0E-5");
    EQUAL(text(1.5e25), "1.5E+25");
    EQUAL(text(-0.0), "0");
    EQUAL(text(8690123456789, "@"), "8690123456789");
    EQUAL(text(8690123456789, "#,##0"), "8,690,123,456,789");
    EQUAL(NumberFormat::format(CellValue(true), "General", php).text, "1");
    EQUAL(NumberFormat::format(CellValue(false), "General", php).text, "");
    EQUAL(NumberFormat::format(CellValue(true), "General", {}).text, "TRUE");
}
