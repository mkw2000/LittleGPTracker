#include "project/ProjectCodec.hpp"

#include "Externals/Compression/lz.h"

#include <libxml/parser.h>
#include <libxml/tree.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <sstream>
#include <string_view>
#include <utility>

namespace piggy::project {
namespace {

constexpr std::uint64_t kMaximumProjectBytes = 16ULL * 1024ULL * 1024ULL;

class XmlElement {
public:
    XmlElement() noexcept = default;
    explicit XmlElement(xmlNodePtr node) noexcept : node_(node) {}

    explicit operator bool() const noexcept { return node_ != nullptr; }

    std::string name() const
    {
        return node_ == nullptr || node_->name == nullptr ? std::string() :
            reinterpret_cast<const char*>(node_->name);
    }

    std::string attribute(const char* key) const
    {
        if (node_ == nullptr) return {};
        xmlChar* value = xmlGetProp(node_, BAD_CAST key);
        if (value == nullptr) return {};
        std::string result(reinterpret_cast<const char*>(value));
        xmlFree(value);
        return result;
    }

    std::string text() const
    {
        if (node_ == nullptr) return {};
        xmlChar* value = xmlNodeGetContent(node_);
        if (value == nullptr) return {};
        std::string result(reinterpret_cast<const char*>(value));
        xmlFree(value);
        return result;
    }

    XmlElement first(const char* requested = nullptr) const noexcept
    {
        for (xmlNodePtr node = node_ == nullptr ? nullptr : node_->children;
             node != nullptr; node = node->next) {
            if (node->type != XML_ELEMENT_NODE) continue;
            if (requested == nullptr || xmlStrEqual(node->name,
                                                    BAD_CAST requested))
                return XmlElement(node);
        }
        return XmlElement();
    }

