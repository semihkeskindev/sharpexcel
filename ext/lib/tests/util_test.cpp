// The lower layers written instead of using external dependencies: compression, zip, xml, OLE, encodings.
#include <random>

#include "check.hpp"
#include "sharpexcel/datetime.hpp"
#include "util/deflate.hpp"
#include "util/gif.hpp"
#include "util/guard.hpp"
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

/// An integer with the lowest byte first.
std::string little(std::uint64_t value, int bytes) {
    std::string out;
    for (int i = 0; i < bytes; ++i) out += static_cast<char>(value >> (8 * i) & 0xFF);
    return out;
}

/// A picture of which each pixel is the number of a color.
struct Picture {
    unsigned width, height;
    std::vector<std::uint8_t> pixels;
    unsigned left = 0, top = 0, canvasWidth = 0, canvasHeight = 0;  ///< the place of the frame on the canvas
    bool interlaced = false, localPalette = false;
    int transparent = -1;
};

/// The palette is a different color for every number: number, 255 - number, number * 7.
std::string paletteOf(unsigned colors) {
    std::string out;
    for (unsigned i = 0; i < colors; ++i) out += little(i | (255 - i) << 8 | (i * 7 & 0xFF) << 16, 3);
    return out;
}

/// Compresses the way every GIF encoder does; clearEarly starts over before the table is full.
std::string toGif(const Picture& picture, unsigned bits, bool clearEarly) {
    std::string codes;
    unsigned buffer = 0, count = 0;
    const auto put = [&](unsigned code, unsigned width) {
        buffer |= code << count;
        for (count += width; count >= 8; count -= 8, buffer >>= 8) codes += static_cast<char>(buffer & 0xFF);
    };
    std::vector<std::uint8_t> pixels;
    const auto addRows = [&](unsigned start, unsigned step) {
        for (unsigned y = start; y < picture.height; y += step)
            pixels.insert(pixels.end(), picture.pixels.begin() + y * picture.width,
                picture.pixels.begin() + (y + 1) * picture.width);
    };
    if (picture.interlaced) addRows(0, 8), addRows(4, 8), addRows(2, 4), addRows(1, 2);
    else addRows(0, 1);
    const unsigned clear = 1u << bits;
    std::map<std::pair<unsigned, std::uint8_t>, unsigned> table;
    unsigned next = clear + 2, width = bits + 1;
    put(clear, width);
    unsigned current = pixels.at(0);
    for (std::size_t i = 1; i < pixels.size(); ++i) {
        const auto known = table.find({current, pixels[i]});
        if (known != table.end()) {
            current = known->second;
            continue;
        }
        put(current, width);
        if (next < 4096) {
            table[{current, pixels[i]}] = next;
            if (next == 1u << width && width < 12) ++width;
            ++next;
        }
        if (clearEarly && next >= 600) {
            put(clear, width);
            table.clear();
            next = clear + 2, width = bits + 1;
        }
        current = pixels[i];
    }
    put(current, width);
    put(clear + 1, width);
    if (count > 0) codes += static_cast<char>(buffer);

    const unsigned canvasWidth = std::max(picture.canvasWidth, picture.width),
                   canvasHeight = std::max(picture.canvasHeight, picture.height);
    const char size = static_cast<char>(bits - 1);
    std::string gif = "GIF89a" + little(canvasWidth, 2) + little(canvasHeight, 2) +
        (picture.localPalette ? '\0' : static_cast<char>('\x80' | size)) + std::string(2, '\0');
    if (!picture.localPalette) gif += paletteOf(clear);
    gif += std::string("\x21\xFE\x05hello\0", 9);  // a comment
    gif += std::string("\x21\xF9\x04", 3) + (picture.transparent >= 0 ? '\1' : '\0') + std::string(2, '\0') +
        static_cast<char>(std::max(picture.transparent, 0)) + '\0';
    gif += "\x2C" + little(picture.left, 2) + little(picture.top, 2) + little(picture.width, 2) +
        little(picture.height, 2);
    gif += static_cast<char>((picture.localPalette ? 0x80 | size : 0) | (picture.interlaced ? 0x40 : 0));
    if (picture.localPalette) gif += paletteOf(clear);
    gif += static_cast<char>(bits);
    for (std::size_t i = 0; i < codes.size(); i += 255) {
        const std::string part = codes.substr(i, 255);
        gif += static_cast<char>(part.size()) + part;
    }
    return gif + std::string("\0\x3B", 2);
}

