// The lower layers written instead of using external dependencies: compression, zip, xml, OLE, encodings.
#include <random>

#include "check.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/deflate.hpp"
#include "util/ole.hpp"
#include "util/text.hpp"
#include "util/xml.hpp"
#include "util/zip.hpp"

using namespace sharpexcel;

namespace {

std::string deflate(const std::string& data) {
    std::string out;
    zip::Deflater deflater(out);
    // Writing in pieces must give the same result.
    for (std::size_t i = 0; i < data.size(); i += 777) deflater.write(std::string_view(data).substr(i, 777));
    deflater.finish();
    return out;
}

std::string fromHex(std::string_view hex) {
    std::string out;
    const auto digit = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
        out += static_cast<char>(digit(hex[i]) << 4 | digit(hex[i + 1]));
    return out;
}

}  // namespace

TEST(deflate_round_trip) {
    std::mt19937 random(1);
    std::string repetitive, noise, text;
    for (int i = 0; i < 200000; ++i) repetitive += "abcab"[i % 5];
    for (int i = 0; i < 100000; ++i) noise += static_cast<char>(random());
    for (int i = 0; i < 20000; ++i)
        text += "<c r=\"A" + std::to_string(i) + "\"><v>" + std::to_string(random() % 1000) + "</v></c>";
    for (const std::string& data : {std::string(), std::string("a"), std::string(300, 'x'), repetitive, noise, text}) {
        const std::string packed = deflate(data);
        CHECK(zip::inflate(packed, data.size()) == data);
    }
    CHECK(deflate(text).size() < text.size() / 5);
    CHECK(deflate(noise).size() < noise.size() + 200);  // incompressible data must not grow
}

TEST(inflate_zlib_output) {
    // The three block types zlib produces: stored, fixed and dynamic Huffman.
    EQUAL(zip::inflate(fromHex("010600f9ff73746f726564"), 6), "stored");
    EQUAL(zip::inflate(fromHex("4bcbac484d51c8284d4bcb4dcc534843e60100"), 27), "fixed huffman fixed huffman");
    const std::string dynamic = zip::inflate(
        fromHex(
            "0dc55ba285100005d0a9ec211421c3418a5e24c419fdbdeb67454e7d1390dc0a85670a17e8849fdc83dc4957f6e026eb04d1f163f06d337eb81fc88cb1b3"
            "8f72f050751247a18c6db764e9751612eb67b1eb177046cca6f33aa5319aacec26a8b9f0cecf6e6a69be77902ea66d1e1364cc78489eaa022fbacf5cfa45"
            "ca8aef1369d07cd1ed91c85c94b39da58927f74d339fc7906239b16da2d48063ad37430ace90abb033d575feb8c74b123e89170c06fba5308f9882017969"
            "0d96bf2e1a335e608b823bc61c35a1586657fdf3ff172e47dd1193578364bf25c534138205452ddeb8c5c2ace33894a3d8af779edb7355383fa9beb2d334"
            "08daa599b1343914003ade34718b00af4b9b1e0747fa5618ddb8c21eff00"),
        400);
    EQUAL(zip::crc32(dynamic), 1774108128u);
    EQUAL(zip::crc32("123456789"), 0xCBF43926u);
    THROWS(zip::inflate(fromHex("4bcbac484d51c828"), 27), Exception);
    THROWS(zip::inflate("", 5), Exception);
}

TEST(zip_package) {
    zip::ZipWriter writer;
    writer.add("raw.bin", "abc", false);
    writer.begin("größe/file.xml");
    for (int i = 0; i < 1000; ++i) writer.write("naïve ");
    writer.end();
    const std::string archive = writer.finish();
    const zip::ZipReader reader(archive);
    EQUAL(reader.names().size(), 2);
    EQUAL(reader.read("raw.bin"), "abc");
    EQUAL(reader.read("GRößE/File.xml").size(), 7000);
    THROWS(reader.read("missing"), Exception);
    // Damaged data is caught by the CRC.
    std::string damaged = archive;
    damaged[archive.find("abc")] = 'z';
    THROWS(zip::ZipReader(damaged).read("raw.bin"), Exception);
    THROWS(zip::ZipReader(std::string_view(archive).substr(0, 40)), Exception);
}

TEST(ole_container) {
    std::string large;
    for (int i = 0; i < 40000; ++i) large += static_cast<char>(i * 7);
    const std::string file = ole::write({{"Workbook", large}, {"Small", "welcome"}});
    const ole::Reader reader(file);
    CHECK(reader.contains("Workbook"));
    CHECK(reader.read("Workbook") == large);
    EQUAL(reader.read("Small").substr(0, 8), std::string("welcome", 8));
    CHECK(!reader.contains("Missing"));
}

TEST(xml_reading) {
    xml::Reader r(
        "<?xml version=\"1.0\"?><!DOCTYPE x [<!ENTITY a \"b\">]><!-- comment --><n:élément a='1' n:b=\"&lt;&#233;&gt;\">"
        "<empty/>text &amp; <![CDATA[<raw>]]><inner>x<child/>y</inner></n:élément>");
    using Event = xml::Reader::Event;
    CHECK(r.next() == Event::Start);
    EQUAL(r.name(), "élément");
    EQUAL(r.qualifiedName(), "n:élément");
    EQUAL(r.attr("b", ""), "<é>");
    EQUAL(r.intAttr("a", 0), 1);
    CHECK(r.next() == Event::Start);
    EQUAL(r.name(), "empty");
    CHECK(r.next() == Event::End);
    CHECK(r.next() == Event::Text);
    EQUAL(r.text(), "text & ");
    CHECK(r.next() == Event::Text);
    EQUAL(r.text(), "<raw>");
    CHECK(r.next() == Event::Start);
    EQUAL(r.readText(), "xy");
    CHECK(r.next() == Event::End);
    CHECK(r.next() == Event::Eof);
}