    XmlElement next(const char* requested = nullptr) const noexcept
    {
        for (xmlNodePtr node = node_ == nullptr ? nullptr : node_->next;
             node != nullptr; node = node->next) {
            if (node->type != XML_ELEMENT_NODE) continue;
            if (requested == nullptr || xmlStrEqual(node->name,
                                                    BAD_CAST requested))
                return XmlElement(node);
        }
        return XmlElement();
    }

private:
    xmlNodePtr node_ = nullptr;
};

ProjectLoadResult fail(ProjectLoadError error, std::string detail)
{
    ProjectLoadResult result;
    result.error = error;
    result.detail = std::move(detail);
    return result;
}

int hexDigit(char value) noexcept
{
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'A' && value <= 'F') return value - 'A' + 10;
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

bool parseInt(const char* text, std::int32_t& value) noexcept;

bool parseHexIdentifier(const char* text, std::size_t maximum,
                        std::size_t& value) noexcept
{
    if (text == nullptr || text[0] == 0 || text[1] == 0 || text[2] != 0)
        return false;
    const int high = hexDigit(text[0]);
    const int low = hexDigit(text[1]);
    if (high < 0 || low < 0) return false;
    value = static_cast<std::size_t>((high << 4) | low);
    return value < maximum;
}

bool readHexBuffer(XmlElement element, std::size_t expected,
                   std::vector<std::uint8_t>& output)
{
    output.clear();
    output.reserve(expected);
    for (XmlElement data = element.first(); data; data = data.next()) {
        if (data.name() != "DATA") continue;
        std::int32_t repeated = 0;
        const std::string repeatedText = data.attribute("VALUE");
        if (!repeatedText.empty()) {
            std::int32_t length = 0;
            const std::string lengthText = data.attribute("LENGTH");
            if (!parseInt(repeatedText.c_str(), repeated) ||
                !parseInt(lengthText.c_str(), length) ||
                repeated < 0 || repeated > 255 || length < 0 ||
                static_cast<std::size_t>(length) > expected - output.size()) {
                return false;
            }
            output.insert(output.end(), static_cast<std::size_t>(length),
                          static_cast<std::uint8_t>(repeated));
            continue;
        }
        const std::string text = data.text();
        if (text.empty()) continue;
        const std::string_view encoded(text);
        if ((encoded.size() & 1U) != 0 ||
            encoded.size() / 2 > expected - output.size()) {
            return false;
        }
        for (std::size_t offset = 0; offset < encoded.size(); offset += 2) {
            const int high = hexDigit(encoded[offset]);
            const int low = hexDigit(encoded[offset + 1]);
            if (high < 0 || low < 0) return false;
            output.push_back(static_cast<std::uint8_t>((high << 4) | low));
        }
    }
    return output.size() == expected;
}

XmlElement child(XmlElement parent, const char* name)
{
    return parent.first(name);
}

bool parseInt(const char* text, std::int32_t& value) noexcept
{
    if (text == nullptr || *text == 0) return false;
    errno = 0;
    char* end = nullptr;
    const long parsed = std::strtol(text, &end, 10);
    if (errno != 0 || end == text || *end != 0 ||
        parsed < std::numeric_limits<std::int32_t>::min() ||
        parsed > std::numeric_limits<std::int32_t>::max()) {
        return false;
    }
    value = static_cast<std::int32_t>(parsed);
    return true;
}

bool parseBool(const char* text, bool& value) noexcept
{
    if (text == nullptr) return false;
    const std::string input(text);
    if (input == "false" || input == "0") value = false;
    else if (input == "true" || input == "1") value = true;
    else return false;
    return true;
}

CommandCode commandAt(const std::vector<std::uint8_t>& bytes,
                      std::size_t cell) noexcept
{
    const std::size_t offset = cell * 4;
    return CommandCode(static_cast<char>(bytes[offset]),
                       static_cast<char>(bytes[offset + 1]),
                       static_cast<char>(bytes[offset + 2]),
                       static_cast<char>(bytes[offset + 3]));
}

std::uint16_t parameterAt(const std::vector<std::uint8_t>& bytes,
                          std::size_t cell) noexcept
{
    const std::size_t offset = cell * 2;
    return static_cast<std::uint16_t>(bytes[offset] << 8 |
                                      bytes[offset + 1]);
}

bool loadSong(XmlElement element, ProjectSnapshot& snapshot,
              std::string& detail)
{
    struct BufferRequest {
        const char* name;
        std::size_t length;
        std::vector<std::uint8_t> bytes;
    } requests[] = {
        {"SONG", kSongRowCount * kSongTrackCount, {}},
        {"CHAINS", kChainCount * kChainRowCount, {}},
        {"TRANSPOSES", kChainCount * kChainRowCount, {}},
        {"NOTES", kPhraseCount * kPhraseRowCount, {}},
        {"INSTRUMENTS", kPhraseCount * kPhraseRowCount, {}},
        {"COMMAND1", kPhraseCount * kPhraseRowCount * 4, {}},
        {"PARAM1", kPhraseCount * kPhraseRowCount * 2, {}},
        {"COMMAND2", kPhraseCount * kPhraseRowCount * 4, {}},
        {"PARAM2", kPhraseCount * kPhraseRowCount * 2, {}},
    };
    for (BufferRequest& request : requests) {
        if (!readHexBuffer(child(element, request.name), request.length,
                           request.bytes)) {
            detail = std::string("SONG/") + request.name;
            return false;
        }
    }

    for (std::size_t row = 0; row < kSongRowCount; ++row)
        for (std::size_t track = 0; track < kSongTrackCount; ++track)
            snapshot.song[row].chains[track] =
                requests[0].bytes[track + kSongTrackCount * row];
    for (std::size_t chain = 0; chain < kChainCount; ++chain)
        for (std::size_t row = 0; row < kChainRowCount; ++row) {
            const std::size_t index = chain * kChainRowCount + row;
            snapshot.chains[chain][row].phrase = requests[1].bytes[index];
            snapshot.chains[chain][row].transpose = requests[2].bytes[index];
        }
    for (std::size_t phrase = 0; phrase < kPhraseCount; ++phrase)
        for (std::size_t row = 0; row < kPhraseRowCount; ++row) {
            const std::size_t index = phrase * kPhraseRowCount + row;
            PhraseRow& destination = snapshot.phrases[phrase][row];
            destination.note = requests[3].bytes[index];
            destination.instrument = requests[4].bytes[index];
            destination.commands[0] =
                {commandAt(requests[5].bytes, index),
                 parameterAt(requests[6].bytes, index)};
            destination.commands[1] =
                {commandAt(requests[7].bytes, index),
                 parameterAt(requests[8].bytes, index)};
        }
    return true;
}

bool loadTables(XmlElement element, ProjectSnapshot& snapshot,
                std::string& detail)
{
    if (!element) return true;
    for (XmlElement table = element.first("TABLE");
         table; table = table.next("TABLE")) {
        std::size_t id = 0;
        const std::string idText = table.attribute("ID");
        if (!parseHexIdentifier(idText.c_str(), kTableCount, id)) {
            detail = "TABLES/TABLE ID";
            return false;
        }
        for (std::size_t lane = 0; lane < kTableLaneCount; ++lane) {
            const std::string commandName = "CMD" + std::to_string(lane + 1);
            const std::string parameterName =
                "PARAM" + std::to_string(lane + 1);
            std::vector<std::uint8_t> commands;
            std::vector<std::uint8_t> parameters;
            if (!readHexBuffer(child(table, commandName.c_str()),
                               kTableRowCount * 4, commands) ||
                !readHexBuffer(child(table, parameterName.c_str()),
                               kTableRowCount * 2, parameters)) {
                detail = "TABLES/TABLE " + std::to_string(id);
                return false;
            }
            for (std::size_t row = 0; row < kTableRowCount; ++row)
                snapshot.tables[id][row].lanes[lane] =
                    {commandAt(commands, row), parameterAt(parameters, row)};
        }
    }
    return true;
}

void setProjectParameter(ProjectSnapshot& snapshot, const char* name,
                         const char* value)
{
    if (name == nullptr || value == nullptr) return;
    std::int32_t integer = 0;
    bool boolean = false;
    if (std::string(name) == "tempo" && parseInt(value, integer))
        snapshot.settings.tempo = integer;
    else if (std::string(name) == "master" && parseInt(value, integer))
        snapshot.settings.masterVolume = integer;
    else if (std::string(name) == "pregain" && parseInt(value, integer))
        snapshot.settings.pregain = integer;
    else if (std::string(name) == "softclip" && parseInt(value, integer))
        snapshot.settings.softClip = integer;
    else if (std::string(name) == "softclipGain" && parseInt(value, integer))
        snapshot.settings.softClipGain = integer;
    else if (std::string(name) == "wrap" && parseBool(value, boolean))
        snapshot.settings.wrap = boolean;
    else if (std::string(name) == "transpose" && parseInt(value, integer))
        snapshot.settings.transpose = integer;
    else if (std::string(name) == "midi") snapshot.settings.midiDevice = value;
    else snapshot.settings.unknownValues[name] = value;
}

std::int32_t namedIndex(const char* value,
                        std::initializer_list<const char*> names,
                        std::int32_t fallback = 0)
{
    if (value == nullptr) return fallback;
    std::int32_t index = 0;
    for (const char* name : names) {
        if (std::string(value) == name) return index;
        ++index;
    }
    std::int32_t numeric = fallback;
    return parseInt(value, numeric) ? numeric : fallback;
}

void parseSliceMarkers(const char* value, std::vector<std::uint32_t>& markers)
{
    markers.clear();
    if (value == nullptr || *value == 0) return;
    std::stringstream input(value);
    std::string token;
    while (std::getline(input, token, ',')) {
        char* end = nullptr;
        errno = 0;
        const unsigned long marker = std::strtoul(token.c_str(), &end, 16);
        if (errno != 0 || end == token.c_str() || *end != 0 ||
            marker > std::numeric_limits<std::uint32_t>::max()) {
            markers.clear();
            return;
        }
        markers.push_back(static_cast<std::uint32_t>(marker));
    }
}

void setSampleParameter(SampleInstrumentSnapshot& sample, NamedValues& unknown,
                        const char* name, const char* value)
{
    if (name == nullptr || value == nullptr) return;
    std::int32_t integer = 0;
    bool boolean = false;
#define PIGGY_INT(NAME, FIELD)                                                 \
    if (std::string(name) == NAME && parseInt(value, integer)) {               \
        sample.FIELD = integer; return;                                         \
    }
    if (std::string(name) == "sample") { sample.sampleFileName = value; return; }
    PIGGY_INT("volume", volume)
    if (std::string(name) == "interpol") {
        sample.interpolation = namedIndex(value, {"linear", "none"}); return;
    }
    PIGGY_INT("crush", crush)
    PIGGY_INT("crushdrive", crushDrive)
    PIGGY_INT("downsample", downsample)
    PIGGY_INT("root note", rootNote)
    PIGGY_INT("fine tune", fineTune)
    PIGGY_INT("pan", pan)
    PIGGY_INT("filter cut", filterCutoff)
    PIGGY_INT("filter res", filterResonance)
    PIGGY_INT("filter type", filterType)
    if (std::string(name) == "filter mode") {
        sample.filterMode = namedIndex(value, {"original", "bassy", "scream"});
        return;
    }
    PIGGY_INT("attenuate", attenuation)
    PIGGY_INT("start", startFrame)
    if (std::string(name) == "loopmode") {
        sample.loopMode = static_cast<SampleLoopMode>(namedIndex(
            value, {"none", "loop", "ping pong", "oscillator", "looper sync"}));
        return;
    }
    PIGGY_INT("slices", sliceCount)
    if (std::string(name) == "slice markers") {
        parseSliceMarkers(value, sample.manualSliceMarkers); return;
    }
    PIGGY_INT("loopstart", loopStartFrame)
    PIGGY_INT("end", endFrame)
    PIGGY_INT("table", table)
    if (std::string(name) == "table automation" && parseBool(value, boolean)) {
        sample.tableAutomation = boolean; return;
    }
    PIGGY_INT("feedback tune", feedbackTune)
    PIGGY_INT("feedback mix", feedbackMix)
    if (std::string(name) == "reverb") {
        sample.renderedReverbPreset = namedIndex(
            value, {"room", "hall", "spring", "church"}); return;
    }
    PIGGY_INT("reverb tail", renderedReverbTailMs)
    PIGGY_INT("effect amount", renderedReverbWetPercent)
    PIGGY_INT("echo send", echoSend)
    PIGGY_INT("echo delay", echoDelaySixteenths)
    PIGGY_INT("echo feedback", echoFeedback)
    if (std::string(name) == "echo ping pong" && parseBool(value, boolean)) {
        sample.echoPingPong = boolean; return;
    }
#undef PIGGY_INT
    unknown[name] = value;
}

void setMidiParameter(MidiInstrumentSnapshot& midi, NamedValues& unknown,
                      const char* name, const char* value)
{
    std::int32_t integer = 0;
    bool boolean = false;
    if (name == nullptr || value == nullptr) return;
    if (std::string(name) == "channel" && parseInt(value, integer))
        midi.channel = integer;
    else if (std::string(name) == "note length" && parseInt(value, integer))
        midi.noteLengthTicks = integer;
    else if (std::string(name) == "volume" && parseInt(value, integer))
        midi.volume = integer;
    else if (std::string(name) == "table" && parseInt(value, integer))
        midi.table = integer;
    else if (std::string(name) == "table automation" &&
             parseBool(value, boolean)) midi.tableAutomation = boolean;
    else unknown[name] = value;
}

bool loadInstruments(XmlElement element, ProjectSnapshot& snapshot,
                     std::string& detail)
{
    if (!element) return true;
    for (XmlElement instrument = element.first("INSTRUMENT");
         instrument; instrument = instrument.next("INSTRUMENT")) {
        std::size_t id = 0;
        const std::string idText = instrument.attribute("ID");
        if (!parseHexIdentifier(idText.c_str(), kInstrumentCount,
                                id)) {
            detail = "INSTRUMENTBANK/INSTRUMENT ID";
            return false;
        }
        InstrumentSnapshot& destination = snapshot.instruments[id];
        const std::string type = instrument.attribute("TYPE");
        destination.persistedTypeName = type.empty()
            ? (id < kSampleInstrumentCount ? "Sample" : "Midi") : type;
        if (destination.persistedTypeName == "Sample")
            destination.kind = InstrumentKind::Sample;
        else if (destination.persistedTypeName == "Midi")
            destination.kind = InstrumentKind::Midi;
        else destination.kind = InstrumentKind::Unknown;

        for (XmlElement parameter = instrument.first("PARAM");
             parameter; parameter = parameter.next("PARAM")) {
            const std::string parameterName = parameter.attribute("NAME");
            const std::string parameterValue = parameter.attribute("VALUE");
            if (destination.kind == InstrumentKind::Sample)
                setSampleParameter(destination.sample,
                    destination.unknownParameters,
                    parameterName.c_str(), parameterValue.c_str());
            else if (destination.kind == InstrumentKind::Midi)
                setMidiParameter(destination.midi,
                    destination.unknownParameters,
                    parameterName.c_str(), parameterValue.c_str());
            else {
                if (!parameterName.empty())
                    destination.unknownParameters[parameterName] =
                        parameterValue;
            }
        }
    }
    return true;
}

bool loadGrooves(XmlElement element, ProjectSnapshot& snapshot)
{
    if (!element) return true;
    std::vector<std::uint8_t> bytes;
    if (!readHexBuffer(child(element, "DATA"),
                       kGrooveCount * kGrooveRowCount, bytes)) return false;
    for (std::size_t groove = 0; groove < kGrooveCount; ++groove)
        for (std::size_t row = 0; row < kGrooveRowCount; ++row)
            snapshot.grooves[groove].ticks[row] =
                bytes[groove * kGrooveRowCount + row];
    return true;
}

bool loadMixer(XmlElement element, ProjectSnapshot& snapshot,
               std::string& detail)
{
    if (!element) return true;
    std::vector<std::uint8_t> bytes;
    if (!readHexBuffer(child(element, "BUS"), kSongTrackCount, bytes)) {
        detail = "MIXER/BUS"; return false;
    }
    for (std::size_t track = 0; track < kSongTrackCount; ++track)
        snapshot.mixer.bus[track] = static_cast<std::int8_t>(bytes[track]);
    if (!readHexBuffer(child(element, "VOL"), kSongTrackCount, bytes)) {
        detail = "MIXER/VOL"; return false;
    }
    std::copy(bytes.begin(), bytes.end(), snapshot.mixer.volume.begin());
    if (!readHexBuffer(child(element, "HPF"), kSongTrackCount, bytes)) {
        detail = "MIXER/HPF"; return false;
    }
    std::copy(bytes.begin(), bytes.end(), snapshot.mixer.highPass.begin());

    // Current Mixer::SaveContent persists only eight raw bytes from its
    // uint16 LPF array. Preserve the four complete little-endian values and
    // leave the remaining defaults intact until the legacy format is fixed.
    if (!readHexBuffer(child(element, "LPF"), kSongTrackCount, bytes)) {
        detail = "MIXER/LPF"; return false;
    }
    for (std::size_t track = 0; track < kSongTrackCount / 2; ++track)
        snapshot.mixer.lowPass[track] = static_cast<std::uint16_t>(
            bytes[track * 2] | bytes[track * 2 + 1] << 8);
    return true;
}

} // namespace

ProjectLoadResult loadProjectXml(const std::string& xml)
{
    if (xml.size() > kMaximumProjectBytes)
        return fail(ProjectLoadError::FileTooLarge, "project exceeds 16 MiB");
    xmlDocPtr rawDocument = xmlReadMemory(
        xml.data(), static_cast<int>(xml.size()), "project.lgptsav", nullptr,
        XML_PARSE_NONET | XML_PARSE_NOBLANKS);
    if (rawDocument == nullptr)
        return fail(ProjectLoadError::InvalidXml, "XML parser rejected file");
    std::unique_ptr<xmlDoc, void (*)(xmlDocPtr)> document(
        rawDocument, xmlFreeDoc);
    XmlElement root(xmlDocGetRootElement(document.get()));
    if (!root || root.name() != "LITTLEGPTRACKER")
        return fail(ProjectLoadError::MissingRoot, "LITTLEGPTRACKER");

    std::unique_ptr<ProjectSnapshot> snapshot(new ProjectSnapshot());
    std::string detail;
    XmlElement project = root.first("PROJECT");
    if (project) {
        const std::string version = project.attribute("VERSION");
        if (!version.empty()) snapshot->settings.formatVersion = version;
        std::int32_t ratio = 1;
        const std::string ratioText = project.attribute("TABLERATIO");
        if (!ratioText.empty() && parseInt(ratioText.c_str(), ratio))
            snapshot->settings.tableRatio = ratio;
        for (XmlElement parameter = project.first("PARAMETER");
             parameter; parameter = parameter.next("PARAMETER")) {
            const std::string name = parameter.attribute("NAME");
            const std::string value = parameter.attribute("VALUE");
            setProjectParameter(*snapshot, name.c_str(), value.c_str());
        }
    }

    XmlElement song = root.first("SONG");
    if (!song || !loadSong(song, *snapshot, detail))
        return fail(ProjectLoadError::InvalidHexBuffer,
                    detail.empty() ? "SONG" : detail);
    if (!loadTables(root.first("TABLES"), *snapshot, detail))
        return fail(ProjectLoadError::InvalidHexBuffer, detail);
    if (!loadGrooves(root.first("GROOVES"), *snapshot))
        return fail(ProjectLoadError::InvalidHexBuffer, "GROOVES/DATA");
    if (!loadMixer(root.first("MIXER"), *snapshot, detail))
        return fail(ProjectLoadError::InvalidHexBuffer, detail);
    if (!loadInstruments(root.first("INSTRUMENTBANK"),
                         *snapshot, detail))
        return fail(ProjectLoadError::InvalidIdentifier, detail);

    const ValidationResult validation = validate(*snapshot);
    if (!validation.valid())
        return fail(ProjectLoadError::ValidationFailed,
                    std::to_string(validation.errorCount()) +
                    " structural validation error(s)");

    ProjectLoadResult result;
    result.snapshot = std::move(snapshot);
    return result;
}

ProjectLoadResult loadProjectFile(const std::string& path)
{
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) return fail(ProjectLoadError::FileOpenFailed, path);
    const std::streamoff length = stream.tellg();
    if (length <= 0) return fail(ProjectLoadError::InvalidXml, "empty file");
    if (static_cast<std::uint64_t>(length) > kMaximumProjectBytes)
        return fail(ProjectLoadError::FileTooLarge, path);
    std::vector<std::uint8_t> data(static_cast<std::size_t>(length));
    stream.seekg(0, std::ios::beg);
    if (!stream.read(reinterpret_cast<char*>(data.data()), length))
        return fail(ProjectLoadError::InvalidXml, "short read");
    return loadProjectBytes(data);
}

