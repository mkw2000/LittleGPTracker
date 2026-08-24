#include "DistrhoUI.hpp"
#include "DistrhoPluginInfo.h"

#include "core/PhraseState.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

START_NAMESPACE_DISTRHO

namespace {

constexpr unsigned char kPiggyFont[8 * 8 * 128] = {
#include "Resources/original.txt"
};

struct Rgb {
    int red;
    int green;
    int blue;
};

constexpr Rgb kBackground{0x1D, 0x0A, 0x1F};
constexpr Rgb kForeground{0xF5, 0xEB, 0xFF};
constexpr Rgb kHighlight{0xDB, 0x33, 0xDB};
constexpr Rgb kDim{0x85, 0x3B, 0x6F};
constexpr Rgb kCursor{0xFF, 0x00, 0xDD};
constexpr Rgb kPlay{0xBA, 0x28, 0xF9};

std::string noteName(std::uint8_t note)
{
    if (note == piggy::host::kNoNote) return "---";
    static constexpr const char* names[12] = {
        "C-", "C#", "D-", "D#", "E-", "F-",
        "F#", "G-", "G#", "A-", "A#", "B-"
    };
    char output[4]{};
    std::snprintf(output, sizeof(output), "%s%d", names[note % 12],
                  static_cast<int>(note / 12));
    return output;
}

} // namespace

class PiggyUI final : public UI {
public:
    PiggyUI()
        : UI(DISTRHO_UI_DEFAULT_WIDTH, DISTRHO_UI_DEFAULT_HEIGHT),
          phrase_(piggy::host::makeDefaultPhrase())
    {
        setGeometryConstraints(640, 480, true);
    }

protected:
    void parameterChanged(uint32_t index, float value) override
    {
        if (index == kPiggyParameterPlayhead) {
            playhead_ = std::clamp<int>(
                static_cast<int>(std::lround(value)), 0, 15);
        } else if (index == kPiggyParameterOutputMode) {
            outputMode_ = std::clamp<int>(
                static_cast<int>(std::lround(value)), 0, 2);
        } else if (index >= kPiggyParameterTableLane1 &&
                   index <= kPiggyParameterTableLane3) {
            tablePlayheads_[index - kPiggyParameterTableLane1] =
                std::clamp<int>(static_cast<int>(std::lround(value)), 0, 15);
        }
        repaint();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (value == nullptr) return;
        if (std::strcmp(key, PIGGY_STATE_PHRASE) == 0) {
            piggy::host::Phrase decoded;
            if (piggy::host::decodePhrase(value, decoded))
                phrase_ = decoded;
        } else if (std::strcmp(key, PIGGY_STATE_SAMPLE_PATH) == 0) {
            sampleName_ = baseName(value);
            if (sampleName_.empty()) sampleName_ = "NO SAMPLE";
        } else if (std::strcmp(key, PIGGY_STATE_TABLE) == 0) {
            piggy::host::Table decoded;
            if (piggy::host::decodeTable(value, decoded)) table_ = decoded;
        } else if (std::strcmp(key, PIGGY_STATE_PROJECT_PATH) == 0) {
            projectName_ = baseName(value);
            if (projectName_.empty()) projectName_ = "NO PROJECT";
        } else if (std::strcmp(key, PIGGY_STATE_MODE) == 0) {
            projectMode_ = std::strcmp(value, "project") == 0;
        } else {
            return;
        }
            repaint();
    }

