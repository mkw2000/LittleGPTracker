#ifndef _SLICE_EDITOR_MODAL_H_
#define _SLICE_EDITOR_MODAL_H_

#include "Application/Instruments/SampleInstrument.h"
#include "Application/Views/BaseClasses/ModalView.h"

// Waveform display geometry, in logical screen pixels (320x240). The
// modal window spans the full 36-char width, the waveform fills its
// interior at pixel resolution.

#define SLICE_WAVE_LEFT 8
#define SLICE_WAVE_TOP 32
#define SLICE_WAVE_WIDTH 296
#define SLICE_WAVE_HEIGHT 96
#define SLICE_WAVE_MAX_COLUMNS 296

class SliceEditorModal : public ModalView {
  public:
    SliceEditorModal(View &view, SampleInstrument *instrument);
    virtual ~SliceEditorModal();

    virtual void DrawView();
    virtual void OnPlayerUpdate(PlayerEventType, unsigned int) {}
    virtual void OnFocus() {}
    virtual void ProcessButtonMask(unsigned short mask, bool pressed);
    virtual bool HasOverlay() { return true; }
    virtual void DrawOverlay();
    virtual void InvalidateOverlay();

  private:
    void addOrRemoveMarker();
    void autoSliceTransients();
    void previewCurrentSlice();
    void extractCurrentSlice();
    void extractAllSlices();
    bool configureExtractedInstrument(int instrumentIndex, int start,
                                      int end);
    int countFreeInstruments() const;
    void moveCursor(int amount);
    void zoomWaveform(bool zoomIn);
    void rebuildWaveform();
    void centerViewport(int span);
    bool ensureCursorVisible();
    int viewportSpan() const;
    void getCurrentSlice(int &start, int &end, int &index) const;
    void markOverlayRange(int left, int right);
    void drawWaveColumns(int left, int right);
    bool isMarkerPixel(int x) const;
    int sampleToPixel(int frame) const;

    SampleInstrument *instrument_;
    int sampleSize_;
    int cursor_;
    int viewStart_;
    int viewEnd_;
    int markers_[MAX_MANUAL_SLICE_MARKERS];
    int waveMin_[SLICE_WAVE_MAX_COLUMNS];
    int waveMax_[SLICE_WAVE_MAX_COLUMNS];
    int waveScale_;
    int markerCount_;
    bool changed_;
    bool overlayFullDirty_;
    int overlayDirtyLeft_;
    int overlayDirtyRight_;
    char status_[32];
};

#endif
