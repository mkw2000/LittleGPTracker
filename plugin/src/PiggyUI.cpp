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
                 "HOST PHRASE 00", kForeground);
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
                 "ROW NOTE INS CMD1 PARAM CMD2 PARAM PROB", kDim);

        for (int row = 0; row < 16; ++row) {
            const float logicalY = 34.0f + static_cast<float>(row * 11);
            if (row == cursor_) {
                drawRect(offsetX, offsetY, scale, 5.0f, logicalY - 1.0f,
                         310.0f, 10.0f, kCursor, 0.22f);
            } else if (row == playhead_) {
                drawRect(offsetX, offsetY, scale, 5.0f, logicalY - 1.0f,
                         310.0f, 10.0f, kPlay, 0.16f);
            }

            char rowNumber[3]{};
            std::snprintf(rowNumber, sizeof(rowNumber), "%02X", row);
            drawTextPixels(offsetX, offsetY, scale, 8.0f, logicalY,
                           rowNumber, row == playhead_ ? kPlay : kDim);

            const std::string note = noteName(phrase_[row].note);
            drawTextPixels(offsetX, offsetY, scale, 42.0f, logicalY,
                           note.c_str(), kForeground);
            drawTextPixels(offsetX, offsetY, scale, 84.0f, logicalY,
                           "00  ----  00   ----  00", kDim);

            char probability[3]{};
            std::snprintf(probability, sizeof(probability), "%02X",
                          phrase_[row].probability);
            drawTextPixels(offsetX, offsetY, scale, 280.0f, logicalY,
                           probability, kHighlight);
        }

        drawText(offsetX, offsetY, scale, 1, 27,
                 "UP/DN ROW  LEFT/RIGHT PITCH  A TOGGLE", kForeground);
        drawText(offsetX, offsetY, scale, 1, 29,
                 "S CLEAR  MIDI AUDITION/TRANSPOSE", kDim);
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
            changeNote(-1);
            publishPhrase();
            break;
        case kKeyRight:
            changeNote(1);
            publishPhrase();
            break;
        case 'a':
        case kKeyEnter:
        case kKeySpace:
            toggleCurrentRow();
            publishPhrase();
            break;
        case 's':
        case kKeyDelete:
        case kKeyBackspace:
            phrase_[cursor_].note = piggy::host::kNoNote;
            publishPhrase();
            break;
        case 'l':
            requestStateFile(PIGGY_STATE_SAMPLE_PATH);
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
        if (logicalX < 5.0f || logicalX > 315.0f ||
            logicalY < 33.0f || logicalY >= 210.0f) {
            return false;
        }

        const int row = static_cast<int>((logicalY - 33.0f) / 11.0f);
        if (row < 0 || row >= 16) return false;
        cursor_ = row;
        toggleCurrentRow();
        publishPhrase();
        repaint();
        return true;
    }

private:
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

    void toggleCurrentRow() noexcept
    {
        if (phrase_[cursor_].note == piggy::host::kNoNote)
            phrase_[cursor_].note = 48;
        else
            phrase_[cursor_].note = piggy::host::kNoNote;
    }

    void changeNote(int amount) noexcept
    {
        std::uint8_t& note = phrase_[cursor_].note;
        if (note == piggy::host::kNoNote) note = 48;
        else note = static_cast<std::uint8_t>(
            std::clamp<int>(static_cast<int>(note) + amount, 0, 127));
    }

    void publishPhrase()
    {
        const std::string encoded = piggy::host::encodePhrase(phrase_);
        setState(PIGGY_STATE_PHRASE, encoded.c_str());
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
    int cursor_ = 0;
    int playhead_ = 0;
    int outputMode_ = kPiggyOutputHybrid;
    std::string sampleName_ = "NO SAMPLE";

    DISTRHO_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PiggyUI)
};

UI* createUI()
{
    return new PiggyUI();
}

END_NAMESPACE_DISTRHO
