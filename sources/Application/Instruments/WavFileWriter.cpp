#include "WavFileWriter.h"
#include "Services/Audio/Audio.h"
#include "System/Console/Trace.h"

namespace {
const int WRITE_BUFFER_FRAME_COUNT = 4096;
}

WavFileWriter::WavFileWriter(const char *path)
    : sampleCount_(0), buffer_(0), bufferSize_(0), bufferedFrames_(0),
      writeFailed_(false), file_(0) {
    Path filePath(path);
    file_ = FileSystem::GetInstance()->Open(filePath.GetPath().c_str(), "wb");
    if (file_) {

        // RIFF chunk

        unsigned int chunk;
        chunk = Swap32(0x46464952);
        Write(&chunk, 1, 4);
        unsigned int size;
        size = 0; // to be filled later
        Write(&size, 1, 4);

        // WAVE chunk

        chunk = Swap32(0x45564157);
        Write(&chunk, 1, 4);
        chunk = Swap32(0x20746D66);
        Write(&chunk, 1, 4);
        size = Swap32(16);
        Write(&size, 1, 4);

        unsigned short ushort;
        ushort = Swap16(1); // compression
        Write(&ushort, 1, 2);
        ushort = Swap16(2); // nChannels
        Write(&ushort, 1, 2);
        unsigned int sampleRate = Swap32(Audio::GetInstance()->GetSampleRate());
        Write(&sampleRate, 1, 4);

        unsigned int byteRate =
            Swap32(4 * Audio::GetInstance()->GetSampleRate());
        Write(&byteRate, 1, 4);

        ushort = Swap16(4); //  blockalign
        Write(&ushort, 1, 2);

        ushort = Swap16(16); // bitPerSample
        Write(&ushort, 1, 2);

        // data subchunk

        chunk = Swap32(0x61746164);
        Write(&chunk, 1, 4);

        size = 0; // to be updated later
        Write(&size, 1, 4);
    };
};

WavFileWriter::~WavFileWriter() { Close(); }

bool WavFileWriter::Write(const void *data, int size, int count) {
    if (!file_ || writeFailed_ || size <= 0 || count <= 0)
        return false;
    if (file_->Write(data, size, count) != count || file_->HasError()) {
        writeFailed_ = true;
        return false;
    }
    return true;
}

bool WavFileWriter::IsOpen() const {
    return file_ && !writeFailed_;
}

bool WavFileWriter::FlushBuffer() {
    if (bufferedFrames_ <= 0)
        return !writeFailed_;
    int frames = bufferedFrames_;
    bufferedFrames_ = 0;
    if (!Write(buffer_, sizeof(short), frames * 2))
        return false;
    sampleCount_ += frames;
    return true;
}

bool WavFileWriter::AddBuffer(fixed *bufferIn, int size) {

    if (!IsOpen() || !bufferIn || size <= 0)
        return false;

    // Batch about 93 ms of 44.1 kHz stereo audio per write. On PSP this
    // avoids a Memory Stick syscall for every audio callback.

    if (!buffer_) {
        buffer_ = (short *)malloc(WRITE_BUFFER_FRAME_COUNT * 2 *
                                  sizeof(short));
        if (!buffer_) {
            writeFailed_ = true;
            return false;
        }
        bufferSize_ = WRITE_BUFFER_FRAME_COUNT;
    };

    fixed f_32767 = i2fp(32767);
    fixed f_m32768 = i2fp(-32768);

    while (size > 0) {
        int frames = bufferSize_ - bufferedFrames_;
        if (frames > size)
            frames = size;
        short *output = buffer_ + bufferedFrames_ * 2;
        int sampleCount = frames * 2;
        for (int i = 0; i < sampleCount; ++i) {
            fixed value = *bufferIn++;
            if (value > f_32767) {
                value = f_32767;
            } else if (value < f_m32768) {
                value = f_m32768;
            }
            *output++ = short(fp2i(value));
        }
        bufferedFrames_ += frames;
        size -= frames;
        if (bufferedFrames_ == bufferSize_ && !FlushBuffer())
            return false;
    }
    return true;
};

bool WavFileWriter::Close() {

    if (!file_)
        return !writeFailed_;

    FlushBuffer();

    if (!writeFailed_) {
        long length = file_->Tell();
        if (length < 44) {
            writeFailed_ = true;
        } else {
            unsigned int riffSize = Swap32((unsigned int)length - 8);
            file_->Seek(4, SEEK_SET);
            Write(&riffSize, 4, 1);

            unsigned int dataSize = Swap32((unsigned int)sampleCount_ * 4);
            file_->Seek(40, SEEK_SET);
            Write(&dataSize, 4, 1);

            file_->Seek(0, SEEK_END);
        }
    }

    file_->Close();
    if (file_->HasError())
        writeFailed_ = true;
    SAFE_DELETE(file_);
    SAFE_FREE(buffer_);
    bufferSize_ = 0;
    bufferedFrames_ = 0;
    return !writeFailed_;
};
