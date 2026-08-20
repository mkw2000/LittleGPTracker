#ifndef _INSTRUMENT_VIEW_H_
#define _INSTRUMENT_VIEW_H_

#include "Application/FX/FxPrinter.h"
#include "BaseClasses/FieldView.h"
#include "Foundation/Observable.h"
#include "ViewData.h"
#include <string>

class UIActionField;

class InstrumentView: public FieldView, public I_Observer {
public:
	InstrumentView(GUIWindow &w,ViewData *data) ;
	virtual ~InstrumentView() ;

	virtual void ProcessButtonMask(unsigned short mask,bool pressed) ;
	virtual void DrawView() ;
	virtual void OnPlayerUpdate(PlayerEventType,unsigned int) ;
	virtual void OnFocus() ;

protected:
	void warpToNext(int offset) ;
	void onInstrumentChange() ;
	void fillSampleParameters() ;
	void fillMidiParameters() ;
	bool startResample() ;
	void finishResample() ;
	InstrumentType getInstrumentType() ;
	void Update(Observable &o,I_ObservableData *d) ;

private:
	Project *project_ ;
	FourCC lastFocusID_ ;
	I_Instrument *current_ ;
	UIActionField *reverbApply_ ;
	UIActionField *sliceEdit_ ;
	UIActionField *resampleApply_ ;
	bool renderingReverb_ ;
	bool reverbRefreshPending_ ;
	bool resampling_ ;
	bool resampleActionActive_ ;
	bool resampleFinalizing_ ;
	bool resampleRefreshPending_ ;
	int resampleInstrument_ ;
	std::string resampleFileName_ ;
	std::string resamplePath_ ;
} ;
#endif
