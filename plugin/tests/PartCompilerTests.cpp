#include "project/PartCompiler.hpp"

#include <iostream>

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

void testArrangedPartProjection()
{
    piggy::project::ProjectSnapshot project;
    project.song[4].chains[2] = 7;
    project.chains[7][3].phrase = 9;
    project.chains[7][3].transpose = 0xFE;
    project.phrases[9][0].note = 62;
    project.phrases[9][0].instrument = 5;
    project.phrases[9][0].commands[0] = {
        piggy::project::CommandCode('P', 'R', 'O', 'B'), 0x0080};
    project.phrases[9][0].commands[1] = {
        piggy::project::CommandCode('T', 'A', 'B', 'L'), 0x0004};
    project.tables[4][0].lanes[2] = {
        piggy::project::CommandCode('P', 'L', 'O', 'F'), 0x2001};
    project.instruments[5].sample.sampleFileName = "break.wav";

    const auto part = piggy::project::compileFirstPart(project);
    CHECK(part.songRow == 4);
    CHECK(part.songTrack == 2);
    CHECK(part.chain == 7);
    CHECK(part.chainRow == 3);
    CHECK(part.phraseIndex == 9);
    CHECK(part.phrase[0].note == 60);
    CHECK(part.phrase[0].probability == 0x80);
    CHECK(part.instrumentIndex == 5);
    CHECK(part.sampleInstrument.sampleFileName == "break.wav");
    CHECK(part.tableIndex == 4);
    CHECK(part.table[0].lanes[2].is("PLOF"));
}

} // namespace

int runPartCompilerTests()
{
    testArrangedPartProjection();
    return failures;
}