    void onNanoDisplay() override
    {
        const float scale = std::min(getWidth() / 320.0f,
                                     getHeight() / 240.0f);
        const float offsetX = (getWidth() - 320.0f * scale) * 0.5f;
        const float offsetY = (getHeight() - 240.0f * scale) * 0.5f;

        beginPath();
        fillColor(kBackground.red, kBackground.green, kBackground.blue);
        rect(0.0f, 0.0f, static_cast<float>(getWidth()),
             static_cast<float>(getHeight()));
        fill();
        closePath();

        drawText(offsetX, offsetY, scale, 1, 1, "PIGGY", kCursor);
        drawText(offsetX, offsetY, scale, 8, 1,
                 projectMode_ ? "PROJECT PLAYBACK / 8 TRACKS" :
                 page_ == Page::Phrase ? "HOST PHRASE 00" : "TABLE 00 / 3 LANES",
                 kForeground);
        drawText(offsetX, offsetY, scale, 30, 1,
                 outputModeLabel(), kHighlight);
        std::string sampleLabel = "SMP:" + sampleName_;
        if (sampleLabel.size() > 22)
            sampleLabel = sampleLabel.substr(0, 19) + "...";
        drawText(offsetX, offsetY, scale, 1, 2,
                 sampleLabel.c_str(), kForeground);
        drawText(offsetX, offsetY, scale, 25, 2,
                 "[L] LOAD WAV", kHighlight);
        drawText(offsetX, offsetY, scale, 1, 3,
                 page_ == Page::Phrase
                    ? "ROW NOTE INS CMD1 PARA CMD2 PARA PROB"
                    : "ROW CMD1 PARA   CMD2 PARA   CMD3 PARA", kDim);

        for (int row = 0; row < 16; ++row) {
            const float logicalY = 34.0f + static_cast<float>(row * 11);
            if (row == cursor_) {
                drawRect(offsetX, offsetY, scale, 5.0f, logicalY - 1.0f,
                         310.0f, 10.0f, kCursor, 0.22f);
            } else if ((page_ == Page::Phrase && row == playhead_) ||
                       (page_ == Page::Table && tableRowPlaying(row))) {
                drawRect(offsetX, offsetY, scale, 5.0f, logicalY - 1.0f,
                         310.0f, 10.0f, kPlay, 0.16f);
            }

            if (row == cursor_) {
                const auto bounds = selectionBounds();
                drawRect(offsetX, offsetY, scale, bounds[0], logicalY - 1.0f,
                         bounds[1], 10.0f, kCursor, 0.42f);
            }

            char rowNumber[3]{};
            std::snprintf(rowNumber, sizeof(rowNumber), "%02X", row);
            drawTextPixels(offsetX, offsetY, scale, 8.0f, logicalY,
                           rowNumber,
                           (page_ == Page::Phrase && row == playhead_) ||
                           (page_ == Page::Table && tableRowPlaying(row))
                               ? kPlay : kDim);

            if (page_ == Page::Phrase) drawPhraseRow(
                offsetX, offsetY, scale, logicalY, row);
            else drawTableRow(offsetX, offsetY, scale, logicalY, row);
        }

        std::string projectLabel = "PRJ:" + projectName_;
        if (projectLabel.size() > 20)
            projectLabel = projectLabel.substr(0, 17) + "...";
        drawText(offsetX, offsetY, scale, 1, 26,
                 projectLabel.c_str(), kDim);
        drawText(offsetX, offsetY, scale, 22, 26,
                 "[P] LOAD PROJECT", kHighlight);
        drawText(offsetX, offsetY, scale, 1, 27,
                 projectMode_ ? "PROJECT IS READ ONLY IN THIS EDITOR" :
                 "T PAGE TAB FIELD  LEFT/RIGHT VALUE", kForeground);
        drawText(offsetX, offsetY, scale, 1, 29,
                 projectMode_ ? "L LOAD WAV TO EDIT A PART  P RELOAD" :
                 "A EDIT C COMMAND S CLEAR L LOAD WAV", kDim);
    }

    bool onKeyboard(const KeyboardEvent& event) override
    {
        if (!event.press) return false;

        using namespace DGL_NAMESPACE;
        switch (event.key) {
        case kKeyUp:
            cursor_ = (cursor_ + 15) % 16;
            break;
        case kKeyDown:
            cursor_ = (cursor_ + 1) % 16;
            break;
        case kKeyLeft:
            if (projectMode_) break;
            changeValue(-1);
            break;
        case kKeyRight:
            if (projectMode_) break;
            changeValue(1);
            break;
        case kKeyTab:
            column_ = (column_ + 1) % 6;
            break;
        case 'a':
        case kKeyEnter:
        case kKeySpace:
            if (projectMode_) break;
            activateField();
            break;
        case 's':
        case kKeyDelete:
        case kKeyBackspace:
            if (projectMode_) break;
            clearField();
            break;
        case 'c':
            if (projectMode_) break;
            cycleCommand(1);
            break;
        case 't':
            page_ = page_ == Page::Phrase ? Page::Table : Page::Phrase;
            break;
        case 'l':
            requestStateFile(PIGGY_STATE_SAMPLE_PATH);
            break;
        case 'p':
            requestStateFile(PIGGY_STATE_PROJECT_PATH);
            break;
        default:
            return false;
        }

        repaint();
        return true;
    }

    bool onMouse(const MouseEvent& event) override
    {
        if (event.button != 1 || !event.press) return false;
        const float scale = std::min(getWidth() / 320.0f,
                                     getHeight() / 240.0f);
        const float offsetX = (getWidth() - 320.0f * scale) * 0.5f;
        const float offsetY = (getHeight() - 240.0f * scale) * 0.5f;
        const float logicalX = (event.pos.getX() - offsetX) / scale;
        const float logicalY = (event.pos.getY() - offsetY) / scale;
        if (logicalY >= 8.0f && logicalY < 28.0f && logicalX >= 190.0f) {
            requestStateFile(PIGGY_STATE_SAMPLE_PATH);
            return true;
        }
        if (logicalY >= 204.0f && logicalY < 216.0f && logicalX >= 168.0f) {
            requestStateFile(PIGGY_STATE_PROJECT_PATH);
            return true;
        }
        if (logicalX < 5.0f || logicalX > 315.0f ||
            logicalY < 33.0f || logicalY >= 210.0f) {
            return false;
        }

        const int row = static_cast<int>((logicalY - 33.0f) / 11.0f);
        if (row < 0 || row >= 16) return false;
        cursor_ = row;
        column_ = columnForX(logicalX);
        repaint();
        return true;
    }

private:
    enum class Page { Phrase, Table };

