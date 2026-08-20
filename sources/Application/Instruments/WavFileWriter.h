#ifndef _WAV_FILE_WRITER_H_
#define _WAV_FILE_WRITER_H_

#include "System/FileSystem/FileSystem.h"
#include "Application/Utils/fixed.h"

class WavFileWriter {
public:
	WavFileWriter(const char *path) ;
	~WavFileWriter() ;
	bool AddBuffer(fixed *,int size) ; // size in stereo frames
	bool Close() ;
	bool IsOpen() const ;
private:
	bool FlushBuffer() ;
	bool Write(const void *data,int size,int count) ;
	int sampleCount_ ;
	short *buffer_ ;
	int bufferSize_ ;
	int bufferedFrames_ ;
	bool writeFailed_ ;
	I_File *file_ ;
} ;
#endif
