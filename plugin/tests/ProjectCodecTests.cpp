#include "project/ProjectCodec.hpp"
#include "Externals/Compression/lz.h"

#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            std::cerr << __FILE__ << ':' << __LINE__                           \
                      << ": check failed: " #condition << '\n';               \
            ++failures;                                                        \
        }                                                                      \
    } while (false)

std::string hexBuffer(const char* name,
                      const std::vector<std::uint8_t>& bytes)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string output = "<" + std::string(name) + "><DATA>";
    output.reserve(output.size() + bytes.size() * 2 + 20);
    for (std::uint8_t value : bytes) {
        output.push_back(hex[value >> 4]);
        output.push_back(hex[value & 0x0F]);
    }
    output += "</DATA></" + std::string(name) + ">";
    return output;
}

std::vector<std::uint8_t> bytes(std::size_t count, std::uint8_t value)
{
    return std::vector<std::uint8_t>(count, value);
}

void setCommand(std::vector<std::uint8_t>& commands, std::size_t index,
                const char* name)
{
    for (std::size_t character = 0; character < 4; ++character)
        commands[index * 4 + character] =
            static_cast<std::uint8_t>(name[character]);
}

void setParameter(std::vector<std::uint8_t>& parameters, std::size_t index,
                  std::uint16_t value)
{
    parameters[index * 2] = static_cast<std::uint8_t>(value >> 8);
    parameters[index * 2 + 1] = static_cast<std::uint8_t>(value);
}

std::string makeProjectFixture()
{
    using namespace piggy::project;
    auto song = bytes(kSongRowCount * kSongTrackCount, 0xFF);
    auto chains = bytes(kChainCount * kChainRowCount, 0xFF);
    auto transposes = bytes(kChainCount * kChainRowCount, 0);
    auto notes = bytes(kPhraseCount * kPhraseRowCount, 0xFF);
    auto instruments = bytes(kPhraseCount * kPhraseRowCount, 0xFF);
    auto command1 = bytes(kPhraseCount * kPhraseRowCount * 4, '-');
    auto parameter1 = bytes(kPhraseCount * kPhraseRowCount * 2, 0);
    auto command2 = command1;
    auto parameter2 = parameter1;

    song[0] = 0;
    chains[0] = 0;
    notes[0] = 60;
    instruments[0] = 0;
    setCommand(command1, 0, "PROB");
    setParameter(parameter1, 0, 0x0080);

    auto tableCommand = bytes(kTableRowCount * 4, '-');
    auto tableParameter = bytes(kTableRowCount * 2, 0);
    setCommand(tableCommand, 0, "PLOF");
    setParameter(tableParameter, 0, 0x1002);
    const auto emptyTableCommand = bytes(kTableRowCount * 4, '-');
    const auto emptyTableParameter = bytes(kTableRowCount * 2, 0);

    auto grooves = bytes(kGrooveCount * kGrooveRowCount, 0xFF);
    for (std::size_t groove = 0; groove < kGrooveCount; ++groove) {
        grooves[groove * kGrooveRowCount] = 6;
        grooves[groove * kGrooveRowCount + 1] = 6;
    }

    std::ostringstream xml;
    xml << "<LITTLEGPTRACKER>"
        << "<PROJECT VERSION=\"1.5\" TABLERATIO=\"1\">"
        << "<PARAMETER NAME=\"tempo\" VALUE=\"142\"/>"
        << "<PARAMETER NAME=\"softclip\" VALUE=\"3\"/>"
        << "<PARAMETER NAME=\"future project\" VALUE=\"kept\"/>"
        << "</PROJECT><SONG>"
        << hexBuffer("SONG", song)
        << hexBuffer("CHAINS", chains)
        << hexBuffer("TRANSPOSES", transposes)
        << hexBuffer("NOTES", notes)
        << hexBuffer("INSTRUMENTS", instruments)
        << hexBuffer("COMMAND1", command1)
        << hexBuffer("PARAM1", parameter1)
        << hexBuffer("COMMAND2", command2)
        << hexBuffer("PARAM2", parameter2)
        << "</SONG><TABLES><TABLE ID=\"00\">"
        << hexBuffer("CMD1", tableCommand)
        << hexBuffer("PARAM1", tableParameter)
        << hexBuffer("CMD2", emptyTableCommand)
        << hexBuffer("PARAM2", emptyTableParameter)
        << hexBuffer("CMD3", emptyTableCommand)
        << hexBuffer("PARAM3", emptyTableParameter)
        << "</TABLE></TABLES><GROOVES>"
        << hexBuffer("DATA", grooves)
        << "</GROOVES><INSTRUMENTBANK>"
        << "<INSTRUMENT ID=\"00\" TYPE=\"Sample\">"
        << "<PARAM NAME=\"sample\" VALUE=\"amen.wav\"/>"
        << "<PARAM NAME=\"end\" VALUE=\"4000\"/>"
        << "<PARAM NAME=\"slices\" VALUE=\"3\"/>"
        << "<PARAM NAME=\"slice markers\" VALUE=\"03E8,07D0\"/>"
        << "<PARAM NAME=\"echo send\" VALUE=\"144\"/>"
        << "<PARAM NAME=\"echo ping pong\" VALUE=\"true\"/>"
        << "<PARAM NAME=\"future instrument\" VALUE=\"kept\"/>"
        << "</INSTRUMENT></INSTRUMENTBANK></LITTLEGPTRACKER>";
    return xml.str();
}