    static std::string baseName(const char* path)
    {
        const std::string value = path == nullptr ? "" : path;
        const std::size_t separator = value.find_last_of("/\\");
        return separator == std::string::npos
            ? value : value.substr(separator + 1);
    }

    const char* outputModeLabel() const noexcept
    {
        switch (outputMode_) {
        case kPiggyOutputAudio: return "AUDIO";
        case kPiggyOutputMidi: return "MIDI ";
        default: return "HYBRD";
        }
    }

    bool tableRowPlaying(int row) const noexcept
    {
        return tablePlayheads_[0] == row || tablePlayheads_[1] == row ||
               tablePlayheads_[2] == row;
    }

    std::array<float, 2> selectionBounds() const noexcept
    {
        static constexpr float phraseX[6] = {34, 94, 134, 182, 222, 278};
        static constexpr float phraseW[6] = {28, 34, 38, 34, 38, 22};
        static constexpr float tableX[6] = {34, 74, 122, 162, 210, 250};
        static constexpr float tableW[6] = {34, 38, 34, 38, 34, 38};
        return page_ == Page::Phrase
            ? std::array<float, 2>{{phraseX[column_], phraseW[column_]}}
            : std::array<float, 2>{{tableX[column_], tableW[column_]}};
    }

    int columnForX(float x) const noexcept
    {
        const float* positions;
        static constexpr float phrase[6] = {34, 94, 134, 182, 222, 278};
        static constexpr float table[6] = {34, 74, 122, 162, 210, 250};
        positions = page_ == Page::Phrase ? phrase : table;
        int best = 0;
        float distance = std::abs(x - positions[0]);
        for (int index = 1; index < 6; ++index) {
            const float candidate = std::abs(x - positions[index]);
            if (candidate < distance) {
                distance = candidate;
                best = index;
            }
        }
        return best;
    }

    piggy::host::CommandCell& selectedCommand() noexcept
    {
        if (page_ == Page::Phrase)
            return phrase_[cursor_].commands[column_ < 3 ? 0 : 1];
        return table_[cursor_].lanes[column_ / 2];
    }

    bool commandColumn() const noexcept
    {
        if (page_ == Page::Phrase) return column_ == 1 || column_ == 3;
        return (column_ & 1) == 0;
    }

    bool parameterColumn() const noexcept
    {
        if (page_ == Page::Phrase) return column_ == 2 || column_ == 4;
        return (column_ & 1) == 1;
    }

    void activateField()
    {
        if (page_ == Page::Phrase && column_ == 0) {
            if (phrase_[cursor_].note == piggy::host::kNoNote)
                phrase_[cursor_].note = 48;
            else phrase_[cursor_].note = piggy::host::kNoNote;
            publishPhrase();
        } else if (commandColumn()) {
            cycleCommand(1);
        } else {
            changeValue(1);
        }
    }

    void changeValue(int amount)
    {
        if (page_ == Page::Phrase && column_ == 0) {
            std::uint8_t& note = phrase_[cursor_].note;
            if (note == piggy::host::kNoNote) note = 48;
            else note = static_cast<std::uint8_t>(
                std::clamp<int>(static_cast<int>(note) + amount, 0, 127));
            publishPhrase();
        } else if (page_ == Page::Phrase && column_ == 5) {
            phrase_[cursor_].probability = static_cast<std::uint8_t>(
                std::clamp<int>(phrase_[cursor_].probability + amount, 0, 255));
            publishPhrase();
        } else if (commandColumn()) {
            cycleCommand(amount);
        } else if (parameterColumn()) {
            piggy::host::CommandCell& command = selectedCommand();
            command.parameter = static_cast<std::uint16_t>(
                command.parameter + amount);
            publishCurrentPage();
        }
    }

    void cycleCommand(int direction)
    {
        if (!commandColumn()) return;
        piggy::host::CommandCell& command = selectedCommand();
        command = piggy::host::cyclePerformanceCommand(command, direction);
        publishCurrentPage();
    }

    void clearField()
    {
        if (page_ == Page::Phrase && column_ == 0) {
            phrase_[cursor_].note = piggy::host::kNoNote;
        } else if (page_ == Page::Phrase && column_ == 5) {
            phrase_[cursor_].probability = 0xFF;
        } else if (parameterColumn()) {
            selectedCommand().parameter = 0;
        } else {
            selectedCommand() = piggy::host::CommandCell{};
        }
        publishCurrentPage();
    }

