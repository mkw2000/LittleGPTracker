#include "SliceEditorModal.h"
#include "Application/Instruments/InstrumentBank.h"
#include "Application/Player/Player.h"
#include <stdio.h>
#include <string.h>

SliceEditorModal::SliceEditorModal(View &view, SampleInstrument *instrument)
    : ModalView(view), instrument_(instrument), sampleSize_(0), cursor_(1),
      viewStart_(0), viewEnd_(0), waveScale_(1), markerCount_(0),
      changed_(false),
      overlayFullDirty_(true), overlayDirtyLeft_(SLICE_WAVE_LEFT),
      overlayDirtyRight_(SLICE_WAVE_LEFT + SLICE_WAVE_WIDTH - 1) {
    memset(waveMin_, 0, sizeof(waveMin_));
    memset(waveMax_, 0, sizeof(waveMax_));
    status_[0] = 0;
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
    if (sampleSize_ > 1) {
        cursor_ = sampleSize_ / 2;
        viewStart_ = 0;
        viewEnd_ = sampleSize_;
        rebuildWaveform();
    }
}

SliceEditorModal::~SliceEditorModal() {
    Player::GetInstance()->StopSlicePreview();
}

int SliceEditorModal::sampleToPixel(int frame) const {
    int span = viewportSpan();
    if (sampleSize_ <= 1 || span <= 1) return SLICE_WAVE_LEFT;
    if (frame < viewStart_ || frame >= viewEnd_) return -1;
    return SLICE_WAVE_LEFT +
           (int)(((long long)(frame - viewStart_) *
                  (SLICE_WAVE_WIDTH - 1)) /
                 (span - 1));
}

void SliceEditorModal::DrawView() {
    SetWindow(36, 22);
    GUITextProperties props;
    SetColor(CD_NORMAL);
    DrawString(1, 0, "MANUAL SLICES", props);

    if (instrument_ && instrument_->GetName()) {
        const char *name = instrument_->GetName();
        int len = strlen(name);
        if (len > 22) len = 22;
        DrawString(36 - len, 0, name, props);
    }

    char info[40];
    if (sampleSize_ > 1) {
        int zoom = sampleSize_ / viewportSpan();
        if (zoom < 1) zoom = 1;
        snprintf(info, sizeof(info), "ZOOM:%02dX", zoom);
        DrawString(1, 1, info, props);
        snprintf(info, sizeof(info), "LEN:%08X", sampleSize_);
        DrawString(24, 1, info, props);
    }

    // The waveform itself is painted at pixel resolution in DrawOverlay,
    // on top of the character screen.

    if (sampleSize_ > 1) {
        int sliceStart = 0;
        int sliceEnd = sampleSize_;
        int sliceIndex = 1;
        getCurrentSlice(sliceStart, sliceEnd, sliceIndex);
        SetColor(CD_HILITE2);
        snprintf(info, sizeof(info), "POS:%08X", cursor_);
        DrawString(1, 14, info, props);
        snprintf(info, sizeof(info), "SLICE:%02X/%02X", sliceIndex,
                 markerCount_ + 1);
        DrawString(14, 14, info, props);

        SetColor(CD_NORMAL);
        snprintf(info, sizeof(info), "PRV:%08X", sliceStart);
        DrawString(1, 15, info, props);
        snprintf(info, sizeof(info), "NXT:%08X", sliceEnd);
        DrawString(14, 15, info, props);
    } else {
        SetColor(CD_NORMAL);
        DrawString(1, 14, "NO SAMPLE DATA", props);
    }

    SetColor(CD_HILITE1);
    DrawString(1, 16, status_, props);
    SetColor(CD_NORMAL);
    DrawString(1, 17, "SELECT preview A mark UP/DN jump", props);
    DrawString(1, 18, "LEFT/RIGHT L=fine R=coarse", props);
    DrawString(1, 19, "L+UP/DN zoom R+UP auto R+A one", props);
    DrawString(1, 20, "R+SEL all START apply B cancel", props);
}

