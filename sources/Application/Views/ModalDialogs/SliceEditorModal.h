#ifndef _SLICE_EDITOR_MODAL_H_
#define _SLICE_EDITOR_MODAL_H_

#include "Application/Instruments/SampleInstrument.h"
#include "Application/Views/BaseClasses/ModalView.h"

class SliceEditorModal : public ModalView {
  public:
    SliceEditorModal(View &view, SampleInstrument *instrument);
    virtual ~SliceEditorModal();

    virtual void DrawView();
    virtual void OnPlayerUpdate(PlayerEventType, unsigned int) {}
    virtual void OnFocus() {}
    virtual void ProcessButtonMask(unsigned short mask, bool pressed);

  private:
    void addOrRemoveMarker();
    void moveCursor(int amount);
    int markerColumn(int marker) const;

    SampleInstrument *instrument_;
    int sampleSize_;
    int cursor_;
    int markers_[MAX_MANUAL_SLICE_MARKERS];
    int waveformPeaks_[32];
    int markerCount_;
    bool changed_;
};

#endif