/// Takes a PNG with a palette apart; the checksums have to be right.
struct Png {
    unsigned width = 0, height = 0;
    std::string palette, transparency, pixels;

    explicit Png(const std::string& data) {
        const auto big = [&](std::size_t at) {
            std::uint32_t v = 0;
            for (std::size_t i = 0; i < 4; ++i) v = v << 8 | static_cast<unsigned char>(data.at(at + i));
            return v;
        };
        EQUAL(data.substr(0, 8), "\x89PNG\r\n\x1A\n");
        for (std::size_t at = 8; at < data.size();) {
            const std::uint32_t size = big(at);
            const std::string type = data.substr(at + 4, 4), content = data.substr(at + 8, size);
            EQUAL(big(at + 8 + size), zip::crc32(type + content));
            if (type == "IHDR") width = big(at + 8), height = big(at + 12);
            else if (type == "PLTE") palette = content;
            else if (type == "tRNS") transparency = content;
            else if (type == "IDAT") {
                const std::string rows =
                    zip::inflate(std::string_view(content).substr(2, size - 6), std::size_t{width + 1} * height);
                for (unsigned y = 0; y < height; ++y) {
                    EQUAL(rows[std::size_t{y} * (width + 1)], '\0');
                    pixels += rows.substr(std::size_t{y} * (width + 1) + 1, width);
                }
            }
            at += 12 + size;
        }
    }
};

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

TEST(huffman_codes_have_a_maximum_length) {
    // Frequencies like these would need codes of more than 15 bits.
    for (const unsigned seed : {51u, 129u}) {
        std::mt19937 random(seed);
        std::string data;
        for (int i = 0; i < 60000; ++i) {
            int k = 0;
            while (k < 255 && random() % 100 < 88) ++k;
            data += static_cast<char>(k);
        }
        CHECK(zip::inflate(deflate(data), data.size()) == data);
    }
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
    // Whatever is changed in the compressed data, the result has the right size or there is an exception.
    std::string text;
    std::mt19937 random(11);
    for (int i = 0; i < 300; ++i) text += "<v>" + std::to_string(random() % 5000) + "</v>";
    const std::string packed = deflate(text);
    int refused = 0;
    for (int i = 0; i < 4000; ++i) {
        std::string damaged = packed;
        damaged[random() % (i % 2 ? 90 : damaged.size())] = static_cast<char>(random());
        try {
            EQUAL(zip::inflate(damaged, text.size()).size(), text.size());
        } catch (const ReaderException&) {
            ++refused;
        }
    }
    CHECK(refused > 1000);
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
    zip::ZipWriter many;
    for (int i = 0; i < 65536; ++i) many.add(std::to_string(i), "", false);
    THROWS(many.finish(), WriterException);
    // Damaged data is caught by the CRC.
    std::string damaged = archive;
    damaged[archive.find("abc")] = 'z';
    THROWS(zip::ZipReader(damaged).read("raw.bin"), Exception);
    THROWS(zip::ZipReader(std::string_view(archive).substr(0, 40)), Exception);
}