ProjectLoadResult loadProjectBytes(const std::vector<std::uint8_t>& bytes)
{
    if (bytes.empty()) return fail(ProjectLoadError::InvalidXml, "empty file");
    if (bytes.size() > kMaximumProjectBytes)
        return fail(ProjectLoadError::FileTooLarge, "project data");
    if (bytes[0] == '<')
        return loadProjectXml(std::string(bytes.begin(), bytes.end()));
    if (bytes.size() <= sizeof(std::uint32_t))
        return fail(ProjectLoadError::LegacyCompressedUnsupported,
                    "truncated legacy header");

    const std::uint32_t unpackedSize =
        static_cast<std::uint32_t>(bytes[0]) |
        static_cast<std::uint32_t>(bytes[1]) << 8 |
        static_cast<std::uint32_t>(bytes[2]) << 16 |
        static_cast<std::uint32_t>(bytes[3]) << 24;
    if (unpackedSize == 0 || unpackedSize > kMaximumProjectBytes)
        return fail(ProjectLoadError::LegacyCompressedUnsupported,
                    "invalid legacy output size");
    std::vector<std::uint8_t> unpacked(unpackedSize);
    const int result = LZ_UncompressSafe(
        bytes.data() + sizeof(std::uint32_t),
        static_cast<unsigned int>(bytes.size() - sizeof(std::uint32_t)),
        unpacked.data(), unpackedSize);
    if (result != static_cast<int>(unpackedSize))
        return fail(ProjectLoadError::LegacyCompressedUnsupported,
                    "malformed legacy stream");
    return loadProjectXml(std::string(unpacked.begin(), unpacked.end()));
}

const char* projectLoadErrorMessage(ProjectLoadError error) noexcept
{
    switch (error) {
    case ProjectLoadError::None: return "ready";
    case ProjectLoadError::FileOpenFailed: return "could not open project";
    case ProjectLoadError::FileTooLarge: return "project exceeds 16 MiB";
    case ProjectLoadError::InvalidXml: return "invalid project XML";
    case ProjectLoadError::MissingRoot: return "missing project root";
    case ProjectLoadError::InvalidHexBuffer: return "invalid project buffer";
    case ProjectLoadError::InvalidIdentifier: return "invalid project ID";
    case ProjectLoadError::InvalidValue: return "invalid project value";
    case ProjectLoadError::ValidationFailed: return "invalid project structure";
    case ProjectLoadError::LegacyCompressedUnsupported:
        return "invalid legacy compressed project";
    }
    return "unknown project error";
}

} // namespace piggy::project