void SliceEditorModal::DrawOverlay() {
    if (sampleSize_ <= 1) return;
    if (!overlayFullDirty_ && overlayDirtyLeft_ > overlayDirtyRight_) return;

    int left = overlayFullDirty_ ? SLICE_WAVE_LEFT : overlayDirtyLeft_;
    int right = overlayFullDirty_
                    ? SLICE_WAVE_LEFT + SLICE_WAVE_WIDTH - 1
                    : overlayDirtyRight_;
    drawWaveColumns(left, right);
    overlayFullDirty_ = false;
    overlayDirtyLeft_ = SLICE_WAVE_LEFT + SLICE_WAVE_WIDTH;
    overlayDirtyRight_ = SLICE_WAVE_LEFT - 1;
}

void SliceEditorModal::InvalidateOverlay() {
    overlayFullDirty_ = true;
    overlayDirtyLeft_ = SLICE_WAVE_LEFT;
    overlayDirtyRight_ = SLICE_WAVE_LEFT + SLICE_WAVE_WIDTH - 1;
}

void SliceEditorModal::markOverlayRange(int left, int right) {
    if (left < SLICE_WAVE_LEFT) left = SLICE_WAVE_LEFT;
    int waveRight = SLICE_WAVE_LEFT + SLICE_WAVE_WIDTH - 1;
    if (right > waveRight) right = waveRight;
    if (left > right) return;
    if (left < overlayDirtyLeft_) overlayDirtyLeft_ = left;
    if (right > overlayDirtyRight_) overlayDirtyRight_ = right;
}

bool SliceEditorModal::isMarkerPixel(int x) const {
    for (int i = 0; i < markerCount_; ++i) {
        int markerX = sampleToPixel(markers_[i]);
        if (markerX >= SLICE_WAVE_LEFT && markerX == x) return true;
    }
    return false;
}

void SliceEditorModal::drawWaveColumns(int left, int right) {
    const int centerY = SLICE_WAVE_TOP + SLICE_WAVE_HEIGHT / 2;
    const int halfHeight = SLICE_WAVE_HEIGHT / 2 - 1;
    int cursorX = sampleToPixel(cursor_);

    for (int x = left; x <= right; ++x) {
        int column = x - SLICE_WAVE_LEFT;

        SetDrawColor(CD_BACKGROUND);
        FillRectPixels(x, SLICE_WAVE_TOP, 1, SLICE_WAVE_HEIGHT);
        SetDrawColor(CD_SONGVIEW00);
        if (column > 0 && (column % 16) == 0)
            FillRectPixels(x, SLICE_WAVE_TOP, 1, SLICE_WAVE_HEIGHT);
        else
            FillRectPixels(x, centerY, 1, 1);

        int minimum = waveMin_[column];
        int maximum = waveMax_[column];
        if (minimum <= maximum) {
            int yTop = centerY - (int)((long long)maximum * halfHeight /
                                       waveScale_);
            int yBottom = centerY - (int)((long long)minimum * halfHeight /
                                          waveScale_);
            if (yTop < SLICE_WAVE_TOP) yTop = SLICE_WAVE_TOP;
            if (yBottom >= SLICE_WAVE_TOP + SLICE_WAVE_HEIGHT)
                yBottom = SLICE_WAVE_TOP + SLICE_WAVE_HEIGHT - 1;
            if (yBottom < yTop) yBottom = yTop;
            SetDrawColor(CD_NORMAL);
            FillRectPixels(x, yTop, 1, yBottom - yTop + 1);
        }
        if (isMarkerPixel(x)) {
            SetDrawColor(CD_HILITE2);
            FillRectPixels(x, SLICE_WAVE_TOP, 1, SLICE_WAVE_HEIGHT);
        }
        if (x == cursorX) {
            SetDrawColor(CD_CURSOR);
            FillRectPixels(x, SLICE_WAVE_TOP, 1, SLICE_WAVE_HEIGHT);
        } else if (x >= cursorX - 2 && x <= cursorX + 2) {
            SetDrawColor(CD_CURSOR);
            FillRectPixels(x, SLICE_WAVE_TOP, 1, 2);
            FillRectPixels(x, SLICE_WAVE_TOP + SLICE_WAVE_HEIGHT - 2, 1, 2);
        }
    }
}