TEST(xml_line_endings) {
    xml::Reader r("<a x='1\r\n2\t3&#10;4'>a\r\nb\rc&#13;d</a>");
    r.next();
    EQUAL(r.attr("x", ""), "1 2 3\n4");
    EQUAL(r.readText(), "a\nb\nc\rd");
}

TEST(xml_malformed_document) {
    const auto readAll = [](std::string_view s) {
        xml::Reader r(s);
        while (r.next() != xml::Reader::Event::Eof) {
        }
        return true;
    };
    for (const char* s : {"<a>", "<a></b>", "<a b></a>", "<a b='1></a>", "</a>", "<a", "<a><![CDATA[x</a>"})
        THROWS(readAll(s), Exception);
}

TEST(xml_writing) {
    xml::Writer w;
    w.open("a")
        .attr("b", "\"<&\n")
        .attr("c", 0.1)
        .attr("d", true)
        .element("e", "x < y & z\"")
        .open("f")
        .close()
        .close();
    EQUAL(w.take(), "<a b=\"&quot;&lt;&amp;&#10;\" c=\"0.1\" d=\"1\"><e>x &lt; y &amp; z\"</e><f/></a>");
}

TEST(encodings) {
    const struct {
        const char* name;
        int codepage;
        const char* text;
    } cases[] = {{"windows-1252", 1252, "Ärger, façade, 50 € “ok”"}, {"windows-1250", 1250, "Łódź, Žižkov"},
        {"windows-1251", 1251, "Привет, мир"}, {"windows-1253", 1253, "Καλημέρα"},
        {"windows-1254", 1254, "ğüşıöç ĞÜŞİÖÇ €"}, {"windows-1255", 1255, "שלום"}, {"windows-1256", 1256, "سلام"},
        {"windows-1257", 1257, "ąčęėįšųūž"}, {"TIS-620", 874, "สวัสดี"}, {"KOI8-R", 20866, "Привет"},
        {"ISO-8859-2", 28592, "Příliš žluťoučký"}, {"ISO-8859-9", 28599, "ığdır"}, {"ISO-8859-15", 28605, "œuvre 5 €"},
        {"CP850", 850, "Größe ½"}, {"IBM866", 866, "Привет"}, {"macintosh", 10000, "Café"}, {"UTF-16", 1200, "ğ 😀"},
        {"utf-16be", 1201, "ğ 😀"}, {"utf8", 65001, "ğ 😀"}};
    for (const auto& c : cases) {
        EQUAL(text::codepageFromName(c.name), c.codepage);
        EQUAL(text::decode(text::encode(c.text, c.codepage), c.codepage), c.text);
        CHECK(text::isValidUtf8(c.text));
    }
    EQUAL(text::encode("ğ", 1254), "\xF0");
    EQUAL(text::encode("ş", 1252), "?");
    EQUAL(text::decode("\x81\x8D", 1252), "\xC2\x81\xC2\x8D");  // unassigned bytes survive a round trip
    for (const char* unknown : {"klingon", "cp1", "windows-", "iso-8859-99", "cp99999999999999"})
        EQUAL(text::codepageFromName(unknown), 0);
    CHECK(!text::isValidUtf8("\xF0\xFE"));
}

TEST(number_text) {
    EQUAL(text::numberToString(0.1), "0.1");
    EQUAL(text::numberToString(1e21), "1E+21");
    EQUAL(text::numberToText(0.1 + 0.2), "0.3");
    EQUAL(text::roundDecimal(1.005, 2), 1.01);
    EQUAL(text::roundDecimal(-2.5, 0), -3.0);
    CHECK(!text::parseNumber("1,5").has_value());
    CHECK(!text::parseNumber("12abc").has_value());
    CHECK(!text::parseNumber("").has_value());
    // Random doubles must come back unchanged from their text form.
    std::mt19937_64 random(7);
    for (int i = 0; i < 20000; ++i) {
        const double v = std::ldexp(static_cast<double>(random()), static_cast<int>(random() % 200) - 100);
        if (*text::parseNumber(text::numberToString(v)) != v) {
            EQUAL(*text::parseNumber(text::numberToString(v)), v);
            break;
        }
    }
}

TEST(iso_8601) {
    EQUAL(Date::fromIso8601("2025-12-24T10:00:00Z").value_or(0), 1766570400);
    EQUAL(Date::fromIso8601("2025-12-24T13:00:00+03:00").value_or(0), 1766570400);
    EQUAL(Date::fromIso8601("2025-12-24T04:30:00-05:30").value_or(0), 1766570400);
    EQUAL(Date::fromIso8601("2025-12-24T10:00:00.123456789").value_or(0), 1766570400);
    EQUAL(Date::fromIso8601("2025-12-24").value_or(0), 1766534400);
    CHECK(!Date::fromIso8601("10:00"));
    CHECK(!Date::fromIso8601("broken+aa:bb"));
    CHECK(!Date::fromIso8601(""));
    EQUAL(Date::toIso8601(1766570400), "2025-12-24T10:00:00Z");
}