void testExactCustomProjectImport()
{
    auto result = piggy::project::loadProjectXml(makeProjectFixture());
    CHECK(result);
    if (!result) return;
    const auto& snapshot = *result.snapshot;
    CHECK(snapshot.settings.formatVersion == "1.5");
    CHECK(snapshot.settings.tempo == 142);
    CHECK(snapshot.settings.softClip == 3);
    CHECK(snapshot.settings.unknownValues.at("future project") == "kept");
    CHECK(snapshot.song[0].chains[0] == 0);
    CHECK(snapshot.chains[0][0].phrase == 0);
    CHECK(snapshot.phrases[0][0].note == 60);
    CHECK(snapshot.phrases[0][0].commands[0].command ==
          piggy::project::CommandCode('P', 'R', 'O', 'B'));
    CHECK(snapshot.phrases[0][0].commands[0].parameter == 0x0080);
    CHECK(snapshot.tables[0][0].lanes[0].command ==
          piggy::project::CommandCode('P', 'L', 'O', 'F'));
    CHECK(snapshot.tables[0][0].lanes[0].parameter == 0x1002);
    CHECK(snapshot.instruments[0].sample.sampleFileName == "amen.wav");
    CHECK(snapshot.instruments[0].sample.manualSliceMarkers.size() == 2);
    CHECK(snapshot.instruments[0].sample.echoSend == 144);
    CHECK(snapshot.instruments[0].sample.echoPingPong);
    CHECK(snapshot.instruments[0].unknownParameters.at("future instrument") ==
          "kept");
}

void testRejectsBadBuffersAndCompressedInput()
{
    std::string fixture = makeProjectFixture();
    const std::size_t position = fixture.find("3C");
    CHECK(position != std::string::npos);
    fixture[position] = 'Z';
    const auto invalid = piggy::project::loadProjectXml(fixture);
    CHECK(!invalid);

    const auto compressed = piggy::project::loadProjectXml("not xml");
    CHECK(!compressed);
    CHECK(compressed.error == piggy::project::ProjectLoadError::InvalidXml);
}

void testLegacyCompressedProjectImport()
{
    const std::string xml = makeProjectFixture();
    std::vector<unsigned char> input(xml.begin(), xml.end());
    std::vector<unsigned char> compressed(input.size() * 2 + 16);
    const int compressedSize = LZ_Compress(
        input.data(), compressed.data() + 4,
        static_cast<unsigned int>(input.size()));
    CHECK(compressedSize > 0);
    const std::uint32_t size = static_cast<std::uint32_t>(input.size());
    compressed[0] = static_cast<unsigned char>(size);
    compressed[1] = static_cast<unsigned char>(size >> 8);
    compressed[2] = static_cast<unsigned char>(size >> 16);
    compressed[3] = static_cast<unsigned char>(size >> 24);
    compressed.resize(static_cast<std::size_t>(compressedSize) + 4);

    const auto result = piggy::project::loadProjectBytes(compressed);
    CHECK(result);
    CHECK(result && result.snapshot->settings.tempo == 142);

    compressed.back() = compressed[0];
    compressed.push_back(0x80);
    const auto malformed = piggy::project::loadProjectBytes(compressed);
    CHECK(!malformed);
}

} // namespace

int runProjectCodecTests()
{
    testExactCustomProjectImport();
    testRejectsBadBuffersAndCompressedInput();
    testLegacyCompressedProjectImport();
    return failures;
}