void SliceEditorModal::moveCursor(int amount) {
    if (sampleSize_ <= 1) return;
    int oldX = sampleToPixel(cursor_);
    cursor_ += amount;
    if (cursor_ < 1) cursor_ = 1;
    if (cursor_ >= sampleSize_) cursor_ = sampleSize_ - 1;
    if (ensureCursorVisible()) return;
    int newX = sampleToPixel(cursor_);
    markOverlayRange(oldX - 2, oldX + 2);
    markOverlayRange(newX - 2, newX + 2);
}

int SliceEditorModal::viewportSpan() const {
    int span = viewEnd_ - viewStart_;
    return span > 0 ? span : sampleSize_;
}

void SliceEditorModal::rebuildWaveform() {
    waveScale_ = 1;
    int span = viewportSpan();
    for (int column = 0; column < SLICE_WAVE_WIDTH; ++column) {
        int start = viewStart_ +
                    (int)(((long long)column * span) / SLICE_WAVE_WIDTH);
        int end = viewStart_ +
                  (int)(((long long)(column + 1) * span) /
                        SLICE_WAVE_WIDTH);
        if (end <= start) end = start + 1;
        if (end > viewEnd_) end = viewEnd_;
        waveMin_[column] = 0;
        waveMax_[column] = 0;
        if (instrument_)
            instrument_->GetWaveformExtents(start, end, waveMin_[column],
                                            waveMax_[column]);
        int negativePeak = -waveMin_[column];
        if (negativePeak > waveScale_) waveScale_ = negativePeak;
        if (waveMax_[column] > waveScale_) waveScale_ = waveMax_[column];
    }
}

void SliceEditorModal::centerViewport(int span) {
    if (span >= sampleSize_) {
        viewStart_ = 0;
        viewEnd_ = sampleSize_;
    } else {
        if (span < 2) span = 2;
        viewStart_ = cursor_ - span / 2;
        if (viewStart_ < 0) viewStart_ = 0;
        viewEnd_ = viewStart_ + span;
        if (viewEnd_ > sampleSize_) {
            viewEnd_ = sampleSize_;
            viewStart_ = viewEnd_ - span;
        }
    }
    rebuildWaveform();
    InvalidateOverlay();
}

bool SliceEditorModal::ensureCursorVisible() {
    if (cursor_ >= viewStart_ && cursor_ < viewEnd_) return false;
    centerViewport(viewportSpan());
    return true;
}

void SliceEditorModal::zoomWaveform(bool zoomIn) {
    if (sampleSize_ <= 1) return;
    int span = viewportSpan();
    int minimumSpan = SLICE_WAVE_WIDTH;
    if (minimumSpan > sampleSize_) minimumSpan = sampleSize_;

    if (zoomIn) {
        if (span <= minimumSpan) {
            snprintf(status_, sizeof(status_), "MAXIMUM ZOOM");
            return;
        }
        span /= 2;
        if (span < minimumSpan) span = minimumSpan;
    } else {
        if (span >= sampleSize_) {
            snprintf(status_, sizeof(status_), "FULL SAMPLE VIEW");
            return;
        }
        long long wider = (long long)span * 2;
        span = wider > sampleSize_ ? sampleSize_ : (int)wider;
    }

    centerViewport(span);
    int zoom = sampleSize_ / viewportSpan();
    if (zoom < 1) zoom = 1;
    snprintf(status_, sizeof(status_), "ZOOM %02dX", zoom);
}