TEST(zip_of_other_programs) {
    // The header of an entry in the file and in the directory; "extra" is the ZIP64 field.
    const auto archive = [](std::string_view packed, std::uint64_t size, unsigned method, unsigned flags,
                             std::uint32_t crc, bool zip64) {
        const std::string info = little(flags, 2) + little(method, 2) + little(0, 4) + little(crc, 4);
        const std::string sizes = little(packed.size(), 4) + little(size, 4);
        std::string out = little(0x04034B50, 4) + little(20, 2) + info + sizes + little(1, 2) + little(0, 2) + "a" +
            std::string(packed);
        const std::size_t directory = out.size();
        const std::string extra = little(0x5455, 2) + little(1, 2) + "x" + little(1, 2) + little(24, 2) +
            little(size, 8) + little(packed.size(), 8) + little(0, 8);
        out += little(0x02014B50, 4) + little(20, 2) + little(20, 2) + info + (zip64 ? std::string(8, '\xFF') : sizes) +
            little(1, 2) + little(zip64 ? extra.size() : 0, 2) + little(2, 2) + little(0, 8) +
            (zip64 ? std::string(4, '\xFF') : little(0, 4)) + "a" + (zip64 ? extra : "") + "??";
        const std::size_t length = out.size() - directory;
        if (zip64) {
            const std::size_t end = out.size();
            out += little(0x06064B50, 4) + little(44, 8) + little(45, 2) + little(45, 2) + little(0, 8) + little(1, 8) +
                little(1, 8) + little(length, 8) + little(directory, 8);
            out += little(0x07064B50, 4) + little(0, 4) + little(end, 8) + little(1, 4);
            return out + little(0x06054B50, 4) + little(0, 4) + std::string(12, '\xFF') + little(3, 2) + "end";
        }
        return out + little(0x06054B50, 4) + little(0, 4) + little(1, 2) + little(1, 2) + little(length, 4) +
            little(directory, 4) + little(0, 2);
    };
    const std::string content = "some content, some content", packed = deflate(content);
    const std::uint32_t crc = zip::crc32(content);
    for (const bool zip64 : {false, true}) {
        EQUAL(zip::ZipReader(archive(packed, content.size(), 8, 0, crc, zip64)).read("A"), content);
        EQUAL(zip::ZipReader(archive(content, content.size(), 0, 0, crc, zip64)).read("a"), content);
    }
    const auto message = [&](const std::string& file) {
        try {
            zip::ZipReader(file).read("a");
            return std::string("no error");
        } catch (const ReaderException& e) {
            return std::string(e.what());
        }
    };
    EQUAL(message(archive(packed, content.size(), 8, 1, crc, false)), "Encrypted ZIP entries are not supported");
    EQUAL(message(archive(packed, content.size(), 14, 0, crc, false)), "Unsupported ZIP compression method in a");
    EQUAL(message(archive(std::string(100000, 'x'), 80000000, 8, 0, crc, false)),
        "Refusing to inflate 'a': suspicious compression ratio");
    std::string cut = archive(packed, content.size(), 8, 0, crc, false);
    const std::size_t directory = cut.find("PK\1\2");
    EQUAL(message(std::string(cut).replace(directory + 20, 4, little(100000, 4))), "Truncated ZIP entry: a");
    EQUAL(message(std::string(cut).replace(0, 4, "abcd")), "Corrupt ZIP entry: a");
    EQUAL(message(std::string(cut).replace(directory, 4, "abcd")), "Corrupt ZIP directory");
    EQUAL(message(std::string(100, 'x')), "Not a ZIP archive");
    EQUAL(message("PK"), "Not a ZIP archive");
    // Names may use backslashes; a budget limits how much may be expanded.
    zip::ZipWriter writer;
    writer.add("xl\\Sheet.xml", content);
    const std::string file = writer.finish();
    EQUAL(zip::ZipReader(file).read("/XL/sheet.xml"), content);
    detail::Budget budget(content.size() + 1);
    const zip::ZipReader limited(file, &budget);
    EQUAL(limited.read("xl/sheet.xml"), content);
    THROWS(limited.read("xl/sheet.xml"), LimitException);
}

TEST(ole_container_with_many_sectors) {
    // More than 109 sectors of the allocation table do not fit into the header.
    std::mt19937 random(3);
    std::string large(8 * 1024 * 1024, '\0');
    for (std::size_t i = 0; i < large.size(); i += 64) large[i] = static_cast<char>(random());
    const std::string file = ole::write({{"b", "second"}, {"Workbook", large}, {"a", "first"}, {"C", "third"}});
    const ole::Reader reader(file);
    CHECK(reader.read("workbook") == large);
    EQUAL(reader.read("a").substr(0, 5) + reader.read("B").substr(0, 6) + reader.read("c").substr(0, 5),
        "firstsecondthird");
}

