// Records the board's microphone.
//   miccapture_windows.cpp: WASAPI. Asks for the "raw" stream, because Windows' audio
//     enhancements would hide the differences between the modes. Falls back to the normal
//     stream if Windows refuses.
//   miccapture_qt.cpp: Qt Multimedia, for Linux.
#pragma once
#include <functional>
#include <memory>

class MicCapture
{
public:
    static constexpr int SampleRate = 48000;
    // Always called on the same thread: mono samples, full scale = 1. Must not block.
    using Handler = std::function<void(const float *samples, size_t count)>;

    explicit MicCapture(Handler handler);
    ~MicCapture();
    bool running() const;
    bool raw() const; // false: Windows changes the sound

private:
    struct Private;
    std::unique_ptr<Private> d;
};