void SliceEditorModal::addOrRemoveMarker() {
    if (sampleSize_ <= 1) return;
    markOverlayRange(sampleToPixel(cursor_) - 2,
                     sampleToPixel(cursor_) + 2);
    int step = viewportSpan() / SLICE_WAVE_WIDTH;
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

void SliceEditorModal::getCurrentSlice(int &start, int &end,
                                       int &index) const {
    start = 0;
    end = sampleSize_;
    index = 1;
    for (int i = 0; i < markerCount_; ++i) {
        if (markers_[i] <= cursor_) {
            start = markers_[i];
            index = i + 2;
        } else {
            end = markers_[i];
            break;
        }
    }
}

void SliceEditorModal::previewCurrentSlice() {
    int start = 0;
    int end = sampleSize_;
    int index = 1;
    getCurrentSlice(start, end, index);
    bool started = instrument_ &&
                   Player::GetInstance()->PreviewSlice(instrument_, start, end);
    if (started)
        snprintf(status_, sizeof(status_), "PREVIEW SLICE %02X", index);
    else
        snprintf(status_, sizeof(status_), "PREVIEW UNAVAILABLE");
}

int SliceEditorModal::countFreeInstruments() const {
    if (!viewData_ || !viewData_->project_) return 0;
    InstrumentBank *bank = viewData_->project_->GetInstrumentBank();
    int freeCount = 0;
    for (int i = 0; i < MAX_SAMPLEINSTRUMENT_COUNT; ++i) {
        I_Instrument *candidate = bank->GetInstrument(i);
        if (candidate && candidate->IsEmpty()) ++freeCount;
    }
    return freeCount;
}

bool SliceEditorModal::configureExtractedInstrument(int instrumentIndex,
                                                     int start, int end) {
    if (!viewData_ || !viewData_->project_ || start < 0 || end <= start ||
        end > sampleSize_) {
        return false;
    }
    InstrumentBank *bank = viewData_->project_->GetInstrumentBank();
    I_Instrument *base = bank->GetInstrument(instrumentIndex);
    if (!base || base->GetType() != IT_SAMPLE) return false;
    SampleInstrument *slice = static_cast<SampleInstrument *>(base);

    Variable *slices = slice->FindVariable(SIP_SLICES);
    Variable *markers = slice->FindVariable(SIP_SLICE_MARKERS);
    Variable *startValue = slice->FindVariable(SIP_START);
    Variable *loopStart = slice->FindVariable(SIP_LOOPSTART);
    Variable *endValue = slice->FindVariable(SIP_END);
    Variable *loopMode = slice->FindVariable(SIP_LOOPMODE);
    if (!slices || !markers || !startValue || !loopStart || !endValue ||
        !loopMode) {
        return false;
    }

    // The clone keeps the sample and instrument sound settings, but becomes
    // a conventional one-shot bounded to this slice.
    slices->SetInt(1);
    markers->SetString("", false);
    startValue->SetInt(start);
    loopStart->SetInt(start);
    endValue->SetInt(end);
    loopMode->SetInt(SILM_ONESHOT);
    return true;
}

void SliceEditorModal::extractCurrentSlice() {
    if (!viewData_ || !viewData_->project_ || !instrument_ ||
        Player::GetInstance()->IsRunning()) {
        snprintf(status_, sizeof(status_), "STOP PLAYBACK TO EXTRACT");
        return;
    }
    if (countFreeInstruments() < 1) {
        snprintf(status_, sizeof(status_), "NO FREE INSTRUMENTS");
        return;
    }

    int start = 0;
    int end = sampleSize_;
    int sliceIndex = 1;
    getCurrentSlice(start, end, sliceIndex);
    InstrumentBank *bank = viewData_->project_->GetInstrumentBank();
    int created = bank->Clone(viewData_->currentInstrument_);
    if (created == NO_MORE_INSTRUMENT ||
        !configureExtractedInstrument(created, start, end)) {
        if (created != NO_MORE_INSTRUMENT)
            bank->GetInstrument(created)->Purge();
        snprintf(status_, sizeof(status_), "EXTRACT FAILED");
        return;
    }
    snprintf(status_, sizeof(status_), "SLICE %02X -> INSTR %02X",
             sliceIndex, created);
}

void SliceEditorModal::extractAllSlices() {
    if (!viewData_ || !viewData_->project_ || !instrument_ ||
        Player::GetInstance()->IsRunning()) {
        snprintf(status_, sizeof(status_), "STOP PLAYBACK TO EXTRACT");
        return;
    }
    int sliceCount = markerCount_ + 1;
    if (countFreeInstruments() < sliceCount) {
        snprintf(status_, sizeof(status_), "NEED %02X FREE INSTR", sliceCount);
        return;
    }

    InstrumentBank *bank = viewData_->project_->GetInstrumentBank();
    int created[MAX_MANUAL_SLICE_MARKERS + 1];
    int createdCount = 0;
    int first = NO_MORE_INSTRUMENT;
    for (int i = 0; i < sliceCount; ++i) {
        int start = i == 0 ? 0 : markers_[i - 1];
        int end = i == markerCount_ ? sampleSize_ : markers_[i];
        int next = bank->Clone(viewData_->currentInstrument_);
        if (next == NO_MORE_INSTRUMENT ||
            !configureExtractedInstrument(next, start, end)) {
            if (next != NO_MORE_INSTRUMENT)
                bank->GetInstrument(next)->Purge();
            for (int j = 0; j < createdCount; ++j)
                bank->GetInstrument(created[j])->Purge();
            snprintf(status_, sizeof(status_), "EXTRACT ALL FAILED");
            return;
        }
        if (first == NO_MORE_INSTRUMENT) first = next;
        created[createdCount++] = next;
    }
    snprintf(status_, sizeof(status_), "EXTRACTED %02X FIRST %02X",
             createdCount, first);
}

void SliceEditorModal::autoSliceTransients() {
    int found = instrument_ ? instrument_->FindTransientSliceMarkers(
                                  markers_, MAX_MANUAL_SLICE_MARKERS)
                            : 0;
    if (found > 0) {
        markerCount_ = found;
        cursor_ = markers_[0];
        viewStart_ = 0;
        viewEnd_ = sampleSize_;
        rebuildWaveform();
        changed_ = true;
        snprintf(status_, sizeof(status_), "AUTO: %02X TRANSIENTS", found);
        InvalidateOverlay();
    } else {
        snprintf(status_, sizeof(status_), "NO TRANSIENTS FOUND");
    }
}

void SliceEditorModal::ProcessButtonMask(unsigned short mask, bool pressed) {
    if (!pressed) return;
    if ((mask & EPBM_R) && (mask & EPBM_UP)) {
        autoSliceTransients();
        isDirty_ = true;
        return;
    }
    if ((mask & EPBM_R) && (mask & EPBM_SELECT)) {
        extractAllSlices();
        isDirty_ = true;
        return;
    }
    if ((mask & EPBM_R) && (mask & EPBM_A)) {
        extractCurrentSlice();
        isDirty_ = true;
        return;
    }
    if ((mask & EPBM_L) && (mask & (EPBM_UP | EPBM_DOWN))) {
        zoomWaveform((mask & EPBM_UP) != 0);
        isDirty_ = true;
        return;
    }
    if (mask == EPBM_SELECT) {
        previewCurrentSlice();
        isDirty_ = true;
        return;
    }
    if (mask == EPBM_B) {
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

    // Default: move one waveform pixel column. L: single frame. R: page.

    int step = viewportSpan() / SLICE_WAVE_WIDTH;
    if (step < 1) step = 1;
    if (mask & EPBM_L) step = 1;
    if (mask & EPBM_R) {
        step = viewportSpan() / 16;
        if (step < 1) step = 1;
    }
    if (mask & EPBM_LEFT) moveCursor(-step);
    if (mask & EPBM_RIGHT) moveCursor(step);

    if ((mask & EPBM_UP) && markerCount_ > 0) {
        for (int i = markerCount_ - 1; i >= 0; --i) {
            if (markers_[i] < cursor_) {
                moveCursor(markers_[i] - cursor_);
                break;
            }
        }
    }
    if ((mask & EPBM_DOWN) && markerCount_ > 0) {
        for (int i = 0; i < markerCount_; ++i) {
            if (markers_[i] > cursor_) {
                moveCursor(markers_[i] - cursor_);
                break;
            }
        }
    }
    isDirty_ = true;
}