TEST(ole_small_streams) {
    // Programs put streams of less than 4096 bytes into a stream of their own, in blocks of 64 bytes.
    const std::string content = std::string(64, 'a') + std::string(64, 'b') + std::string(10, 'c');
    const auto entry = [](const std::string& name, int type, std::uint32_t child, std::uint32_t start,
                           std::size_t size) {
        std::string wide = text::encode(name, 1200);
        const std::string length = little(wide.size() + 2, 2);
        wide.resize(64, '\0');
        return wide + length + static_cast<char>(type) + '\1' + little(0xFFFFFFFFFFFFFFFF, 8) + little(child, 4) +
            std::string(36, '\0') + little(start, 4) + little(size, 8);
    };
    const auto container = [&](std::uint32_t second, std::uint32_t last, std::size_t size) {
        std::string header = fromHex("d0cf11e0a1b11ae1") + std::string(16, '\0') + little(0x3E, 2) + little(3, 2) +
            little(0xFFFE, 2) + little(9, 2) + little(6, 2) + std::string(10, '\0');
        header += little(1, 4) + little(1, 4) + little(0, 4) + little(4096, 4) + little(2, 4) + little(1, 4) +
            little(0xFFFFFFFE, 4) + little(0, 4) + little(0, 4) + std::string(108 * 4, '\xFF');
        const auto sector = [](std::string data, char fill) { return data.resize(512, fill), data; };
        // Sectors: 0 allocation table, 1 directory, 2 table of the small blocks, 3 small blocks
        const std::string end = little(0xFFFFFFFE, 4);
        const std::string blocks =
            content.substr(64, 64) + content.substr(0, 64) + std::string(64, 'x') + content.substr(128);
        return header + sector(little(0xFFFFFFFD, 4) + end + end + end, '\xFF') +
            sector(entry("Root Entry", 5, 1, 3, 256) + entry("Book", 2, 0xFFFFFFFF, 1, size), '\0') +
            sector(little(last, 4) + little(second, 4) + end + end, '\xFF') + sector(blocks, '\0');
    };
    EQUAL(ole::Reader(container(0, 3, content.size())).read("Book"), content);
    THROWS(ole::Reader(container(1, 3, 2000)).read("Book").empty(), ReaderException);              // in a circle
    THROWS(ole::Reader(container(500, 3, content.size())).read("Book").empty(), ReaderException);  // outside the table
    EQUAL(ole::Reader(container(0, 0xFFFFFFFE, content.size())).read("Book").size(), 128);         // ends early
    EQUAL(ole::Reader(container(0, 9, 2000)).read("Book").size(), 128);  // a block that is missing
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

TEST(xml_encodings) {
    const std::string document = "<a b=\"&#x41;&#XfF;&#xZ;&#1114112;\">ğ&unknown;&;& &toolongtobeaname;</a>";
    for (const std::string& data : {document, "\xEF\xBB\xBF" + document, "\xFF\xFE" + text::encode(document, 1200),
             "\xFE\xFF" + text::encode(document, 1201)}) {
        xml::Reader r(data);
        CHECK(r.next() == xml::Reader::Event::Start);
        EQUAL(r.attr("b", ""), std::string("Aÿ\0\xEF\xBF\xBD", 7));
        EQUAL(r.readText(), "ğ&unknown;&;& &toolongtobeaname;");
    }
    // Characters that would be changed or refused when reading are escaped or left out.
    xml::Writer w;
    w.open("a").attr("b", "\t\r\n\"\x01").text("\t\r\n\"\x02\xEF\xBF\xBF\xFF").close();
    EQUAL(w.take(), "<a b=\"&#9;&#13;&#10;&quot;\">\t&#13;\n\"\xEF\xBF\xBD</a>");
}

TEST(upper_and_lower_case) {
    const std::pair<const char*, const char*> pairs[] = {{"straße café", "STRAßE CAFÉ"}, {"ĉŋœšžſ", "ĈŊŒŠŽS"},
        {"ığ", "IĞ"}, {"țară ș", "ȚARĂ Ș"}, {"nước uống ơn", "NƯỚC UỐNG ƠN"}, {"əli", "ƏLI"},
        {"άέήίόύώςσϊ", "ΆΈΉΊΌΎΏΣΣΪ"}, {"привет ёѡґӑ", "ПРИВЕТ ЁѠҐӐ"}, {"բարև", "ԲԱՐև"}, {"ḁẕạ", "ḀẔẠ"},
        {"漢字 ×÷", "漢字 ×÷"}, {"ａｂｃ", "ＡＢＣ"}, {"𐐨", "𐐀"}};
    for (const auto& [low, high] : pairs) EQUAL(text::upper(low), high);
    for (const char* s :
        {"café", "ĉŋœšž", "țară ș", "nước uống ơn", "əli", "άέήίόύώϊ", "привет ёѡґӑ", "ḁẕạ", "ａｂｃ", "𐐨"})
        EQUAL(text::lower(text::upper(s)), s);
    EQUAL(text::lower("İSTANBUL"), "istanbul");
    EQUAL(text::proper("élan VITAL it's 2nd かな x\xCC\x81y ª×b"), "Élan Vital It'S 2Nd かな X\xCC\x81Y ª×B");
    // An accented letter comes right after the one without the accent.
    const char* const sorted[] = {"", "1", "ab", "Ấb", "ac", "Ə", "o", "ơ", "oz", "s", "ß", "ș", "t", "ț", "z", "α",
        "ά", "αβ", "ω", "ё", "еж", "ж"};
    for (std::size_t i = 0; i + 1 < std::size(sorted); ++i) {
        if (text::compare(sorted[i], sorted[i + 1]) >= 0 || text::compare(sorted[i + 1], sorted[i]) <= 0)
            check::fail(__FILE__, __LINE__, std::string(sorted[i]) + " does not come before " + sorted[i + 1]);
    }
    EQUAL(text::compare("ÉCOLE", "école"), 0);
    EQUAL(text::compare("resumé", "résume"), -1);  // the first difference counts
    CHECK(text::iequals("Total", "tOTAL") && !text::iequals("Total", "Totol") && !text::iequals("É", "é"));
}

TEST(broken_utf_8) {
    const auto points = [](std::string_view s) {
        std::string out;
        for (const char32_t c : text::toUtf32(s)) out += (out.empty() ? "" : " ") + text::hex(c, 5);
        return out;
    };
    EQUAL(points("\x80 \xC3 \xE2\x82 \xF0\x9F\x98\x80"), "0FFFD 00020 0FFFD 00020 0FFFD 0FFFD 00020 1F600");
    EQUAL(points("\xC0\xAF\xED\xA0\x80\xF4\x90\x80\x80\xF8"),
        "0FFFD 0FFFD 0FFFD 0FFFD 0FFFD 0FFFD 0FFFD 0FFFD 0FFFD 0FFFD");  // too long, surrogates, too large
    EQUAL(points("a\xE2\x82"), "00061 0FFFD 0FFFD");
    EQUAL(text::fromUtf32(U"a\x110000"), "a\xEF\xBF\xBD");
    EQUAL(text::fromUtf16(std::u16string{0x61, 0xD83D, 0x62, 0xDE00}),
        "a\xEF\xBF\xBD"
        "b\xEF\xBF\xBD");
    EQUAL(text::utf16Length("a😀"), 3);
    EQUAL(text::firstBytes("a😀", 4), "a");
    CHECK(text::isValidUtf8("\xEF\xBF\xBD") && !text::isValidUtf8("\xEF\xBF"));
}

TEST(gif_pictures) {
    std::mt19937 random(5);
    for (int round = 0; round < 60; ++round) {
        Picture p{1 + static_cast<unsigned>(random()) % 90, 1 + static_cast<unsigned>(random()) % 90, {}};
        const unsigned bits = 2 + static_cast<unsigned>(random()) % 7,
                       noise = 1 + static_cast<unsigned>(random()) % 100;
        if (round == 0) p.width = p.height = 400;  // enough to fill the table of 4096 codes
        for (unsigned i = 0; i < p.width * p.height; ++i)
            p.pixels.push_back(
                static_cast<std::uint8_t>((random() % 100 < noise ? random() : i / 7) & ((1u << bits) - 1)));
        p.interlaced = round % 2 == 1, p.localPalette = round % 3 == 1;
        if (round % 4 == 1) p.transparent = static_cast<int>(random() & ((1u << bits) - 1));
        if (round % 5 == 1)
            p.left = 3, p.top = 2, p.canvasWidth = p.width + (round % 2 ? 9 : 1), p.canvasHeight = p.height + 4;
        const std::string gif = toGif(p, bits, round % 7 == 1);
        const Png png(detail::gifToPng(gif));
        const unsigned width = std::max(p.canvasWidth, p.width), height = std::max(p.canvasHeight, p.height);
        EQUAL(png.width, width);
        EQUAL(png.height, height);
        EQUAL(png.palette.substr(0, 3u << bits), paletteOf(1u << bits));
        EQUAL(png.transparency,
            p.transparent < 0 ? "" : std::string(static_cast<std::size_t>(p.transparent), '\xFF') + '\0');
        std::string expected(std::size_t{width} * height, static_cast<char>(std::max(p.transparent, 0)));
        for (unsigned y = 0; y < p.height; ++y) {
            for (unsigned x = 0; x < p.width && p.left + x < width; ++x) {
                if (p.top + y < height)
                    expected[std::size_t{p.top + y} * width + p.left + x] =
                        static_cast<char>(p.pixels[std::size_t{y} * p.width + x]);
            }
        }
        if (png.pixels != expected)
            check::fail(__FILE__, __LINE__, "the picture of round " + std::to_string(round) + " looks different");
    }
    // Files that are cut off or damaged
    Picture p{20, 20, std::vector<std::uint8_t>(400, 1)};
    const std::string gif = toGif(p, 2, false);
    CHECK(!detail::gifToPng(gif).empty());
    CHECK(
        !detail::gifToPng(gif.substr(0, gif.size() - 6)).empty());  // the rest of the pixels is missing, as in browsers
    const std::size_t frame = gif.find('\x2C');
    for (const std::size_t size : {std::size_t{0}, std::size_t{4}, std::size_t{12}, frame, frame + 5, frame + 10})
        EQUAL(detail::gifToPng(gif.substr(0, size)), "");
    const auto changed = [&](std::size_t at, std::string_view bytes) {
        return detail::gifToPng(std::string(gif).replace(at, bytes.size(), bytes));
    };
    EQUAL(changed(0, "PNG8"), "");
    EQUAL(changed(6, std::string_view("\0\0", 2)), "");  // no width
    EQUAL(changed(6, "\xFF\xFF\xFF\xFF"), "");           // 4 billion pixels
    EQUAL(changed(frame, ";"), "");                      // no picture
    EQUAL(changed(frame + 5, "\xFF\xFF\xFF\xFF"), "");   // a frame of 4 billion pixels
    EQUAL(changed(frame + 10, "\x09"), "");              // codes of ten bits
    EQUAL(changed(frame + 12, "\xFF"), "");              // a code that is not defined yet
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
    // Too small is zero; too large is not a number.
    EQUAL(text::parseNumber("1e-400").value_or(1), 0);
    EQUAL(text::parseNumber("-0." + std::string(400, '0') + "1").value_or(1), 0);
    CHECK(!text::parseNumber("1e400").has_value());
    CHECK(!text::parseNumber(std::string(400, '9')).has_value());
    CHECK(!text::parseNumber(std::string(400, '9') + "e-5").has_value());
    NEAR(text::parseNumber("1" + std::string(400, '0') + "e-400").value_or(0), 1);
    CHECK(
        !text::parseInteger("").has_value() && !text::parseInteger("1 ").has_value() && text::parseInteger("+7") == 7);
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
