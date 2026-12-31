// Records the board's microphone with WASAPI, on its own thread.
// Asks for the "raw" stream: Windows' audio enhancements would hide the differences between
// the modes. Falls back to the normal stream if Windows refuses.
#pragma once
#include <atomic>
#include <functional>
#include <thread>

class MicCapture
{
public:
    static constexpr int SampleRate = 48000;
    // Called on the recording thread: mono samples, full scale = 1. Must not block.
    using Handler = std::function<void(const float *samples, size_t count)>;

    explicit MicCapture(Handler handler);
    ~MicCapture();
    bool running() const { return m_running; }
    bool raw() const { return m_raw; }

private:
    void run();
    void record();

    Handler m_handler;
    std::atomic<bool> m_stop{false}, m_running{false}, m_raw{false};
    std::thread m_thread;
};
