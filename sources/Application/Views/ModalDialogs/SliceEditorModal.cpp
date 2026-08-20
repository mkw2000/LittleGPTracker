#include "SliceEditorModal.h"
#include <stdio.h>
#include <string.h>

namespace {
const int WAVEFORM_COLUMNS = 32;
const int WAVEFORM_LEVELS = 3;
}

SliceEditorModal::SliceEditorModal(View &view, SampleInstrument *instrument)
    : ModalView(view), instrument_(instrument), sampleSize_(0), cursor_(1),
      markerCount_(0), changed_(false) {
    memset(waveformPeaks_, 0, sizeof(waveformPeaks_));
    int sourceSize = instrument_ ? instrument_->GetSampleSize() : 0;
    sampleSize_ = instrument_ ? instrument_->GetLoopEnd() : 0;
    if (sampleSize_ <= 1 || sampleSize_ > sourceSize)
        sampleSize_ = sourceSize;
    if (instrument_) {
        markerCount_ = instrument_->GetManualSliceMarkers(
            markers_, MAX_MANUAL_SLICE_MARKERS);
        if (markerCount_ == 0 && sampleSize_ > 1) {
            Variable *slices = instrument_->FindVariable(SIP_SLICES);
            int sliceCount = slices ? slices->GetInt() : 1;
            if (sliceCount > 1) {
                if (sliceCount > MAX_MANUAL_SLICE_MARKERS + 1)
                    sliceCount = MAX_MANUAL_SLICE_MARKERS + 1;
                for (int i = 1; i < sliceCount; ++i) {
                    markers_[markerCount_++] =
                        (int)(((long long)sampleSize_ * i) / sliceCount);
                }
            }
        }
    }
    for (int column = 0; column < WAVEFORM_COLUMNS; ++column) {
        int start = sampleSize_ > 0
                        ? (int)(((long long)column * sampleSize_) /
                                WAVEFORM_COLUMNS)
                        : 0;
        int end = sampleSize_ > 0
                      ? (int)(((long long)(column + 1) * sampleSize_) /
                              WAVEFORM_COLUMNS)
                      : 0;
        waveformPeaks_[column] =
            instrument_ ? instrument_->GetWaveformPeak(start, end) : 0;
    }
    if (sampleSize_ > 1) cursor_ = sampleSize_ / 2;
}

SliceEditorModal::~SliceEditorModal() {}

int SliceEditorModal::markerColumn(int marker) const {
    if (sampleSize_ <= 1) return 0;
    return (int)(((long long)marker * (WAVEFORM_COLUMNS - 1)) /
                 (sampleSize_ - 1));
}

void SliceEditorModal::DrawView() {
    SetWindow(36, 16);
    GUITextProperties props;
    SetColor(CD_NORMAL);
    DrawString(1, 0, "MANUAL SLICES", props);

    char cell[2] = {' ', 0};
    const int center = 5;
    for (int column = 0; column < WAVEFORM_COLUMNS; ++column) {
        int peak = waveformPeaks_[column];
        int level = (peak * WAVEFORM_LEVELS) / 32768;
        if (peak > 0 && level == 0) level = 1;
        cell[0] = level > 0 ? '|' : '-';
        DrawString(column + 2, center, cell, props);
        for (int row = 1; row <= level; ++row) {
            cell[0] = '|';
            DrawString(column + 2, center - row, cell, props);
            DrawString(column + 2, center + row, cell, props);
        }
    }

    SetColor(CD_HILITE1);
    cell[0] = '!';
    for (int i = 0; i < markerCount_; ++i) {
        DrawString(markerColumn(markers_[i]) + 2, 1, cell, props);
    }

    SetColor(CD_HILITE2);
    cell[0] = '^';
    DrawString(markerColumn(cursor_) + 2, 9, cell, props);

    SetColor(CD_NORMAL);
    char info[40];
    snprintf(info, sizeof(info), "pos:%07X  slices:%02X", cursor_,
             markerCount_ + 1);
    DrawString(2, 10, info, props);
    DrawString(2, 12, "LEFT/RIGHT move  A toggle", props);
    DrawString(2, 13, "L=fine R=coarse UP/DN marker", props);
    DrawString(2, 14, "START apply       B cancel", props);
}

void SliceEditorModal::moveCursor(int amount) {
    if (sampleSize_ <= 1) return;
    cursor_ += amount;
    if (cursor_ < 1) cursor_ = 1;
    if (cursor_ >= sampleSize_) cursor_ = sampleSize_ - 1;
}

void SliceEditorModal::addOrRemoveMarker() {
    if (sampleSize_ <= 1) return;
    int step = sampleSize_ / 128;
    if (step < 1) step = 1;
    for (int i = 0; i < markerCount_; ++i) {
        int distance = markers_[i] - cursor_;
        if (distance < 0) distance = -distance;
        if (distance <= step) {
            for (int j = i; j < markerCount_ - 1; ++j)
                markers_[j] = markers_[j + 1];
            markerCount_--;
            changed_ = true;
            return;
        }
    }
    if (markerCount_ >= MAX_MANUAL_SLICE_MARKERS) return;
    int insert = 0;
    while (insert < markerCount_ && markers_[insert] < cursor_) insert++;
    for (int i = markerCount_; i > insert; --i)
        markers_[i] = markers_[i - 1];
    markers_[insert] = cursor_;
    markerCount_++;
    changed_ = true;
}

void SliceEditorModal::ProcessButtonMask(unsigned short mask, bool pressed) {
    if (!pressed) return;
    if ((mask & EPBM_B) && !(mask & (EPBM_LEFT | EPBM_RIGHT))) {
        EndModal(0);
        return;
    }
    if (mask & EPBM_START) {
        if (instrument_ && changed_)
            instrument_->SetManualSliceMarkers(markers_, markerCount_);
        EndModal(changed_ ? 1 : 0);
        return;
    }
    if (mask & EPBM_A) addOrRemoveMarker();

    int step = sampleSize_ / 128;
    if (step < 1) step = 1;
    if (mask & EPBM_L) step = 1;
    if (mask & EPBM_R) {
        step = sampleSize_ / 16;
        if (step < 1) step = 1;
    }
    if (mask & EPBM_LEFT) moveCursor(-step);
    if (mask & EPBM_RIGHT) moveCursor(step);

    if ((mask & EPBM_UP) && markerCount_ > 0) {
        for (int i = markerCount_ - 1; i >= 0; --i) {
            if (markers_[i] < cursor_) {
                cursor_ = markers_[i];
                break;
            }
        }
    }
    if ((mask & EPBM_DOWN) && markerCount_ > 0) {
        for (int i = 0; i < markerCount_; ++i) {
            if (markers_[i] > cursor_) {
                cursor_ = markers_[i];
                break;
            }
        }
    }
    isDirty_ = true;
}
