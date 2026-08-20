#include "Logger.h"
#include <iostream>
#include <string.h>

namespace {

const long kMaximumLogSize = 256 * 1024;
const char kLogLimitMessage[] = "[log stopped: 256 KiB limit reached]\n";

}

void StdOutLogger::AddLine(const char *line)
{
	std::cout << line << std::endl ;
}

// ----------------------------------------------

FileLogger::FileLogger(const Path &path)
:path_(path), limitReached_(false), size_(0)
{
}

FileLogger::~FileLogger()
{
}

Result FileLogger::Init()
{
  limitReached_ = false;
  size_ = 0;
  FILE *file = fopen(path_.GetPath().c_str(), "w");
  if (!file)
  {
    return Result("Failed to open log file");
  }
  fclose(file);
  return Result::NoError;
}

void FileLogger::AddLine(const char *line)
{
  if (!line || limitReached_)
    return;

  FILE *file = fopen(path_.GetPath().c_str(), "ab");
  if (!file)
    return;

  long nextLineSize = (long)strlen(line) + 1;
  if (size_ + nextLineSize > kMaximumLogSize) {
    if (size_ + (long)(sizeof(kLogLimitMessage) - 1) <= kMaximumLogSize) {
      fwrite(kLogLimitMessage, 1, sizeof(kLogLimitMessage) - 1, file);
      size_ += (long)(sizeof(kLogLimitMessage) - 1);
    }
    fclose(file);
    limitReached_ = true;
    return;
  }

  fprintf(file, "%s\n", line);
  size_ += nextLineSize;
  fclose(file);
}
