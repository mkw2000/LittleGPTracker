#include "AudioMixer.h"
#include "System/Console/Trace.h"
#include "System/System/System.h"
#include <math.h>

#define MAX_POSITIVE_FIXED i2fp(32767)
#define MAX_NEGATIVE_FIXED i2fp(-32768)

static inline unsigned int FixedMagnitude(fixed value) {
    unsigned int bits = (unsigned int)value;
    // Unsigned subtraction is defined modulo 2^32, including INT_MIN.
    return value < 0 ? 0U - bits : bits;
}

AudioMixer::AudioMixer(const char *name):
	T_SimpleList<AudioModule>(false),
	iterator_(*this),
	mixBuffer_(0),
	mixBufferCapacity_(0),
	enableRendering_(0),
	writer_(0),
	name_(name)
{
	volume_=(i2fp(1)) ;
    softclip_ = -1;
	softclipGain_ = 0 ;
	masterVolume_ = 100 ;
	masterDamp_ = 1.0f ;
	clipped_ = false ;
    peakMixerLevel_ = 0;
    preMasterVolumePeakLevel_ = 0 ;
	
	// Precalculate constant values for softclipping algorithm
	softClipData_[0].alpha = 1.45f; // -1.5db (approx.)
	softClipData_[1].alpha = 1.07f; // -3db (approx.)
	softClipData_[2].alpha = 0.75f; // -6db (approx.)
	softClipData_[3].alpha = 0.53f; // -9db (approx.)

	for (int i = 0; i < 4; i++) {
		softClipData_[i].alpha23 = softClipData_[i].alpha * (2.0f / 3.0f);
		softClipData_[i].alphaInv = 1.0f / softClipData_[i].alpha;

		if (softClipData_[i].alpha > 1.0f) {
			/* calculates gain compensation differently for
			 * modes with alpha > 1, so there's no drop in loudness
			 * and we can still drive the hard clipper when the input
			 * goes over 1.0
			 */
			softClipData_[i].gainCmp = 1.0f / (1.0f - (pow(softClipData_[i].alphaInv, 2.0f) / 3.0f));
		} else {
			softClipData_[i].gainCmp = 1.0f / softClipData_[i].alpha23;
		}
	}
} ;

AudioMixer::~AudioMixer() {
	EnableRendering(false) ;
	SAFE_FREE(mixBuffer_) ;
	mixBufferCapacity_=0 ;
}

void AudioMixer::SetFileRenderer(const char *path) {
	renderPath_=path ;
} ;

bool AudioMixer::EnableRendering(bool enable) {

	if (enable && enableRendering_) {
		return writer_ && writer_->IsOpen() ;
	}
	if (!enable && !enableRendering_ && !writer_) {
		return true ;
	}

	if (enable) {
		writer_=new WavFileWriter(renderPath_.c_str()) ;
		if (!writer_ || !writer_->IsOpen()) {
			SAFE_DELETE(writer_) ;
			return false ;
		}
		enableRendering_=true ;
		return true ;
	} 

	enableRendering_=false ;
	bool result=true ;
	if (writer_) {
		result=writer_->Close() ;
		SAFE_DELETE(writer_) ;
	}
	return result ;
} ;

