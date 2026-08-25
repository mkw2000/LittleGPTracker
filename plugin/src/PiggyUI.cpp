#include "DistrhoUI.hpp"
#include "DistrhoPluginInfo.h"

#include "core/PartProgram.hpp"
#include "core/SampleEditorState.hpp"
#include "platform/GamepadBridge.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

extern "C" void nvgShapeAntiAlias(NVGcontext*, int);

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
          program_(piggy::host::makeDefaultPartProgram())
    {
        setGeometryConstraints(640, 480, true);
        refreshSelectedViews();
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
        } else if (index == kPiggyParameterSelectedPhrase) {
            selectedPhrase_ = clampBank(value);
            refreshSelectedViews();
        } else if (index == kPiggyParameterSelectedChain) {
            selectedChain_ = clampBank(value);
        } else if (index == kPiggyParameterSelectedTable) {
            selectedTable_ = clampBank(value);
            refreshSelectedViews();
        } else if (index >= kPiggyParameterLauncherMode &&
                   index <= kPiggyParameterTriggerBaseNote) {
            performance_[index - kPiggyParameterLauncherMode] = value;
        } else if (index >= kPiggyParameterMacro1 &&
                   index <= kPiggyParameterMacro8) {
            macros_[index - kPiggyParameterMacro1] = value;
        } else if (index == kPiggyParameterActivePhrase) {
            activePhrase_ = clampBank(value);
        } else if (index == kPiggyParameterActiveChainRow) {
            activeChainRow_ = clampBank(value);
        } else if (index >= kPiggyParameterMidiChannel &&
                   index <= kPiggyParameterMidiLength) {
            midi_[index - kPiggyParameterMidiChannel] = value;
        }
        repaint();
    }

    void stateChanged(const char* key, const char* value) override
    {
        if (value == nullptr) return;
        if (std::strcmp(key, PIGGY_STATE_PROGRAM) == 0) {
            piggy::host::PartProgram decoded;
            if (piggy::host::decodePartProgram(value, decoded)) {
                program_ = decoded;
                refreshSelectedViews();
            }
        } else if (std::strcmp(key, PIGGY_STATE_SAMPLE_EDITOR) == 0) {
            piggy::host::SampleEditorState decoded;
            if (piggy::host::decodeSampleEditorState(value, decoded))
                sampleEditor_ = decoded;
        } else if (std::strcmp(key, PIGGY_STATE_PHRASE) == 0) {
            piggy::host::Phrase decoded;
            if (piggy::host::decodePhrase(value, decoded)) {
                phrase_ = decoded;
                program_.phrases[selectedPhrase_] = decoded;
            }
        } else if (std::strcmp(key, PIGGY_STATE_SAMPLE_PATH) == 0) {
            sampleName_ = baseName(value);
            if (sampleName_.empty()) sampleName_ = "NO SAMPLE";
        } else if (std::strcmp(key, PIGGY_STATE_TABLE) == 0) {
            piggy::host::Table decoded;
            if (piggy::host::decodeTable(value, decoded)) {
                table_ = decoded;
                program_.tables[selectedTable_] = decoded;
            }
        } else if (std::strcmp(key, PIGGY_STATE_PROJECT_PATH) == 0) {
            projectName_ = baseName(value);
            if (projectName_.empty()) projectName_ = "NO PROJECT";
        } else if (std::strcmp(key, PIGGY_STATE_PART_PROJECT_PATH) == 0) {
            partSourceName_ = baseName(value);
            if (partSourceName_.empty()) partSourceName_ = "NO PART SOURCE";
        } else if (std::strcmp(key, PIGGY_STATE_MODE) == 0) {
            projectMode_ = std::strcmp(value, "project") == 0;
        } else {
            return;
        }
            repaint();
    }

    void uiIdle() override
    {
        const std::uint32_t state = piggy::platform::pollGamepad();
        const std::uint32_t pressed = state & ~gamepadState_;
        const std::uint32_t released = gamepadState_ & ~state;
        gamepadState_ = state;
        using namespace piggy::platform;
        const bool aHeld = (state & GamepadA) != 0;
        if (pressed & GamepadUp) {
            if (aHeld && !projectMode_) {
                gamepadAChord_ = true;
                editWithNativeArrow(NativeArrow::Up);
            } else moveWithNativeArrow(NativeArrow::Up);
        }
        if (pressed & GamepadDown) {
            if (aHeld && !projectMode_) {
                gamepadAChord_ = true;
                editWithNativeArrow(NativeArrow::Down);
            } else moveWithNativeArrow(NativeArrow::Down);
        }
        if (pressed & GamepadLeft) {
            if (aHeld && !projectMode_) {
                gamepadAChord_ = true;
                editWithNativeArrow(NativeArrow::Left);
            } else moveWithNativeArrow(NativeArrow::Left);
        }
        if (pressed & GamepadRight) {
            if (aHeld && !projectMode_) {
                gamepadAChord_ = true;
                editWithNativeArrow(NativeArrow::Right);
            } else moveWithNativeArrow(NativeArrow::Right);
        }
        if ((released & GamepadA) && !gamepadAChord_ && !projectMode_)
            activateField();
        if (released & GamepadA) gamepadAChord_ = false;
        if (!projectMode_ && (pressed & GamepadB)) clearField();
        if (pressed & GamepadX) {
            page_ = static_cast<Page>((static_cast<int>(page_) + 1) % 8);
            column_ = 0;
        }
        if (!projectMode_ && (pressed & GamepadY)) cycleCommand(1);
        if (!projectMode_ && (pressed & GamepadLeftShoulder)) changeBank(-1);
        if (!projectMode_ && (pressed & GamepadRightShoulder)) changeBank(1);
        if (pressed != 0 || released != 0) repaint();
    }

    void onNanoDisplay() override
    {
        if (getWidth() == 0 || getHeight() == 0) return;
        const float scale = std::min(getWidth() / 320.0f,
                                     getHeight() / 240.0f);
        if (!(scale > 0.0f) || !std::isfinite(scale)) return;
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
                 pageTitle().c_str(),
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
                 pageHeader(), kDim);

        if (page_ == Page::Slices)
            drawWaveform(offsetX, offsetY, scale);

        for (int row = 0; row < 16; ++row) {
            const float logicalY = 34.0f + static_cast<float>(row * 11);
            if (row == cursor_) {
                drawRect(offsetX, offsetY, scale, 5.0f, logicalY - 1.0f,
                         310.0f, 10.0f, kCursor, 0.22f);
            } else if ((page_ == Page::Phrase &&
                        activePhrase_ == selectedPhrase_ &&
                        row == playhead_) ||
                       (page_ == Page::Chain && row == activeChainRow_) ||
                       (page_ == Page::Table && tableRowPlaying(row))) {
                drawRect(offsetX, offsetY, scale, 5.0f, logicalY - 1.0f,
                         310.0f, 10.0f, kPlay, 0.16f);
            }

            if (row == cursor_) {
                const auto bounds = selectionBounds();
                drawRect(offsetX, offsetY, scale, bounds[0], logicalY - 1.0f,
                         bounds[1], 10.0f, kCursor, 0.42f);
                if (parameterColumn()) {
                    drawRect(offsetX, offsetY, scale,
                             bounds[0] + (3 - hexPosition_) * 8.0f,
                             logicalY - 1.0f, 8.0f, 10.0f,
                             kForeground, 0.48f);
                }
            }

            char rowNumber[3]{};
            std::snprintf(rowNumber, sizeof(rowNumber), "%02X", row);
            drawTextPixels(offsetX, offsetY, scale, 8.0f, logicalY,
                           rowNumber,
                           (page_ == Page::Phrase &&
                            activePhrase_ == selectedPhrase_ &&
                            row == playhead_) ||
                           (page_ == Page::Chain && row == activeChainRow_) ||
                           (page_ == Page::Table && tableRowPlaying(row))
                               ? kPlay : kDim);

            if (page_ == Page::Phrase) {
                drawPhraseRow(offsetX, offsetY, scale, logicalY, row);
            } else if (page_ == Page::Chain) {
                drawChainRow(offsetX, offsetY, scale, logicalY, row);
            } else if (page_ == Page::Table) {
                drawTableRow(offsetX, offsetY, scale, logicalY, row);
            } else if (page_ == Page::Sample) {
                drawSampleRow(offsetX, offsetY, scale, logicalY, row);
            } else if (page_ == Page::Effects) {
                drawEffectsRow(offsetX, offsetY, scale, logicalY, row);
            } else if (page_ == Page::Slices) {
                drawSliceRow(offsetX, offsetY, scale, logicalY, row);
            } else if (page_ == Page::Midi) {
                drawMidiRow(offsetX, offsetY, scale, logicalY, row);
            } else {
                drawPerformanceRow(offsetX, offsetY, scale, logicalY, row);
            }
        }

        std::string projectLabel = projectMode_ ? "PRJ:" + projectName_ :
            "SRC:" + partSourceName_;
        if (projectLabel.size() > 18)
            projectLabel = projectLabel.substr(0, 15) + "...";
        drawText(offsetX, offsetY, scale, 1, 26,
                 projectLabel.c_str(), kDim);
        drawText(offsetX, offsetY, scale, 22, 26,
                 "[I] PART [P] PROJECT", kHighlight);
        drawText(offsetX, offsetY, scale, 1, 27,
                 projectMode_ ? "PROJECT IS READ ONLY IN THIS EDITOR" :
                 "ARROWS MOVE  HOLD A+ARROWS EDIT  T PAGE", kForeground);
        drawText(offsetX, offsetY, scale, 1, 29,
                 projectMode_ ? "I IMPORT TRACK AS PART  P RELOAD PROJECT" :
                 "A+LR DIGIT A+UD VALUE  S CLEAR  I/P LOAD", kDim);
    }

    bool onKeyboard(const KeyboardEvent& event) override
    {
        using namespace DGL_NAMESPACE;
        if (event.key == 'a') {
            if (event.press) {
                aHeld_ = true;
                aChordUsed_ = false;
            } else {
                if (aHeld_ && !aChordUsed_ && !projectMode_)
                    activateField();
                aHeld_ = false;
            }
            repaint();
            return true;
        }
        if (!event.press) return false;

        switch (event.key) {
        case kKeyUp:
            if (aHeld_ && !projectMode_) {
                aChordUsed_ = true;
                editWithNativeArrow(NativeArrow::Up);
            } else moveWithNativeArrow(NativeArrow::Up);
            break;
        case kKeyDown:
            if (aHeld_ && !projectMode_) {
                aChordUsed_ = true;
                editWithNativeArrow(NativeArrow::Down);
            } else moveWithNativeArrow(NativeArrow::Down);
            break;
        case kKeyLeft:
            if (aHeld_ && !projectMode_) {
                aChordUsed_ = true;
                editWithNativeArrow(NativeArrow::Left);
            } else moveWithNativeArrow(NativeArrow::Left);
            break;
        case kKeyRight:
            if (aHeld_ && !projectMode_) {
                aChordUsed_ = true;
                editWithNativeArrow(NativeArrow::Right);
            } else moveWithNativeArrow(NativeArrow::Right);
            break;
        case kKeyTab:
            column_ = (column_ + 1) % pageColumnCount();
            break;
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
            page_ = static_cast<Page>((static_cast<int>(page_) + 1) % 8);
            column_ = 0;
            break;
        case '[':
            if (!projectMode_) changeBank(-1);
            break;
        case ']':
            if (!projectMode_) changeBank(1);
            break;
        case 'l':
            requestStateFile(PIGGY_STATE_SAMPLE_PATH);
            break;
        case 'p':
            requestStateFile(PIGGY_STATE_PROJECT_PATH);
            break;
        case 'i':
            requestStateFile(PIGGY_STATE_PART_PROJECT_PATH);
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
        if (getWidth() == 0 || getHeight() == 0) return false;
        const float scale = std::min(getWidth() / 320.0f,
                                     getHeight() / 240.0f);
        if (!(scale > 0.0f) || !std::isfinite(scale)) return false;
        const float offsetX = (getWidth() - 320.0f * scale) * 0.5f;
        const float offsetY = (getHeight() - 240.0f * scale) * 0.5f;
        const float logicalX = (event.pos.getX() - offsetX) / scale;
        const float logicalY = (event.pos.getY() - offsetY) / scale;
        if (logicalY >= 8.0f && logicalY < 28.0f && logicalX >= 190.0f) {
            requestStateFile(PIGGY_STATE_SAMPLE_PATH);
            return true;
        }
        if (logicalY >= 204.0f && logicalY < 216.0f && logicalX >= 168.0f) {
            requestStateFile(logicalX < 244.0f
                ? PIGGY_STATE_PART_PROJECT_PATH : PIGGY_STATE_PROJECT_PATH);
            return true;
        }
        if (!projectMode_ && page_ == Page::Slices &&
            logicalX >= 110.0f && logicalX <= 310.0f &&
            logicalY >= 34.0f && logicalY < 210.0f &&
            sampleEditor_.frameCount > 1) {
            const double position = std::clamp(
                (logicalX - 110.0) / 200.0, 0.0, 1.0);
            const std::int64_t frame = static_cast<std::int64_t>(std::llround(
                position * sampleEditor_.frameCount));
            toggleMarker(frame);
            repaint();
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
        if (parameterColumn()) {
            const auto bounds = selectionBounds();
            const int digit = std::clamp<int>(static_cast<int>(
                (logicalX - bounds[0]) / 8.0f), 0, 3);
            hexPosition_ = 3 - digit;
        }
        repaint();
        return true;
    }

private:
    enum class NativeArrow { Left, Right, Up, Down };

    enum class Page {
        Phrase, Chain, Table, Sample, Effects, Slices, Midi, Performance
    };

    static int clampBank(float value) noexcept
    {
        return std::clamp<int>(static_cast<int>(std::lround(value)), 0, 15);
    }

    void refreshSelectedViews()
    {
        phrase_ = program_.phrases[static_cast<std::size_t>(selectedPhrase_)];
        table_ = program_.tables[static_cast<std::size_t>(selectedTable_)];
    }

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

    std::string pageTitle() const
    {
        char title[32]{};
        switch (page_) {
        case Page::Phrase:
            std::snprintf(title, sizeof(title), "PHRASE %02X / BANK",
                          selectedPhrase_);
            break;
        case Page::Chain:
            std::snprintf(title, sizeof(title), "CHAIN %02X / PHRASE LIST",
                          selectedChain_);
            break;
        case Page::Table:
            std::snprintf(title, sizeof(title), "TABLE %02X / 3 LANES",
                          selectedTable_);
            break;
        case Page::Sample:
            std::snprintf(title, sizeof(title), "SAMPLE INSTRUMENT");
            break;
        case Page::Effects:
            std::snprintf(title, sizeof(title), "INSTRUMENT EFFECTS");
            break;
        case Page::Slices:
            std::snprintf(title, sizeof(title), "MANUAL SLICES / WAVEFORM");
            break;
        case Page::Midi:
            std::snprintf(title, sizeof(title), "MIDI OUTPUT");
            break;
        case Page::Performance:
            std::snprintf(title, sizeof(title), "PERFORMANCE / MACROS");
            break;
        }
        return title;
    }

    const char* pageHeader() const noexcept
    {
        switch (page_) {
        case Page::Phrase: return "ROW NOTE VEL CMD1 PARA CMD2 PARA PROB";
        case Page::Chain: return "ROW PHRASE  TRANSPOSE";
        case Page::Table: return "ROW CMD1 PARA   CMD2 PARA   CMD3 PARA";
        case Page::Sample: return "ROW SAMPLE SETTING          VALUE";
        case Page::Effects: return "ROW EFFECT SETTING          VALUE";
        case Page::Slices: return "ROW MARKER     CLICK WAVEFORM TO ADD/REMOVE";
        case Page::Midi: return "ROW MIDI SETTING            VALUE";
        case Page::Performance: return "ROW CONTROL                VALUE";
        }
        return "";
    }

    int pageColumnCount() const noexcept
    {
        switch (page_) {
        case Page::Phrase: return 7;
        case Page::Chain: return 2;
        case Page::Table: return 6;
        case Page::Sample:
        case Page::Effects:
        case Page::Slices:
        case Page::Midi:
        case Page::Performance: return 1;
        }
        return 1;
    }

    bool tableRowPlaying(int row) const noexcept
    {
        return tablePlayheads_[0] == row || tablePlayheads_[1] == row ||
               tablePlayheads_[2] == row;
    }

    std::array<float, 2> selectionBounds() const noexcept
    {
        static constexpr float phraseX[7] = {
            34, 70, 96, 136, 184, 224, 280};
        static constexpr float phraseW[7] = {
            28, 20, 34, 38, 34, 38, 22};
        static constexpr float chainX[2] = {36, 104};
        static constexpr float chainW[2] = {22, 30};
        static constexpr float tableX[6] = {34, 74, 122, 162, 210, 250};
        static constexpr float tableW[6] = {34, 38, 34, 38, 34, 38};
        if (page_ == Page::Phrase)
            return {{phraseX[column_], phraseW[column_]}};
        if (page_ == Page::Chain)
            return {{chainX[column_], chainW[column_]}};
        if (page_ == Page::Table)
            return {{tableX[column_], tableW[column_]}};
        return {{192, 70}};
    }

    int columnForX(float x) const noexcept
    {
        static constexpr float phrase[7] = {
            34, 70, 96, 136, 184, 224, 280};
        static constexpr float chain[2] = {36, 104};
        static constexpr float table[6] = {34, 74, 122, 162, 210, 250};
        const float* positions = page_ == Page::Phrase ? phrase :
            page_ == Page::Chain ? chain :
            page_ == Page::Table ? table : nullptr;
        if (positions == nullptr) return 0;
        const int count = pageColumnCount();
        int best = 0;
        float distance = std::abs(x - positions[0]);
        for (int index = 1; index < count; ++index) {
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
            return phrase_[cursor_].commands[column_ < 4 ? 0 : 1];
        return table_[cursor_].lanes[column_ / 2];
    }

    bool commandColumn() const noexcept
    {
        if (page_ == Page::Phrase) return column_ == 2 || column_ == 4;
        return page_ == Page::Table && (column_ & 1) == 0;
    }

    bool parameterColumn() const noexcept
    {
        if (page_ == Page::Phrase) return column_ == 3 || column_ == 5;
        return page_ == Page::Table && (column_ & 1) == 1;
    }

    void moveWithNativeArrow(NativeArrow arrow) noexcept
    {
        switch (arrow) {
        case NativeArrow::Left:
            column_ = std::max(0, column_ - 1);
            break;
        case NativeArrow::Right:
            column_ = std::min(pageColumnCount() - 1, column_ + 1);
            break;
        case NativeArrow::Up:
            cursor_ = std::max(0, cursor_ - 1);
            break;
        case NativeArrow::Down:
            cursor_ = std::min(15, cursor_ + 1);
            break;
        }
    }

    int coarseEditStep() const noexcept
    {
        if (page_ == Page::Phrase) {
            if (column_ == 0) return 12;
            if (column_ == 1 || column_ == 6) return 16;
        }
        if (page_ == Page::Chain) return column_ == 0 ? 16 : 12;
        if (page_ == Page::Sample) {
            if (cursor_ == 0) return 12;
            if (cursor_ == 7 || cursor_ == 11) return 1;
            return 16;
        }
        if (page_ == Page::Effects)
            return cursor_ == 2 || cursor_ == 9 ? 1 : 16;
        if (page_ == Page::Slices) return 16;
        if (page_ == Page::Midi)
            return cursor_ == 0 ? 1 : cursor_ == 1 ? 10 : 16;
        if (page_ == Page::Performance) {
            if (cursor_ == 3) return 12;
            if (cursor_ >= 8) return 10;
        }
        return 1;
    }

    void changeHexDigit(bool increase)
    {
        piggy::host::CommandCell& command = selectedCommand();
        const std::uint32_t offset = 1U << (hexPosition_ * 4U);
        command.parameter = static_cast<std::uint16_t>(increase
            ? static_cast<std::uint32_t>(command.parameter) + offset
            : static_cast<std::uint32_t>(command.parameter) - offset);
        publishCurrentPage();
    }

    void cycleCommandAlpha(int direction)
    {
        piggy::host::CommandCell& command = selectedCommand();
        const auto& commands = piggy::host::kPerformanceCommands;
        int current = 0;
        for (std::size_t index = 0; index < commands.size(); ++index)
            if (commands[index] == command.command) {
                current = static_cast<int>(index);
                break;
            }
        const char letter = commands[static_cast<std::size_t>(current)][0];
        int target = current;
        if (direction > 0) {
            for (int index = current + 1;
                 index < static_cast<int>(commands.size()); ++index)
                if (commands[static_cast<std::size_t>(index)][0] != letter) {
                    target = index;
                    break;
                }
        } else {
            int index = current - 1;
            while (index >= 0 &&
                   commands[static_cast<std::size_t>(index)][0] == letter)
                --index;
            if (index >= 0) {
                const char targetLetter =
                    commands[static_cast<std::size_t>(index)][0];
                while (index > 0 &&
                       commands[static_cast<std::size_t>(index - 1)][0] ==
                           targetLetter)
                    --index;
                target = index;
            }
        }
        command.command = commands[static_cast<std::size_t>(target)];
        lastCommand_ = command.command;
        publishCurrentPage();
    }

    void editWithNativeArrow(NativeArrow arrow)
    {
        if (parameterColumn()) {
            if (arrow == NativeArrow::Left)
                hexPosition_ = std::min(3, hexPosition_ + 1);
            else if (arrow == NativeArrow::Right)
                hexPosition_ = std::max(0, hexPosition_ - 1);
            else
                changeHexDigit(arrow == NativeArrow::Up);
            return;
        }
        if (commandColumn()) {
            if (arrow == NativeArrow::Up || arrow == NativeArrow::Down)
                cycleCommandAlpha(arrow == NativeArrow::Up ? 1 : -1);
            else
                cycleCommand(arrow == NativeArrow::Right ? 1 : -1);
            return;
        }
        const bool increase = arrow == NativeArrow::Right ||
                              arrow == NativeArrow::Up;
        const int amount = (arrow == NativeArrow::Up ||
                            arrow == NativeArrow::Down)
            ? coarseEditStep() : 1;
        changeValue(increase ? amount : -amount);
    }

    void pasteLastNative()
    {
        if (page_ == Page::Phrase) {
            auto& row = phrase_[cursor_];
            if (column_ == 0) {
                if (row.note == piggy::host::kNoNote) row.note = lastNote_;
                else lastNote_ = row.note;
            } else if (column_ == 1) {
                lastVelocity_ = row.velocity;
            } else if (commandColumn()) {
                auto& command = selectedCommand();
                if (command.empty()) command.command = lastCommand_;
                else lastCommand_ = command.command;
            } else if (column_ == 6) {
                lastProbability_ = row.probability;
            }
            publishPhrase();
            return;
        }
        if (page_ == Page::Table) {
            if (commandColumn()) {
                auto& command = selectedCommand();
                if (command.empty()) command.command = lastCommand_;
                else lastCommand_ = command.command;
                publishTable();
            }
            return;
        }
    }

    void activateField()
    {
        if (page_ == Page::Phrase || page_ == Page::Table) {
            pasteLastNative();
        } else if (page_ == Page::Chain && column_ == 0) {
            auto& cell = program_.chains[selectedChain_][cursor_];
            cell.phrase = cell.phrase == piggy::host::kEmptyPartPhrase
                ? 0 : piggy::host::kEmptyPartPhrase;
            publishProgram();
        } else if (page_ == Page::Sample) {
            changeSampleValue(1);
        } else if (page_ == Page::Effects) {
            changeEffectsValue(1);
        } else if (page_ == Page::Slices) {
            if (cursor_ < sampleEditor_.markerCount)
                removeMarker(cursor_);
            else
                addMarker(sampleEditor_.frameCount / 2);
        } else if (page_ == Page::Midi) {
            changeMidiValue(1);
        } else if (page_ == Page::Performance) {
            changeValue(1);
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
            lastNote_ = note;
            publishPhrase();
        } else if (page_ == Page::Phrase && column_ == 1) {
            phrase_[cursor_].velocity = static_cast<std::uint8_t>(
                std::clamp<int>(phrase_[cursor_].velocity + amount, 1, 127));
            lastVelocity_ = phrase_[cursor_].velocity;
            publishPhrase();
        } else if (page_ == Page::Phrase && column_ == 6) {
            phrase_[cursor_].probability = static_cast<std::uint8_t>(
                std::clamp<int>(phrase_[cursor_].probability + amount, 0, 255));
            lastProbability_ = phrase_[cursor_].probability;
            publishPhrase();
        } else if (page_ == Page::Chain) {
            auto& cell = program_.chains[selectedChain_][cursor_];
            if (column_ == 0) {
                int phrase = cell.phrase == piggy::host::kEmptyPartPhrase
                    ? (amount > 0 ? 0 : 15)
                    : static_cast<int>(cell.phrase) + amount;
                cell.phrase = static_cast<std::uint8_t>(
                    std::clamp(phrase, 0, 15));
            } else {
                cell.transpose = static_cast<std::int8_t>(std::clamp<int>(
                    static_cast<int>(cell.transpose) + amount, -48, 48));
            }
            publishProgram();
        } else if (page_ == Page::Sample) {
            changeSampleValue(amount);
        } else if (page_ == Page::Effects) {
            changeEffectsValue(amount);
        } else if (page_ == Page::Slices) {
            changeMarkerValue(amount);
        } else if (page_ == Page::Midi) {
            changeMidiValue(amount);
        } else if (page_ == Page::Performance) {
            changePerformanceValue(amount);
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
        lastCommand_ = command.command;
        publishCurrentPage();
    }

    void clearField()
    {
        if (page_ == Page::Phrase && column_ == 0) {
            phrase_[cursor_].note = piggy::host::kNoNote;
        } else if (page_ == Page::Phrase && column_ == 1) {
            phrase_[cursor_].velocity = 100;
        } else if (page_ == Page::Phrase && column_ == 6) {
            phrase_[cursor_].probability = 0xFF;
        } else if (page_ == Page::Chain) {
            if (column_ == 0)
                program_.chains[selectedChain_][cursor_] = {};
            else
                program_.chains[selectedChain_][cursor_].transpose = 0;
            publishProgram();
            return;
        } else if (page_ == Page::Sample) {
            resetSampleValue();
            return;
        } else if (page_ == Page::Effects) {
            resetEffectsValue();
            return;
        } else if (page_ == Page::Slices) {
            if (cursor_ < sampleEditor_.markerCount) removeMarker(cursor_);
            return;
        } else if (page_ == Page::Midi) {
            resetMidiValue();
            return;
        } else if (page_ == Page::Performance) {
            resetPerformanceValue();
            return;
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
        else if (page_ == Page::Table) publishTable();
    }

    void publishPhrase()
    {
        program_.phrases[selectedPhrase_] = phrase_;
        publishProgram();
    }

    void publishTable()
    {
        program_.tables[selectedTable_] = table_;
        publishProgram();
    }

    void publishProgram()
    {
        const std::string encoded = piggy::host::encodePartProgram(program_);
        setState(PIGGY_STATE_PROGRAM, encoded.c_str());
    }

    void changeBank(int amount)
    {
        if (page_ == Page::Phrase) {
            selectedPhrase_ = (selectedPhrase_ + amount + 16) & 0x0f;
            setParameterValue(kPiggyParameterSelectedPhrase,
                              static_cast<float>(selectedPhrase_));
        } else if (page_ == Page::Chain) {
            selectedChain_ = (selectedChain_ + amount + 16) & 0x0f;
            setParameterValue(kPiggyParameterSelectedChain,
                              static_cast<float>(selectedChain_));
        } else if (page_ == Page::Table) {
            selectedTable_ = (selectedTable_ + amount + 16) & 0x0f;
            setParameterValue(kPiggyParameterSelectedTable,
                              static_cast<float>(selectedTable_));
        }
        refreshSelectedViews();
    }

    void changePerformanceValue(int amount)
    {
        uint32_t parameter = kPiggyParameterLauncherMode;
        float value = 0.0f;
        float minimum = 0.0f;
        float maximum = 1.0f;
        float increment = 1.0f;
        if (cursor_ <= 3) {
            parameter = kPiggyParameterLauncherMode + cursor_;
            value = performance_[cursor_];
            maximum = cursor_ == 0 || cursor_ == 1 ? 2.0f :
                cursor_ == 2 ? 3.0f : 112.0f;
        } else if (cursor_ == 4) {
            parameter = kPiggyParameterSelectedPhrase;
            value = static_cast<float>(selectedPhrase_);
            maximum = 15.0f;
        } else if (cursor_ == 5) {
            parameter = kPiggyParameterSelectedChain;
            value = static_cast<float>(selectedChain_);
            maximum = 15.0f;
        } else if (cursor_ == 6) {
            parameter = kPiggyParameterSelectedTable;
            value = static_cast<float>(selectedTable_);
            maximum = 15.0f;
        } else if (cursor_ == 7) {
            parameter = kPiggyParameterOutputMode;
            value = static_cast<float>(outputMode_);
            maximum = 2.0f;
        } else {
            parameter = kPiggyParameterMacro1 + (cursor_ - 8);
            value = macros_[cursor_ - 8];
            increment = 0.01f;
        }
        value = std::clamp(value + amount * increment, minimum, maximum);
        setParameterValue(parameter, value);
        parameterChanged(parameter, value);
    }

    void resetPerformanceValue()
    {
        static constexpr float defaults[16] = {
            0.0f, 1.0f, 1.0f, 36.0f, 0.0f, 0.0f, 0.0f, 2.0f,
            1.0f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f
        };
        const int saved = cursor_;
        const float current = saved <= 3 ? performance_[saved] :
            saved == 4 ? static_cast<float>(selectedPhrase_) :
            saved == 5 ? static_cast<float>(selectedChain_) :
            saved == 6 ? static_cast<float>(selectedTable_) :
            saved == 7 ? static_cast<float>(outputMode_) : macros_[saved - 8];
        const float increment = saved >= 8 ? 0.01f : 1.0f;
        const int steps = static_cast<int>(std::lround(
            (defaults[saved] - current) / increment));
        changePerformanceValue(steps);
    }

    void changeMidiValue(int amount)
    {
        if (cursor_ > 2) return;
        const uint32_t parameter = kPiggyParameterMidiChannel + cursor_;
        const float increment = cursor_ == 1 ? 0.01f : 1.0f;
        const float minimum = cursor_ == 0 ? 1.0f : 0.0f;
        const float maximum = cursor_ == 0 ? 16.0f :
            cursor_ == 1 ? 1.0f : 255.0f;
        const float value = std::clamp(
            midi_[cursor_] + amount * increment, minimum, maximum);
        setParameterValue(parameter, value);
        parameterChanged(parameter, value);
    }

    void resetMidiValue()
    {
        static constexpr float defaults[3] = {1.0f, 1.0f, 0.0f};
        if (cursor_ > 2) return;
        const uint32_t parameter = kPiggyParameterMidiChannel + cursor_;
        setParameterValue(parameter, defaults[cursor_]);
        parameterChanged(parameter, defaults[cursor_]);
    }

    std::int64_t sampleEndFrame() const noexcept
    {
        return sampleEditor_.endFrame < 0
            ? sampleEditor_.frameCount : sampleEditor_.endFrame;
    }

    void normalizeSampleEditor()
    {
        const std::int64_t frames = std::max<std::int64_t>(
            0, sampleEditor_.frameCount);
        sampleEditor_.startFrame = std::clamp<std::int64_t>(
            sampleEditor_.startFrame, 0, frames);
        std::int64_t end = sampleEditor_.endFrame < 0 ? frames :
            std::clamp<std::int64_t>(sampleEditor_.endFrame, 0, frames);
        end = std::max(end, sampleEditor_.startFrame);
        if (sampleEditor_.endFrame >= 0) sampleEditor_.endFrame = end;
        sampleEditor_.loopStartFrame = std::clamp<std::int64_t>(
            sampleEditor_.loopStartFrame, sampleEditor_.startFrame, end);
        std::uint8_t valid = 0;
        std::int64_t previous = sampleEditor_.startFrame;
        for (std::size_t index = 0; index < sampleEditor_.markerCount; ++index) {
            const std::int64_t marker = sampleEditor_.markers[index];
            if (marker > previous && marker < end) {
                sampleEditor_.markers[valid++] = marker;
                previous = marker;
            }
        }
        sampleEditor_.markerCount = valid;
        if (valid != 0) sampleEditor_.sliceCount = valid + 1;
    }

    void publishSampleEditor()
    {
        normalizeSampleEditor();
        const std::string encoded = piggy::host::encodeSampleEditorState(
            sampleEditor_);
        setState(PIGGY_STATE_SAMPLE_EDITOR, encoded.c_str());
    }

    void changeSampleValue(int amount)
    {
        const std::int64_t frameStep = std::max<std::int64_t>(
            1, sampleEditor_.frameCount / 256);
        switch (cursor_) {
        case 0: sampleEditor_.rootNote = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.rootNote + amount, 0, 127)); break;
        case 1: sampleEditor_.fineTune = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.fineTune + amount, 0, 255)); break;
        case 2: sampleEditor_.volume = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.volume + amount, 0, 255)); break;
        case 3: sampleEditor_.pan = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.pan + amount, 0, 255)); break;
        case 4: sampleEditor_.startFrame += amount * frameStep; break;
        case 5: sampleEditor_.loopStartFrame += amount * frameStep; break;
        case 6:
            if (sampleEditor_.endFrame < 0)
                sampleEditor_.endFrame = sampleEditor_.frameCount;
            sampleEditor_.endFrame += amount * frameStep;
            break;
        case 7: sampleEditor_.loopMode = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.loopMode + amount, 0, 2)); break;
        case 8:
            sampleEditor_.markerCount = 0;
            sampleEditor_.sliceCount = static_cast<std::uint8_t>(
                std::clamp<int>(sampleEditor_.sliceCount + amount, 1, 255));
            break;
        case 9: sampleEditor_.filterCutoff = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.filterCutoff + amount, 0, 255)); break;
        case 10: sampleEditor_.filterResonance = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.filterResonance + amount, 0, 255)); break;
        case 11: sampleEditor_.crushBits = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.crushBits + amount, 1, 16)); break;
        case 12: sampleEditor_.crushDrive = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.crushDrive + amount, 0, 255)); break;
        case 13: sampleEditor_.echoSend = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.echoSend + amount, 0, 255)); break;
        case 14: sampleEditor_.echoDelay = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.echoDelay + amount, 1, 255)); break;
        case 15: sampleEditor_.echoFeedback = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.echoFeedback + amount, 0, 255)); break;
        }
        publishSampleEditor();
    }

    void resetSampleValue()
    {
        const auto defaults = piggy::host::makeDefaultSampleEditorState();
        switch (cursor_) {
        case 0: sampleEditor_.rootNote = defaults.rootNote; break;
        case 1: sampleEditor_.fineTune = defaults.fineTune; break;
        case 2: sampleEditor_.volume = defaults.volume; break;
        case 3: sampleEditor_.pan = defaults.pan; break;
        case 4: sampleEditor_.startFrame = 0; break;
        case 5: sampleEditor_.loopStartFrame = 0; break;
        case 6: sampleEditor_.endFrame = -1; break;
        case 7: sampleEditor_.loopMode = 0; break;
        case 8: sampleEditor_.sliceCount = 1; sampleEditor_.markerCount = 0; break;
        case 9: sampleEditor_.filterCutoff = defaults.filterCutoff; break;
        case 10: sampleEditor_.filterResonance = defaults.filterResonance; break;
        case 11: sampleEditor_.crushBits = defaults.crushBits; break;
        case 12: sampleEditor_.crushDrive = defaults.crushDrive; break;
        case 13: sampleEditor_.echoSend = defaults.echoSend; break;
        case 14: sampleEditor_.echoDelay = defaults.echoDelay; break;
        case 15: sampleEditor_.echoFeedback = defaults.echoFeedback; break;
        }
        publishSampleEditor();
    }

    void changeEffectsValue(int amount)
    {
        switch (cursor_) {
        case 0: sampleEditor_.filterCutoff = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.filterCutoff + amount, 0, 255)); break;
        case 1: sampleEditor_.filterResonance = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.filterResonance + amount, 0, 255)); break;
        case 2: sampleEditor_.crushBits = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.crushBits + amount, 1, 16)); break;
        case 3: sampleEditor_.crushDrive = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.crushDrive + amount, 0, 255)); break;
        case 4: sampleEditor_.feedbackMix = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.feedbackMix + amount, 0, 255)); break;
        case 5: sampleEditor_.feedbackTune = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.feedbackTune + amount, 0, 255)); break;
        case 6: sampleEditor_.echoSend = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.echoSend + amount, 0, 255)); break;
        case 7: sampleEditor_.echoDelay = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.echoDelay + amount, 1, 255)); break;
        case 8: sampleEditor_.echoFeedback = static_cast<std::uint8_t>(
            std::clamp<int>(sampleEditor_.echoFeedback + amount, 0, 255)); break;
        case 9: sampleEditor_.echoPingPong = !sampleEditor_.echoPingPong; break;
        default: return;
        }
        publishSampleEditor();
    }

    void resetEffectsValue()
    {
        const auto defaults = piggy::host::makeDefaultSampleEditorState();
        switch (cursor_) {
        case 0: sampleEditor_.filterCutoff = defaults.filterCutoff; break;
        case 1: sampleEditor_.filterResonance = defaults.filterResonance; break;
        case 2: sampleEditor_.crushBits = defaults.crushBits; break;
        case 3: sampleEditor_.crushDrive = defaults.crushDrive; break;
        case 4: sampleEditor_.feedbackMix = defaults.feedbackMix; break;
        case 5: sampleEditor_.feedbackTune = defaults.feedbackTune; break;
        case 6: sampleEditor_.echoSend = defaults.echoSend; break;
        case 7: sampleEditor_.echoDelay = defaults.echoDelay; break;
        case 8: sampleEditor_.echoFeedback = defaults.echoFeedback; break;
        case 9: sampleEditor_.echoPingPong = defaults.echoPingPong; break;
        default: return;
        }
        publishSampleEditor();
    }

    void removeMarker(std::size_t index)
    {
        if (index >= sampleEditor_.markerCount) return;
        for (std::size_t move = index + 1;
             move < sampleEditor_.markerCount; ++move)
            sampleEditor_.markers[move - 1] = sampleEditor_.markers[move];
        --sampleEditor_.markerCount;
        sampleEditor_.sliceCount = std::max<int>(
            1, sampleEditor_.markerCount + 1);
        publishSampleEditor();
    }

    void addMarker(std::int64_t frame)
    {
        if (sampleEditor_.markerCount >= sampleEditor_.markers.size()) return;
        const std::int64_t end = sampleEndFrame();
        if (end <= sampleEditor_.startFrame + 1) return;
        frame = std::clamp(frame, sampleEditor_.startFrame + 1, end - 1);
        std::size_t insert = 0;
        while (insert < sampleEditor_.markerCount &&
               sampleEditor_.markers[insert] < frame) ++insert;
        if (insert < sampleEditor_.markerCount &&
            sampleEditor_.markers[insert] == frame) return;
        for (std::size_t move = sampleEditor_.markerCount;
             move > insert; --move)
            sampleEditor_.markers[move] = sampleEditor_.markers[move - 1];
        sampleEditor_.markers[insert] = frame;
        ++sampleEditor_.markerCount;
        sampleEditor_.sliceCount = sampleEditor_.markerCount + 1;
        cursor_ = static_cast<int>(insert);
        publishSampleEditor();
    }

    void toggleMarker(std::int64_t frame)
    {
        const std::int64_t tolerance = std::max<std::int64_t>(
            1, sampleEditor_.frameCount / 100);
        for (std::size_t index = 0; index < sampleEditor_.markerCount; ++index)
            if (std::llabs(sampleEditor_.markers[index] - frame) <= tolerance) {
                removeMarker(index);
                return;
            }
        addMarker(frame);
    }

    void changeMarkerValue(int amount)
    {
        if (cursor_ >= sampleEditor_.markerCount) return;
        const std::int64_t step = std::max<std::int64_t>(
            1, sampleEditor_.frameCount / 256);
        const std::int64_t minimum = cursor_ == 0
            ? sampleEditor_.startFrame + 1
            : sampleEditor_.markers[cursor_ - 1] + 1;
        const std::int64_t maximum = cursor_ + 1 == sampleEditor_.markerCount
            ? sampleEndFrame() - 1
            : sampleEditor_.markers[cursor_ + 1] - 1;
        sampleEditor_.markers[cursor_] = std::clamp(
            sampleEditor_.markers[cursor_] + amount * step, minimum, maximum);
        publishSampleEditor();
    }

    void drawPhraseRow(float offsetX, float offsetY, float scale,
                       float y, int row)
    {
        const auto& phraseRow = phrase_[row];
        const std::string note = noteName(phraseRow.note);
        drawTextPixels(offsetX, offsetY, scale, 36, y,
                       note.c_str(), kForeground);
        char velocity[3]{};
        std::snprintf(velocity, sizeof(velocity), "%02X", phraseRow.velocity);
        drawTextPixels(offsetX, offsetY, scale, 72, y, velocity, kHighlight);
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

    void drawChainRow(float offsetX, float offsetY, float scale,
                      float y, int row)
    {
        const auto& cell = program_.chains[selectedChain_][row];
        char phrase[3] = {'-', '-', '\0'};
        if (cell.phrase != piggy::host::kEmptyPartPhrase)
            std::snprintf(phrase, sizeof(phrase), "%02X", cell.phrase);
        char transpose[5]{};
        std::snprintf(transpose, sizeof(transpose), "%+03d",
                      static_cast<int>(cell.transpose));
        drawTextPixels(offsetX, offsetY, scale, 36, y, phrase,
                       cell.phrase == piggy::host::kEmptyPartPhrase
                           ? kDim : kForeground);
        drawTextPixels(offsetX, offsetY, scale, 104, y, transpose, kHighlight);
    }

    void drawPerformanceRow(float offsetX, float offsetY, float scale,
                            float y, int row)
    {
        static constexpr const char* labels[16] = {
            "LAUNCHER", "NOTE OFF", "QUANTIZE", "BASE NOTE",
            "EDIT PHRASE", "EDIT CHAIN", "EDIT TABLE", "OUTPUT",
            "MACRO 1 LEVEL", "MACRO 2 PAN", "MACRO 3 PITCH",
            "MACRO 4 CUTOFF", "MACRO 5 RESONANCE", "MACRO 6 CRUSH",
            "MACRO 7 ECHO", "MACRO 8 REVERB"
        };
        char value[16]{};
        if (row == 0) {
            static constexpr const char* names[3] = {"FOLLOW", "PHRASE", "CHAIN"};
            std::snprintf(value, sizeof(value), "%s",
                names[std::clamp<int>(static_cast<int>(performance_[0]), 0, 2)]);
        } else if (row == 1) {
            static constexpr const char* names[3] = {"GATE", "LATCH", "ONESHOT"};
            std::snprintf(value, sizeof(value), "%s",
                names[std::clamp<int>(static_cast<int>(performance_[1]), 0, 2)]);
        } else if (row == 2) {
            static constexpr const char* names[4] = {"SLICE", "STEP", "BEAT", "BAR"};
            std::snprintf(value, sizeof(value), "%s",
                names[std::clamp<int>(static_cast<int>(performance_[2]), 0, 3)]);
        } else if (row == 3) {
            std::snprintf(value, sizeof(value), "%03d",
                          static_cast<int>(performance_[3]));
        } else if (row == 4) {
            std::snprintf(value, sizeof(value), "%02X", selectedPhrase_);
        } else if (row == 5) {
            std::snprintf(value, sizeof(value), "%02X", selectedChain_);
        } else if (row == 6) {
            std::snprintf(value, sizeof(value), "%02X", selectedTable_);
        } else if (row == 7) {
            std::snprintf(value, sizeof(value), "%s", outputModeLabel());
        } else {
            std::snprintf(value, sizeof(value), "%03d",
                static_cast<int>(std::lround(macros_[row - 8] * 100.0f)));
        }
        drawTextPixels(offsetX, offsetY, scale, 36, y, labels[row], kForeground);
        drawTextPixels(offsetX, offsetY, scale, 192, y, value, kHighlight);
    }

    static std::uint16_t frameRatio(std::int64_t frame,
                                    std::int64_t frames) noexcept
    {
        if (frames <= 0) return 0;
        return static_cast<std::uint16_t>(std::clamp<std::int64_t>(
            frame * 65535 / frames, 0, 65535));
    }

    void drawSampleRow(float offsetX, float offsetY, float scale,
                       float y, int row)
    {
        static constexpr const char* labels[16] = {
            "ROOT NOTE", "FINE TUNE", "VOLUME", "PAN", "START",
            "LOOP START", "END", "LOOP MODE", "SLICES", "FILTER CUT",
            "FILTER RES", "CRUSH BITS", "CRUSH DRIVE", "ECHO SEND",
            "ECHO TIME", "ECHO FEEDBACK"
        };
        char value[16]{};
        switch (row) {
        case 0: std::snprintf(value, sizeof(value), "%s",
                              noteName(sampleEditor_.rootNote).c_str()); break;
        case 1: std::snprintf(value, sizeof(value), "%02X",
                              sampleEditor_.fineTune); break;
        case 2: std::snprintf(value, sizeof(value), "%02X",
                              sampleEditor_.volume); break;
        case 3: std::snprintf(value, sizeof(value), "%02X",
                              sampleEditor_.pan); break;
        case 4: std::snprintf(value, sizeof(value), "%04X", frameRatio(
                              sampleEditor_.startFrame,
                              sampleEditor_.frameCount)); break;
        case 5: std::snprintf(value, sizeof(value), "%04X", frameRatio(
                              sampleEditor_.loopStartFrame,
                              sampleEditor_.frameCount)); break;
        case 6:
            if (sampleEditor_.endFrame < 0)
                std::snprintf(value, sizeof(value), "FULL");
            else
                std::snprintf(value, sizeof(value), "%04X", frameRatio(
                    sampleEditor_.endFrame, sampleEditor_.frameCount));
            break;
        case 7: {
            static constexpr const char* modes[3] = {"ONESHOT", "LOOP", "PINGPONG"};
            std::snprintf(value, sizeof(value), "%s", modes[
                std::clamp<int>(sampleEditor_.loopMode, 0, 2)]);
            break;
        }
        case 8: std::snprintf(value, sizeof(value), "%02X",
                              sampleEditor_.sliceCount); break;
        case 9: std::snprintf(value, sizeof(value), "%02X",
                              sampleEditor_.filterCutoff); break;
        case 10: std::snprintf(value, sizeof(value), "%02X",
                               sampleEditor_.filterResonance); break;
        case 11: std::snprintf(value, sizeof(value), "%02X",
                               sampleEditor_.crushBits); break;
        case 12: std::snprintf(value, sizeof(value), "%02X",
                               sampleEditor_.crushDrive); break;
        case 13: std::snprintf(value, sizeof(value), "%02X",
                               sampleEditor_.echoSend); break;
        case 14: std::snprintf(value, sizeof(value), "%02X",
                               sampleEditor_.echoDelay); break;
        case 15: std::snprintf(value, sizeof(value), "%02X",
                               sampleEditor_.echoFeedback); break;
        }
        drawTextPixels(offsetX, offsetY, scale, 36, y, labels[row], kForeground);
        drawTextPixels(offsetX, offsetY, scale, 192, y, value, kHighlight);
    }

    void drawSliceRow(float offsetX, float offsetY, float scale,
                      float y, int row)
    {
        char label[12]{};
        char value[8]{};
        if (row < sampleEditor_.markerCount) {
            std::snprintf(label, sizeof(label), "MARK %02X", row);
            std::snprintf(value, sizeof(value), "%04X", frameRatio(
                sampleEditor_.markers[row], sampleEditor_.frameCount));
        } else if (row == 15) {
            std::snprintf(label, sizeof(label), "COUNT");
            std::snprintf(value, sizeof(value), "%02X",
                          sampleEditor_.markerCount);
        } else {
            std::snprintf(label, sizeof(label), "--");
            std::snprintf(value, sizeof(value), "----");
        }
        drawTextPixels(offsetX, offsetY, scale, 36, y, label,
                       row < sampleEditor_.markerCount ? kForeground : kDim);
        drawTextPixels(offsetX, offsetY, scale, 88, y, value,
                       row < sampleEditor_.markerCount ? kHighlight : kDim);
    }

    void drawEffectsRow(float offsetX, float offsetY, float scale,
                        float y, int row)
    {
        static constexpr const char* labels[10] = {
            "FILTER CUT", "FILTER RES", "CRUSH BITS", "CRUSH DRIVE",
            "FEEDBACK MIX", "FEEDBACK TUNE", "ECHO SEND", "ECHO TIME",
            "ECHO FEEDBACK", "ECHO PINGPONG"
        };
        if (row >= 10) {
            drawTextPixels(offsetX, offsetY, scale, 36, y, "--", kDim);
            return;
        }
        const std::uint8_t values[9] = {
            sampleEditor_.filterCutoff, sampleEditor_.filterResonance,
            sampleEditor_.crushBits, sampleEditor_.crushDrive,
            sampleEditor_.feedbackMix, sampleEditor_.feedbackTune,
            sampleEditor_.echoSend, sampleEditor_.echoDelay,
            sampleEditor_.echoFeedback
        };
        char value[12]{};
        if (row == 9)
            std::snprintf(value, sizeof(value), "%s",
                          sampleEditor_.echoPingPong ? "ON" : "OFF");
        else
            std::snprintf(value, sizeof(value), "%02X", values[row]);
        drawTextPixels(offsetX, offsetY, scale, 36, y, labels[row], kForeground);
        drawTextPixels(offsetX, offsetY, scale, 192, y, value, kHighlight);
    }

    void drawMidiRow(float offsetX, float offsetY, float scale,
                     float y, int row)
    {
        static constexpr const char* labels[3] = {
            "CHANNEL", "VELOCITY SCALE", "NOTE LENGTH"
        };
        if (row >= 3) {
            drawTextPixels(offsetX, offsetY, scale, 36, y, "--", kDim);
            return;
        }
        char value[16]{};
        if (row == 0)
            std::snprintf(value, sizeof(value), "%02d",
                          static_cast<int>(std::lround(midi_[0])));
        else if (row == 1)
            std::snprintf(value, sizeof(value), "%03d%%",
                          static_cast<int>(std::lround(midi_[1] * 100.0f)));
        else if (midi_[2] < 0.5f)
            std::snprintf(value, sizeof(value), "NEXT NOTE");
        else
            std::snprintf(value, sizeof(value), "%03d SLICES",
                          static_cast<int>(std::lround(midi_[2])));
        drawTextPixels(offsetX, offsetY, scale, 36, y, labels[row], kForeground);
        drawTextPixels(offsetX, offsetY, scale, 192, y, value, kHighlight);
    }

    void drawWaveform(float offsetX, float offsetY, float scale)
    {
        const float left = 110.0f;
        const float width = 200.0f;
        const float center = 121.0f;
        const float height = 76.0f;
        drawRect(offsetX, offsetY, scale, left, center - height,
                 width, height * 2.0f, kDim, 0.08f);
        const float binWidth = width / sampleEditor_.preview.size();
        for (std::size_t bin = 0; bin < sampleEditor_.preview.size(); ++bin) {
            const float peak = sampleEditor_.preview[bin] / 255.0f * height;
            drawRect(offsetX, offsetY, scale,
                     left + bin * binWidth, center - peak,
                     std::max(1.0f / scale, binWidth), peak * 2.0f,
                     kPlay, 0.55f);
        }
        if (sampleEditor_.frameCount <= 0) return;
        for (std::size_t index = 0; index < sampleEditor_.markerCount; ++index) {
            const float x = left + width * static_cast<float>(
                sampleEditor_.markers[index]) /
                static_cast<float>(sampleEditor_.frameCount);
            drawRect(offsetX, offsetY, scale, x, center - height,
                     1.0f, height * 2.0f, kCursor, 0.9f);
        }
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
        if (text == nullptr || text[0] == '\0' || !(scale > 0.0f) ||
            !std::isfinite(scale)) return;

        // Piggy's font is deliberately pixel-sharp. Edge antialiasing creates
        // fringe geometry for every lit pixel and can hand the macOS OpenGL
        // driver thousands of tiny triangle strips in a single fill. Coalesce
        // adjacent pixels into horizontal runs and omit that fringe geometry.
        nvgShapeAntiAlias(getContext(), 0);
        beginPath();
        fillColor(color.red, color.green, color.blue);
        float cursorX = x;
        for (const unsigned char* character =
                 reinterpret_cast<const unsigned char*>(text);
             *character != 0; ++character, cursorX += 8.0f) {
            const unsigned char glyph = *character & 0x7F;
            for (int glyphY = 0; glyphY < 8; ++glyphY) {
                int runStart = -1;
                for (int glyphX = 0; glyphX <= 8; ++glyphX) {
                    bool lit = false;
                    if (glyphX < 8) {
                        const std::size_t index =
                            static_cast<std::size_t>(glyphY * 1024 +
                                                     glyph * 8 + glyphX);
                        lit = kPiggyFont[index] != 0;
                    }
                    if (lit && runStart < 0) {
                        runStart = glyphX;
                    } else if (!lit && runStart >= 0) {
                        // The rectangle begins at runStart, not at the first
                        // unlit pixel that terminates the run.
                        const float right = offsetX +
                            (cursorX + glyphX) * scale;
                        const float width =
                            static_cast<float>(glyphX - runStart) * scale;
                        rect(right - width,
                             offsetY + (y + glyphY) * scale,
                             width, scale);
                        runStart = -1;
                    }
                }
            }
        }
        fill();
        closePath();
        nvgShapeAntiAlias(getContext(), 1);
    }

    void drawRect(float offsetX, float offsetY, float scale,
                  float x, float y, float width, float height,
                  Rgb color, float alpha)
    {
        if (!(scale > 0.0f) || !(width > 0.0f) || !(height > 0.0f) ||
            !std::isfinite(scale) || !std::isfinite(x) ||
            !std::isfinite(y) || !std::isfinite(width) ||
            !std::isfinite(height)) return;
        beginPath();
        fillColor(color.red / 255.0f, color.green / 255.0f,
                  color.blue / 255.0f, alpha);
        rect(offsetX + x * scale, offsetY + y * scale,
             width * scale, height * scale);
        fill();
        closePath();
    }

    piggy::host::PartProgram program_;
    piggy::host::Phrase phrase_;
    piggy::host::Table table_ = piggy::host::makeDefaultTable();
    piggy::host::SampleEditorState sampleEditor_ =
        piggy::host::makeDefaultSampleEditorState();
    int cursor_ = 0;
    int column_ = 0;
    int hexPosition_ = 0;
    int playhead_ = 0;
    int outputMode_ = kPiggyOutputHybrid;
    std::array<int, 3> tablePlayheads_{{0, 0, 0}};
    Page page_ = Page::Phrase;
    int selectedPhrase_ = 0;
    int selectedChain_ = 0;
    int selectedTable_ = 0;
    int activePhrase_ = 0;
    int activeChainRow_ = 0;
    std::uint8_t lastNote_ = 60;
    std::uint8_t lastVelocity_ = 100;
    std::uint8_t lastProbability_ = 0xff;
    std::array<char, 4> lastCommand_{{'-', '-', '-', '-'}};
    std::array<float, 4> performance_{{0.0f, 1.0f, 1.0f, 36.0f}};
    std::array<float, 8> macros_{{1.0f, 0.5f, 0.5f, 0.5f,
                                  0.5f, 0.5f, 0.5f, 0.5f}};
    std::array<float, 3> midi_{{1.0f, 1.0f, 0.0f}};
    std::string sampleName_ = "NO SAMPLE";
    std::string partSourceName_ = "NO PART SOURCE";
    std::string projectName_ = "NO PROJECT";
    bool projectMode_ = false;
    bool aHeld_ = false;
    bool aChordUsed_ = false;
    bool gamepadAChord_ = false;
    std::uint32_t gamepadState_ = 0;

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PiggyUI)
};

UI* createUI()
{
    return new PiggyUI();
}

END_NAMESPACE_DISTRHO
