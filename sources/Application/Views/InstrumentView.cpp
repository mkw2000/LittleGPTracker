#include "InstrumentView.h"
#include "Application/Instruments/MidiInstrument.h"
#include "Application/Instruments/SampleInstrument.h"
#include "Application/Instruments/SamplePool.h"
#include "Application/Model/Config.h"
#include "BaseClasses/UIBigHexVarField.h"
#include "BaseClasses/UIActionField.h"
#include "BaseClasses/UIIntVarOffField.h"
#include "BaseClasses/UINoteVarField.h"
#include "BaseClasses/UIStaticField.h"
#include "Foundation/Variables/Variable.h"
#include "ModalDialogs/ImportSampleDialog.h"
#include "ModalDialogs/MessageBox.h"
#include "ModalDialogs/SliceEditorModal.h"
#include "Application/Mixer/MixerService.h"
#include "System/System/System.h"

#define ACTION_RENDER_REVERB MAKE_FOURCC('R', 'R', 'V', 'B')
#define ACTION_EDIT_SLICES MAKE_FOURCC('E', 'S', 'L', 'C')
#define ACTION_RESAMPLE_MIX MAKE_FOURCC('R', 'S', 'M', 'P')

void ImportSampleDialogCallback(View &v, ModalView &dialog) {
    ((InstrumentView &)v).OnFocus();
}

void SliceEditorDialogCallback(View &v, ModalView &dialog) {
    if (dialog.GetReturnCode())
        v.SetNotification("Manual slices applied");
    ((InstrumentView &)v).OnFocus();
}

InstrumentView::InstrumentView(GUIWindow &w,ViewData *data):FieldView(w,data) {

	project_=data->project_ ;
	lastFocusID_=0 ;
	current_=0 ;
	reverbApply_=0 ;
	sliceEdit_=0 ;
	resampleApply_=0 ;
	renderingReverb_=false ;
	reverbRefreshPending_=false ;
	resampling_=false ;
	resampleActionActive_=false ;
	resampleFinalizing_=false ;
	resampleRefreshPending_=false ;
	resampleInstrument_=-1 ;
	onInstrumentChange() ;
}

InstrumentView::~InstrumentView() {
	if (resampling_) MixerService::GetInstance()->StopResample();
}

InstrumentType InstrumentView::getInstrumentType() {
	int i=viewData_->currentInstrument_ ;
	InstrumentBank *bank=viewData_->project_->GetInstrumentBank() ;
	I_Instrument *instrument=bank->GetInstrument(i) ;
    return instrument->GetType() ;
} ;

void InstrumentView::onInstrumentChange() {

	ClearFocus() ;

	I_Instrument *old=current_ ;

	int i=viewData_->currentInstrument_ ;
	InstrumentBank *bank=viewData_->project_->GetInstrumentBank() ;
	current_=bank->GetInstrument(i) ;

	if (current_!=old && old) {
		old->RemoveObserver(*this) ;
	} ;
	reverbApply_=0 ;
	sliceEdit_=0 ;
	resampleApply_=0 ;
	T_SimpleList<UIField>::Empty() ;

	InstrumentType it=getInstrumentType() ;

    switch (it) {
		case IT_MIDI:
			fillMidiParameters() ;
			break ;
		case IT_SAMPLE:
			fillSampleParameters() ;
			break ;
	} ;

	SetFocus(T_SimpleList<UIField>::GetFirst()) ;
	IteratorPtr<UIField> it2(T_SimpleList<UIField>::GetIterator()) ;
	for (it2->Begin();!it2->IsDone();it2->Next()) {
		UIField &field=it2->CurrentItem() ;
		FourCC variableID=field.GetVariableID() ;
		if (variableID && variableID==lastFocusID_) {
			SetFocus(&field) ;
			break ;
        }
    } ;
	if (current_!=old) {
		current_->AddObserver(*this) ;
	}
} ;