bool AudioMixer::Render(fixed *buffer,int samplecount) {
    clipped_ = false;

    bool gotData = false;
    for (iterator_.Begin(); !iterator_.IsDone(); iterator_.Next()) {
        AudioModule &current = iterator_.CurrentItem();
        if (!gotData) {
            gotData=current.Render(buffer,samplecount) ;           
         } else {
            int required=samplecount*2 ;
            if (required>mixBufferCapacity_) {
                fixed *replacement=(fixed *)SYS_MALLOC(
                    required*sizeof(fixed)) ;
                if (!replacement) {
                    Trace::Error("Could not allocate mixer scratch buffer") ;
                    continue ;
                }
                SAFE_FREE(mixBuffer_) ;
                mixBuffer_=replacement ;
                mixBufferCapacity_=required ;
            }
            if (current.Render(mixBuffer_,samplecount)) {
               fixed *dst=buffer ;
               fixed *src=mixBuffer_ ;
               int count=samplecount*2 ;
               while (count--) {
                 *dst+=*src ;
                 dst++ ;
                 src++ ;
               }
            }
         }
     }

     //  Apply volume

     if (gotData) {
         fixed *c = buffer;

         // Capture both peak stages while applying the bus volume. Keeping
         // this in one pass matters on the PSP audio worker.
         unsigned int preVolumePeakL = 0, preVolumePeakR = 0;
         unsigned int peakL = 0, peakR = 0;
         for (int i = 0; i < samplecount * 2; i += 2) {
             fixed left = c[i];
             fixed right = c[i + 1];
             unsigned int preLeft = FixedMagnitude(left);
             unsigned int preRight = FixedMagnitude(right);
             if (preLeft > preVolumePeakL) preVolumePeakL = preLeft;
             if (preRight > preVolumePeakR) preVolumePeakR = preRight;

             if (volume_ != i2fp(1)) {
                 left = fp_mul(left, volume_);
                 right = fp_mul(right, volume_);
                 c[i] = left;
                 c[i + 1] = right;
             }

             unsigned int postLeft = FixedMagnitude(left);
             unsigned int postRight = FixedMagnitude(right);
             if (postLeft > peakL) peakL = postLeft;
             if (postRight > peakR) peakR = postRight;
         }
         // Pack and store pre-volume peaks
         unsigned int prePackedL =
             (unsigned int)(preVolumePeakL >> FIXED_SHIFT);
         unsigned int prePackedR =
             (unsigned int)(preVolumePeakR >> FIXED_SHIFT);
         if (prePackedL > 0xFFFF) prePackedL = 0xFFFF;
         if (prePackedR > 0xFFFF) prePackedR = 0xFFFF;
         preMasterVolumePeakLevel_ = (prePackedL << 16) | prePackedR;

         // left 16 bits | right 16 bits, clamped to 16-bit range
         unsigned int packedL = (unsigned int)(peakL >> FIXED_SHIFT);
         unsigned int packedR = (unsigned int)(peakR >> FIXED_SHIFT);
         if (packedL > 0xFFFF) packedL = 0xFFFF;
         if (packedR > 0xFFFF) packedR = 0xFFFF;
         peakMixerLevel_ = (packedL << 16) | packedR;

         // Apply soft/hard clipping before recording
         c = buffer;
         if (softclip_ == -1 && masterDamp_ == 1.0f) {
             for (int i = 0; i < samplecount * 2; i++) {
                 fixed sample=*c ;
                 *c++ = hardClip(sample) ;
             }
         } else {
             for (int i = 0; i < samplecount * 2; i++) {
                 fixed sample = *c;
                 sample = fl2fp(masterDamp_ *
                                fp2fl(hardClip(softClip(sample))));
                 *c++ = sample;
             }
         }
     }
    if (enableRendering_&&writer_) {
		if (!gotData) {
			memset(buffer,0,samplecount*2*sizeof(fixed)) ;
		} ;
		if (!writer_->AddBuffer(buffer,samplecount)) {
			enableRendering_=false ;
		}
	}
     return gotData ;
} ;

void AudioMixer::SetVolume(fixed volume) { volume_ = volume; }

void AudioMixer::SetSoftclip(int clip, int gain) {
    softclip_ = clip - 1;
	softclipGain_ = gain;
}

void AudioMixer::SetMasterVolume(int volume) {
	if (masterVolume_==volume)
		return ;
	masterVolume_ = volume;
	masterDamp_ = pow((float)masterVolume_ / 100, 4.0f);
}

bool AudioMixer::Clipped() { return clipped_; }

fixed AudioMixer::hardClip(fixed sample) {
    if (sample > MAX_POSITIVE_FIXED || sample < MAX_NEGATIVE_FIXED) {
        clipped_ = true;
		return sample > 0 ? MAX_POSITIVE_FIXED : MAX_NEGATIVE_FIXED;
    }
    return sample;
}

/* Implements standard cubic algorithm
 * https://wiki.analog.com/resources/tools-software/sigmastudio/toolbox/nonlinearprocessors/standardcubic
 */
fixed AudioMixer::softClip(fixed sample) {
    if (softclip_ == -1 || sample == 0)
        return sample;

    float x;
    float sampleFloat = fp2fl(sample);
	float maxFloat = fp2fl(sampleFloat > 0 ? MAX_POSITIVE_FIXED : MAX_NEGATIVE_FIXED);
	SoftClipData* data = &softClipData_[softclip_];

    x = data->alphaInv * (sampleFloat / maxFloat);
    if (x > -1.0f && x < 1.0f) {
        sampleFloat = maxFloat * (data->alpha * (x - (x * x * x / 3.0f)));
    } else {
        sampleFloat = maxFloat * data->alpha23;
    }

    if (softclipGain_) {
        sampleFloat = sampleFloat * data->gainCmp;
    }

    return fl2fp(sampleFloat);
}