    void publishCurrentPage()
    {
        if (page_ == Page::Phrase) publishPhrase();
        else publishTable();
    }

    void publishPhrase()
    {
        const std::string encoded = piggy::host::encodePhrase(phrase_);
        setState(PIGGY_STATE_PHRASE, encoded.c_str());
    }

    void publishTable()
    {
        const std::string encoded = piggy::host::encodeTable(table_);
        setState(PIGGY_STATE_TABLE, encoded.c_str());
    }

    void drawPhraseRow(float offsetX, float offsetY, float scale,
                       float y, int row)
    {
        const auto& phraseRow = phrase_[row];
        const std::string note = noteName(phraseRow.note);
        drawTextPixels(offsetX, offsetY, scale, 36, y,
                       note.c_str(), kForeground);
        drawTextPixels(offsetX, offsetY, scale, 72, y, "00", kDim);
        drawCommand(offsetX, offsetY, scale, 96, 136, y,
                    phraseRow.commands[0]);
        drawCommand(offsetX, offsetY, scale, 184, 224, y,
                    phraseRow.commands[1]);
        char probability[3]{};
        std::snprintf(probability, sizeof(probability), "%02X",
                      phraseRow.probability);
        drawTextPixels(offsetX, offsetY, scale, 280, y,
                       probability, kHighlight);
    }

    void drawTableRow(float offsetX, float offsetY, float scale,
                      float y, int row)
    {
        drawCommand(offsetX, offsetY, scale, 36, 76, y,
                    table_[row].lanes[0]);
        drawCommand(offsetX, offsetY, scale, 124, 164, y,
                    table_[row].lanes[1]);
        drawCommand(offsetX, offsetY, scale, 212, 252, y,
                    table_[row].lanes[2]);
    }

    void drawCommand(float offsetX, float offsetY, float scale,
                     float commandX, float parameterX, float y,
                     const piggy::host::CommandCell& command)
    {
        const std::string name = piggy::host::commandName(command);
        char parameter[5]{};
        std::snprintf(parameter, sizeof(parameter), "%04X", command.parameter);
        drawTextPixels(offsetX, offsetY, scale, commandX, y,
                       name.c_str(), command.empty() ? kDim : kForeground);
        drawTextPixels(offsetX, offsetY, scale, parameterX, y,
                       parameter, command.empty() ? kDim : kHighlight);
    }

    void drawText(float offsetX, float offsetY, float scale,
                  int column, int row, const char* text, Rgb color)
    {
        drawTextPixels(offsetX, offsetY, scale,
                       static_cast<float>(column * 8),
                       static_cast<float>(row * 8), text, color);
    }

    void drawTextPixels(float offsetX, float offsetY, float scale,
                        float x, float y, const char* text, Rgb color)
    {
        beginPath();
        fillColor(color.red, color.green, color.blue);
        float cursorX = x;
        for (const unsigned char* character =
                 reinterpret_cast<const unsigned char*>(text);
             *character != 0; ++character, cursorX += 8.0f) {
            const unsigned char glyph = *character & 0x7F;
            for (int glyphY = 0; glyphY < 8; ++glyphY) {
                for (int glyphX = 0; glyphX < 8; ++glyphX) {
                    const std::size_t index =
                        static_cast<std::size_t>(glyphY * 1024 +
                                                 glyph * 8 + glyphX);
                    if (kPiggyFont[index] == 0) continue;
                    rect(offsetX + (cursorX + glyphX) * scale,
                         offsetY + (y + glyphY) * scale,
                         scale, scale);
                }
            }
        }
        fill();
        closePath();
    }

    void drawRect(float offsetX, float offsetY, float scale,
                  float x, float y, float width, float height,
                  Rgb color, float alpha)
    {
        beginPath();
        fillColor(color.red / 255.0f, color.green / 255.0f,
                  color.blue / 255.0f, alpha);
        rect(offsetX + x * scale, offsetY + y * scale,
             width * scale, height * scale);
        fill();
        closePath();
    }

    piggy::host::Phrase phrase_;
    piggy::host::Table table_ = piggy::host::makeDefaultTable();
    int cursor_ = 0;
    int column_ = 0;
    int playhead_ = 0;
    int outputMode_ = kPiggyOutputHybrid;
    std::array<int, 3> tablePlayheads_{{0, 0, 0}};
    Page page_ = Page::Phrase;
    std::string sampleName_ = "NO SAMPLE";
    std::string projectName_ = "NO PROJECT";
    bool projectMode_ = false;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PiggyUI)
};

UI* createUI()
{
    return new PiggyUI();
}

END_NAMESPACE_DISTRHO