void InstrumentView::fillSampleParameters() {

	int i=viewData_->currentInstrument_ ;
	InstrumentBank *bank=viewData_->project_->GetInstrumentBank() ;
	I_Instrument *instr=bank->GetInstrument(i) ;
	SampleInstrument *instrument=(SampleInstrument *)instr  ;
	GUIPoint position=GetAnchor() ;

//	position._y+=View::fieldSpaceHeight_;
	Variable *v=instrument->FindVariable(SIP_SAMPLE) ;
	SamplePool *sp=SamplePool::GetInstance() ;
	UIIntVarField *f1=new UIIntVarField(position,*v,"sample: %s",0,sp->GetNameListSize()-1,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	f1->SetFocus() ;

    position._y += 1;
    v = instrument->FindVariable(SIP_PRINTFX);
    f1 = new UIIntVarField(position, *v, "rvb:%s", 0, 3, 1, 2);
    T_SimpleList<UIField>::Insert(f1) ;

    position._x += 11;
    v = instrument->FindVariable(SIP_IR_WET);
    f1 = new UIIntVarField(position, *v, "wet:%d%%", 0, 100, 1, 10);
    T_SimpleList<UIField>::Insert(f1);
    position._x += 9;

    v = instrument->FindVariable(SIP_IR_PAD);
    f1 = new UIIntVarField(position, *v, "tail:%dms", 0, 5000, 5, 100);
    T_SimpleList<UIField>::Insert(f1);
    position._x -= 20;
    position._y += 1;
    reverbApply_ = new UIActionField("Render reverb", ACTION_RENDER_REVERB,
                                     position);
    reverbApply_->AddObserver(*this);
    T_SimpleList<UIField>::Insert(reverbApply_);

    position._x += 16;
    resampleApply_ = new UIActionField(
        resampling_ ? "Stop resample" : "Resample mix",
        ACTION_RESAMPLE_MIX, position);
    resampleApply_->AddObserver(*this);
    T_SimpleList<UIField>::Insert(resampleApply_);
    position._x -= 16;

    position._y += 1;
    v=instrument->FindVariable(SIP_VOLUME) ;
	f1=new UIIntVarField(position,*v,"volume: %d [%2.2X]",0,255,1,10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x+=16 ;
	v=instrument->FindVariable(SIP_ECHO_SEND) ;
	f1=new UIIntVarField(position,*v,"echo:%2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x-=16 ;

    position._y+=1 ;
	v=instrument->FindVariable(SIP_PAN) ;
	f1=new UIIntVarField(position,*v,"pan: %2.2X",0,0xFE,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x+=16 ;
	v=instrument->FindVariable(SIP_ECHO_DELAY) ;
	f1=new UIIntVarField(position,*v,"delay:%2.2X",1,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x-=16 ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_ROOTNOTE) ;
	f1=new UINoteVarField(position,*v,"root note: %s",0,0x7F,1,0x0C) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x+=16 ;
	v=instrument->FindVariable(SIP_ECHO_FEEDBACK) ;
	f1=new UIIntVarField(position,*v,"feed:%2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x-=16 ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_FINETUNE) ;
	f1=new UIIntVarField(position,*v,"detune: %2.2X",0,255,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x+=16 ;
	v=instrument->FindVariable(SIP_ECHO_PINGPONG) ;
	f1=new UIIntVarField(position,*v,"pong:%s",0,1,1,1) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x-=16 ;

    position._y += 2;
    v=instrument->FindVariable(SIP_CRUSH);
	f1=new UIIntVarField(position,*v,"crush: %d",1,0x10,1,4) ;
	T_SimpleList<UIField>::Insert(f1) ;

    position._x += 10;
    v = instrument->FindVariable(SIP_CRUSHVOL);
    f1=new UIIntVarField(position,*v,"drive: %2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
    position._x -= 10;

    position._y += 1;
	v=instrument->FindVariable(SIP_DOWNSMPL) ;
	f1=new UIIntVarField(position,*v,"downsample: %d",0,8,1,4) ;
	T_SimpleList<UIField>::Insert(f1) ;


	position._y+=2 ;
	UIStaticField *sf=new UIStaticField(position,"flt cut/res:") ;
	T_SimpleList<UIField>::Insert(sf) ;

	position._x+=13 ;
	v=instrument->FindVariable(SIP_FILTCUTOFF) ;
	f1=new UIIntVarField(position,*v,"%2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._x+=3 ;
	v=instrument->FindVariable(SIP_FILTRESO) ;
	f1=new UIIntVarField(position,*v,"%2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._x-=16 ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_FILTMIX) ;
	f1=new UIIntVarField(position,*v,"type: %2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_FILTMODE) ;
	f1=new UIIntVarField(position,*v,"Mode: %s",0,2,1,1) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_ATTENUATE) ;
	f1=new UIIntVarField(position,*v,"attenuate: %d [%2.2X]",1,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._y+=1 ;
	sf=new UIStaticField(position,"fb tune/mix: ") ;
	T_SimpleList<UIField>::Insert(sf) ;

	v=instrument->FindVariable(SIP_FBTUNE) ;
	position._x+=13 ;
	f1=new UIIntVarField(position,*v,"%2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._x+=3 ;
	v=instrument->FindVariable(SIP_FBMIX) ;
	f1=new UIIntVarField(position,*v,"%2.2X",0,0xFF,1,0X10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._x-=16 ;

	position._y+=2;
	v=instrument->FindVariable(SIP_INTERPOLATION) ;
	f1=new UIIntVarField(position,*v,"interpolation: %s",0,1,1,1) ;
	T_SimpleList<UIField>::Insert(f1) ;

    position._y+=1 ;
	v=instrument->FindVariable(SIP_LOOPMODE) ;
	f1=new UIIntVarField(position,*v,"loop mode: %s",0,SILM_LAST-1,1,1) ;
	T_SimpleList<UIField>::Insert(f1) ;
	position._y+=1 ;

	v=instrument->FindVariable(SIP_SLICES) ;
	f1=new UIIntVarField(position,*v,"slices: %2.2X",1,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._x+=12 ;
	sliceEdit_=new UIActionField("Edit slices",ACTION_EDIT_SLICES,position) ;
	sliceEdit_->AddObserver(*this) ;
	T_SimpleList<UIField>::Insert(sliceEdit_) ;
	position._x-=12 ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_START) ;
	f1=new UIBigHexVarField(position,*v,7,"start: %7.7X",0,instrument->GetSampleSize()-1,16) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_LOOPSTART) ;
	f1=new UIBigHexVarField(position,*v,7,"loop start: %7.7X",0,instrument->GetSampleSize()-1,16) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_END) ;
	f1=new UIBigHexVarField(position,*v,7,"loop end: %7.7X",0,instrument->GetSampleSize()-1,16) ;
	T_SimpleList<UIField>::Insert(f1) ;

	v=instrument->FindVariable(SIP_TABLEAUTO) ;
	position._y+=2 ;
	UIIntVarField *f2=new UIIntVarField(position,*v,"automation: %s",0,1,1,1) ;
	T_SimpleList<UIField>::Insert(f2) ;

	position._y+=1 ;
	v=instrument->FindVariable(SIP_TABLE) ;
	f1=new UIIntVarOffField(position,*v,"table: %2.2X",0x00,0x7F,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

} ;

void InstrumentView::fillMidiParameters() {

	int i=viewData_->currentInstrument_ ;
	InstrumentBank *bank=viewData_->project_->GetInstrumentBank() ;
	I_Instrument *instr=bank->GetInstrument(i) ;
	MidiInstrument *instrument=(MidiInstrument *)instr  ;
	GUIPoint position=GetAnchor() ;

	Variable *v=instrument->FindVariable(MIP_CHANNEL) ;
	UIIntVarField* f1=new UIIntVarField(position,*v,"channel: %2.2d",0,0x0F,1,0x04,1) ;
	T_SimpleList<UIField>::Insert(f1) ;
	f1->SetFocus() ;

	position._y+=1;
	v=instrument->FindVariable(MIP_VOLUME) ;
	f1=new UIIntVarField(position,*v,"volume: %2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	position._y+=1;
	v=instrument->FindVariable(MIP_NOTELENGTH) ;
	f1=new UIIntVarField(position,*v,"length: %2.2X",0,0xFF,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

	v=instrument->FindVariable(MIP_TABLEAUTO) ;
	position._y+=2 ;
	UIIntVarField *f2=new UIIntVarField(position,*v,"automation: %s",0,1,1,1) ;
	T_SimpleList<UIField>::Insert(f2) ;

	position._y+=1;
	v=instrument->FindVariable(MIP_TABLE) ;
	f1=new UIIntVarOffField(position,*v,"table: %2.2X",0,0x7F,1,0x10) ;
	T_SimpleList<UIField>::Insert(f1) ;

} ;


void InstrumentView::warpToNext(int offset) {
	int instrument=viewData_->currentInstrument_+offset ;
	if (instrument>=MAX_INSTRUMENT_COUNT) {
		instrument=instrument-MAX_INSTRUMENT_COUNT ;
	} ;
	if (instrument<0) {
		instrument=MAX_INSTRUMENT_COUNT+instrument ;
	} ;
	viewData_->currentInstrument_=instrument ;
	onInstrumentChange() ;
	isDirty_=true ;
} ;

void InstrumentView::ProcessButtonMask(unsigned short mask,bool pressed) {

	if (!pressed) return ;

	isDirty_=false ;
	bool renderReverb = (mask == EPBM_A) && (GetFocus() == reverbApply_);
	bool editSlices = (mask == EPBM_A) && (GetFocus() == sliceEdit_);
	bool resampleAction = (mask == EPBM_A) && (GetFocus() == resampleApply_);

	if (resampling_ && !resampleAction) {
		if (mask & EPBM_START) {
			resampleActionActive_=true ;
			Player::GetInstance()->Stop() ;
			resampleActionActive_=false ;
			if (resampleRefreshPending_) {
				resampleRefreshPending_=false ;
				onInstrumentChange() ;
			}
		} else {
			View::SetNotification("A or START finishes resample");
		}
		return ;
	}

	if (viewMode_==VM_NEW) {
		if (mask==EPBM_A) {
			UIIntVarField *field=(UIIntVarField *)GetFocus() ;
			Variable &v=field->GetVariable() ;
			switch(v.GetID()) {
				case SIP_SAMPLE:
				 {
                    // First check if the samplelib exists

					 Path sampleLib(SamplePool::GetInstance()->GetSampleLib()) ;
					 if (FileSystem::GetInstance()->GetFileType(sampleLib.GetPath().c_str())!=FT_DIR) {
						 MessageBox *mb=new MessageBox(*this,"Can't access the samplelib",MBBF_OK) ;
						 DoModal(mb) ;
					 } else { ;
						// Go to import sample

						 ImportSampleDialog *isd=new ImportSampleDialog(*this) ;
                         DoModal(isd, ImportSampleDialogCallback);
                     }
                    break ;
				 }
				case SIP_TABLE:
				 {
					int next=TableHolder::GetInstance()->GetNext() ;
					if (next!=NO_MORE_TABLE) {
						v.SetInt(next) ;
						isDirty_=true ;
					}
					break ;
                }
                default:
                    break ;
			}
			mask&=(0xFFFF-EPBM_A) ;
		}
	}

	if (viewMode_==VM_CLONE) {
        if ((mask&EPBM_A)&&(mask&EPBM_L)) {
			UIIntVarField *field=(UIIntVarField *)GetFocus() ;
			mask&=(0xFFFF-EPBM_A) ;
			Variable &v=field->GetVariable() ;
			int current=v.GetInt() ;
			if (current==-1) return ;

			int next=TableHolder::GetInstance()->Clone(current) ;
			if (next!=NO_MORE_TABLE) {
				v.SetInt(next) ;
				isDirty_=true ;
			}
		}
		mask&=(0xFFFF-(EPBM_A|EPBM_L)) ;
	} ;

	if (viewMode_==VM_SELECTION) {
	} else {
		viewMode_=VM_NORMAL ;
	}

	FieldView::ProcessButtonMask(mask) ;
	// Rendering can change the current sample, which notifies this view. Do not
	// rebuild the field list until UIActionField::OnClick/NotifyObservers has
	// fully returned; deleting reverbApply_ inside its own callback is a UAF.
	if (renderReverb || resampleAction) {
		bool refresh=reverbRefreshPending_ || resampleRefreshPending_ ;
		reverbRefreshPending_=false ;
		resampleRefreshPending_=false ;
		if (refresh) onInstrumentChange() ;
		return ;
	}

    Player *player=Player::GetInstance() ;
	// B Modifier

    if (mask & EPBM_B) {
        if (mask&EPBM_LEFT) warpToNext(-1) ;
		if (mask&EPBM_RIGHT) warpToNext(+1);
		if (mask&EPBM_DOWN) warpToNext(-16) ;
		if (mask&EPBM_UP) warpToNext(+16);
		if (mask&EPBM_A) { // Allow cut instrument
		   if (getInstrumentType()==IT_SAMPLE) {
                if (GetFocus()==T_SimpleList<UIField>::GetFirst()) {
	               int i=viewData_->currentInstrument_ ;
	               InstrumentBank *bank=viewData_->project_->GetInstrumentBank() ;
	               I_Instrument *instr=bank->GetInstrument(i) ;
					instr->Purge() ;
//                   Variable *v=instr->FindVariable(SIP_SAMPLE) ;
//                   v->SetInt(-1) ;
                   isDirty_=true ;
                }
           }

		   // Check if on table
		   if (GetFocus()==T_SimpleList<UIField>::GetLast()) {
	            int i=viewData_->currentInstrument_ ;
	            InstrumentBank *bank=viewData_->project_->GetInstrumentBank() ;
	            I_Instrument *instr=bank->GetInstrument(i) ;
                Variable *v=instr->FindVariable(SIP_TABLE) ;
                v->SetInt(-1) ;
                isDirty_=true ;
		   } ;
        }
        if (mask&EPBM_L) {
            viewMode_=VM_CLONE ;
        } ;
    } else {

        // A modifier

        if ((mask == EPBM_A) && !renderReverb && !editSlices &&
            !resampleAction) {
            FourCC varID = GetFocus()->GetVariableID();
            if ((varID == SIP_TABLE) || (varID == MIP_TABLE) ||
                (varID == SIP_SAMPLE)) {
                viewMode_ = VM_NEW;
			}
        } else {

            // R Modifier

            if (mask & EPBM_R) {
                if (mask & EPBM_LEFT) {
                    ViewType vt = VT_PHRASE;
                    ViewEvent ve(VET_SWITCH_VIEW, &vt);
                    SetChanged();
                    NotifyObservers(&ve);
                }

                if (mask & EPBM_DOWN) {

                    // Go to table view

                    ViewType vt = VT_TABLE2;

                    int i = viewData_->currentInstrument_;
                    InstrumentBank *bank =
                        viewData_->project_->GetInstrumentBank();
                    I_Instrument *instr = bank->GetInstrument(i);
                    int table = instr->GetTable();
                    if (table != VAR_OFF) {
                        viewData_->currentTable_ = table;
                    }
                    ViewEvent ve(VET_SWITCH_VIEW, &vt);
                    SetChanged();
                    NotifyObservers(&ve);
                }

                // if (mask&EPBM_RIGHT) {

                //	// Go to import sample

                //		ViewType vt=VT_IMPORT ;
                //		ViewEvent ve(VET_SWITCH_VIEW,&vt) ;
                //		SetChanged();
                //		NotifyObservers(&ve) ;
                //}

                if (mask & EPBM_START) {
                    player->OnStartButton(PM_PHRASE, viewData_->songX_, true,
                                          viewData_->chainRow_);
                }
            } else {
                // No modifier
                if (mask & EPBM_START) {
                    player->OnStartButton(PM_PHRASE, viewData_->songX_, false,
                                          viewData_->chainRow_);
                }
            }
        }
    }

    UIField *field = GetFocus();
    if (field && field->GetVariableID()) {
	   lastFocusID_=field->GetVariableID() ;
    }

} ;

void InstrumentView::DrawView() {

	Clear() ;
    View::EnableNotification();

    GUITextProperties props;
    GUIPoint pos = GetTitlePosition();

    // Draw title

    char title[20];
    SetColor(CD_NORMAL);
    sprintf(title, "Instrument %2.2X", viewData_->currentInstrument_);
    DrawString(pos._x, pos._y, title, props);

    // Draw fields

    FieldView::Redraw();
    drawMap() ;
} ;

void InstrumentView::OnFocus() { onInstrumentChange(); }

bool InstrumentView::startResample() {
    Player *player=Player::GetInstance() ;
    if (player->IsRunning()) {
        View::SetNotification("Stop playback before resampling");
        return false;
    }
    SamplePool *pool=SamplePool::GetInstance() ;
    if (pool->GetNameListSize()>=MAX_PIG_SAMPLES) {
        View::SetNotification("Sample pool is full");
        return false;
    }

    Path samples("project:samples") ;
    bool found=false ;
    for (int version=1;version<=99;version++) {
        char filename[24] ;
        snprintf(filename,sizeof(filename),"resample_%02d.wav",version) ;
        Path output=samples.Descend(filename) ;
        if (!output.Exists()) {
            resampleFileName_=filename ;
            resamplePath_=output.GetPath() ;
            found=true ;
            break ;
        }
    }
    if (!found) {
        View::SetNotification("No free resample filename");
        return false;
    }

    MixerService *mixer=MixerService::GetInstance() ;
    if (!mixer->StartResample(resamplePath_.c_str())) {
        View::SetNotification("Could not create resample WAV");
        return false;
    }
    resampleInstrument_=viewData_->currentInstrument_ ;
    resampling_=true ;
    player->OnStartButton(PM_SONG,viewData_->songX_,false,
                          viewData_->songX_) ;
    if (!player->IsRunning()) {
        mixer->StopResample() ;
        FileSystem::GetInstance()->Delete(resamplePath_.c_str()) ;
        resampling_=false ;
        View::SetNotification("Could not start song resample");
        return false;
    }
    if (resampleApply_) resampleApply_->SetString("Stop resample") ;
    isDirty_=true ;
    View::SetNotification("Resampling mix - A/START to finish");
    return true;
}

void InstrumentView::finishResample() {
    if (!resampling_) return ;
    MixerService *mixer=MixerService::GetInstance() ;
    if (mixer->IsResampling()) mixer->StopResample() ;
    resampling_=false ;
    resampleFinalizing_=true ;

    SamplePool *pool=SamplePool::GetInstance() ;
    int sampleIndex=pool->Reassign(resampleFileName_) ;
    bool assigned=false ;
    if (sampleIndex>=0) {
        SoundSource *source=pool->GetSource(sampleIndex) ;
        InstrumentBank *bank=project_->GetInstrumentBank() ;
        SampleInstrument *instrument=static_cast<SampleInstrument *>(
            bank->GetInstrument(resampleInstrument_)) ;
        assigned=source && source->GetSize(-1)>0 && instrument &&
                 instrument->AssignSampleImmediate(sampleIndex) ;
    }
    if (assigned) {
        std::string message="Selected "+resampleFileName_ ;
        View::SetNotification(message.c_str()) ;
        resampleRefreshPending_=true ;
    } else {
        // If loading itself failed, remove only the new, unusable capture.
        // Once Reassign has inserted it into the pool, keep the WAV even if
        // assignment unexpectedly fails so the pool never points at a deleted
        // backing file.
        if (sampleIndex<0)
            FileSystem::GetInstance()->Delete(resamplePath_.c_str()) ;
        View::SetNotification("Resample was empty or could not load");
    }
    resampleFinalizing_=false ;
    resampleInstrument_=-1 ;
}

void InstrumentView::OnPlayerUpdate(PlayerEventType eventType,
                                    unsigned int tick) {
    if (eventType==PET_STOP && resampling_) {
        finishResample() ;
        if (!resampleActionActive_ && resampleRefreshPending_) {
            resampleRefreshPending_=false ;
            onInstrumentChange() ;
        }
    }
}

void InstrumentView::Update(Observable &o,I_ObservableData *d) {
    if (&o == reverbApply_) {
		renderingReverb_=true ;
        FxPrinter printer(viewData_);
        isDirty_ = printer.Run();
        View::SetNotification(printer.GetNotification());
		renderingReverb_=false ;
        return;
    }
	if (&o == sliceEdit_) {
		SampleInstrument *instrument=static_cast<SampleInstrument *>(current_) ;
		if (Player::GetInstance()->IsRunning()) {
			View::SetNotification("Stop playback before editing slices") ;
		} else if (!instrument || instrument->GetSampleSize()<=1 ||
		           instrument->GetSampleChannelCount()==0) {
			View::SetNotification("Select a WAV sample first") ;
		} else {
			DoModal(new SliceEditorModal(*this,instrument),
			        SliceEditorDialogCallback) ;
		}
		return ;
	}
	if (&o == resampleApply_) {
		resampleActionActive_=true ;
		if (resampling_) {
			Player *player=Player::GetInstance() ;
			if (player->IsRunning()) player->Stop() ;
			else finishResample() ;
		} else {
			startResample() ;
		}
		resampleActionActive_=false ;
		return ;
	}
	if (renderingReverb_) {
		reverbRefreshPending_=true ;
		return ;
	}
	if (resampleFinalizing_ || resampleActionActive_) {
		resampleRefreshPending_=true ;
		return ;
	}

	onInstrumentChange() ;
}
